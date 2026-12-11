from __future__ import annotations

import json
import math
import sys
import tempfile
import unittest
import wave
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import analysis_worker


class WorkerTests(unittest.TestCase):
    def progression(self, roots, length=2.0, start=0.0):
        return [{"start": start + index * length, "end": start + (index + 1) * length,
                 "rootPitchClass": root, "quality": "major" if root >= 0 else "none",
                 "label": analysis_worker.chord_label(root, "major" if root >= 0 else "none"),
                 "confidence": 0.8} for index, root in enumerate(roots)]

    def test_main_chords_returns_one_complete_cycle_of_varying_lengths(self):
        for cycle in ([0, 5, 7], [0, 9, 5, 7], [0, 2, 4, 5, 7], [0, 2, 4, 5, 7, 9],
                      [0, 5, 0, 7], [0, 2, 4, 5, 7, 9, 11, 1]):
            with self.subTest(cycle=cycle):
                result = analysis_worker.summarize_main_chords(self.progression(cycle * 3), 120.0)
                self.assertEqual(result["kind"], "repeated")
                self.assertEqual([c["rootPitchClass"] for c in result["chords"]], cycle)
                self.assertEqual(len(result["occurrences"]), 3)

    def test_main_chords_ignores_passing_chord_and_finds_separate_sections(self):
        chords = self.progression([2, 4])
        chords += self.progression([0, 5, 7, 9], start=4)
        chords += self.progression([11, 2, 4, 6], start=12)
        chords += self.progression([0, 5, 7, 9], start=20)
        chords[10:11] = [dict(chords[10], end=21),
                         dict(chords[10], start=21, end=21.15, rootPitchClass=1, label="Db"),
                         dict(chords[10], start=21.15)]
        result = analysis_worker.summarize_main_chords(chords, 120.0)
        self.assertEqual(result["kind"], "repeated")
        self.assertEqual([c["rootPitchClass"] for c in result["chords"]], [0, 5, 7, 9])
        self.assertEqual(len(result["occurrences"]), 2)

    def test_main_chords_does_not_join_across_silence(self):
        result = analysis_worker.summarize_main_chords(self.progression([0, -1, 5, -1] * 3), 120)
        self.assertEqual(result["kind"], "dominant")
        self.assertEqual(result["occurrences"], [])

    def test_main_chords_unavailable_and_non_repeating_fallback(self):
        self.assertEqual(analysis_worker.summarize_main_chords([], None)["kind"], "unavailable")
        self.assertEqual(analysis_worker.summarize_main_chords(self.progression([-1] * 4), 120)["chords"], [])
        weak = [dict(c, confidence=0.1) for c in self.progression([0, 5, 7] * 3)]
        self.assertEqual(analysis_worker.summarize_main_chords(weak, 120)["kind"], "unavailable")
        result = analysis_worker.summarize_main_chords(self.progression([0, 5, 7, 9]), None)
        self.assertEqual(result["kind"], "dominant")
        self.assertEqual(len(result["chords"]), 4)
        self.assertEqual(analysis_worker.summarize_main_chords(self.progression([0]), None)["kind"], "dominant")

    def test_main_chords_mode_is_validated_and_has_separate_cache(self):
        with tempfile.TemporaryDirectory() as temporary:
            raw = self.make_request(Path(temporary))
            raw["analysisMode"] = "mainChords"
            request = analysis_worker.validate_request(raw)
            self.assertEqual(request["analysisMode"], "mainChords")
            self.assertNotEqual(analysis_worker.source_fingerprint(request["inputPath"]),
                                analysis_worker.source_fingerprint(request["inputPath"], "mainChords"))
            first = analysis_worker.run_analysis(request)
            self.assertFalse(first["cached"])
            manifest = json.loads(Path(first["manifestPath"]).read_text(encoding="utf-8"))
            self.assertEqual(manifest["mainChords"]["kind"], "unavailable")
            self.assertTrue(analysis_worker.run_analysis(request)["cached"])
            request["force"] = True
            self.assertFalse(analysis_worker.run_analysis(request)["cached"])
            raw["analysisMode"] = "unsupported"
            with self.assertRaises(analysis_worker.RequestError):
                analysis_worker.validate_request(raw)

    def make_wave(self, path: Path, seconds: float = 2.0, sample_rate: int = 22050) -> None:
        samples = np.zeros(int(seconds * sample_rate), dtype=np.int16)
        with wave.open(str(path), "wb") as stream:
            stream.setnchannels(1)
            stream.setsampwidth(2)
            stream.setframerate(sample_rate)
            stream.writeframes(samples.tobytes())

    def make_request(self, root: Path) -> dict:
        source = root / "Tést loop.wav"
        self.make_wave(source)
        return {"jobId": "job-123", "inputPath": str(source), "outputDir": str(root / "cache")}

    def test_validate_request_accepts_unicode_paths(self):
        with tempfile.TemporaryDirectory() as temporary:
            request = analysis_worker.validate_request(self.make_request(Path(temporary)))
            self.assertTrue(request["inputPath"].is_absolute())
            self.assertTrue(request["outputDir"].is_dir())

    def test_validate_request_rejects_bad_extension_and_missing_fields(self):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            other = root / "sample.txt"
            other.write_text("x", encoding="utf-8")
            with self.assertRaises(analysis_worker.RequestError):
                analysis_worker.validate_request({"jobId": "x", "inputPath": str(other), "outputDir": str(root)})
            with self.assertRaises(analysis_worker.RequestError):
                analysis_worker.validate_request({"jobId": "x"})

    def test_fingerprint_and_cache_identity_are_deterministic(self):
        with tempfile.TemporaryDirectory() as temporary:
            source = Path(temporary) / "loop.wav"
            source.write_bytes(b"one")
            first = analysis_worker.source_fingerprint(source)
            self.assertEqual(first, analysis_worker.source_fingerprint(source))
            source.write_bytes(b"two")
            self.assertNotEqual(first, analysis_worker.source_fingerprint(source))
            self.assertIn(first[:20], str(analysis_worker.cache_directory(Path(temporary), first)))

    def test_manifest_validation_requires_current_schema_and_settings(self):
        with tempfile.TemporaryDirectory() as temporary:
            directory = Path(temporary)
            fingerprint = "a" * 64
            manifest = {
                "schemaVersion": 1,
                "settingsVersion": analysis_worker.SETTINGS_VERSION,
                "fingerprint": fingerprint,
                "manifestPath": str(directory / "analysis.json"),
                "duration": 2.0,
                "tempo": {"bpm": 120.0, "confidence": 1.0},
                "scale": {"tonicPitchClass": 0, "mode": "major", "label": "C major", "confidence": 1.0},
                "beats": [0.0, 0.5],
                "chords": [],
            }
            (directory / "analysis.json").write_text(json.dumps(manifest), encoding="utf-8")
            self.assertIsNotNone(analysis_worker.load_valid_manifest(directory, fingerprint))
            manifest["settingsVersion"] = "old"
            (directory / "analysis.json").write_text(json.dumps(manifest), encoding="utf-8")
            self.assertIsNone(analysis_worker.load_valid_manifest(directory, fingerprint))

    def test_major_and_minor_profiles_choose_expected_scale(self):
        major = analysis_worker.estimate_scale(np.asarray(analysis_worker.MAJOR_PROFILE))
        minor = analysis_worker.estimate_scale(np.roll(np.asarray(analysis_worker.MINOR_PROFILE), 9))
        self.assertEqual((major["tonicPitchClass"], major["mode"]), (0, "major"))
        self.assertEqual((minor["tonicPitchClass"], minor["mode"]), (9, "minor"))

    def test_chord_decoder_recovers_major_minor_and_diminished(self):
        vectors = []
        for root, intervals in ((0, (0, 4, 7)), (9, (0, 3, 7)), (11, (0, 3, 6))):
            vector = np.zeros(12)
            for interval in intervals:
                vector[(root + interval) % 12] = 1.0
            vectors.extend([vector, vector])
        path, _, states = analysis_worker.decode_chord_vectors(
            np.asarray(vectors), np.ones(len(vectors)),
            {"tonicPitchClass": 0, "mode": "major"},
        )
        decoded = [states[path[index]] for index in (0, 2, 4)]
        self.assertEqual(decoded, [(0, "major"), (9, "minor"), (11, "diminished")])

    def test_silence_returns_unavailable_results(self):
        try:
            import librosa  # noqa: F401
        except ImportError:
            self.skipTest("librosa is not installed")
        with tempfile.TemporaryDirectory() as temporary:
            source = Path(temporary) / "silence.wav"
            self.make_wave(source, seconds=2.0)
            result = analysis_worker.analyze_audio(source, "silence")
            self.assertIsNone(result["tempo"]["bpm"])
            self.assertEqual(result["scale"]["tonicPitchClass"], -1)
            self.assertEqual(result["chords"], [])

    def test_clean_click_track_tempo_is_close_to_120(self):
        try:
            import librosa
        except ImportError:
            self.skipTest("librosa is not installed")
        sample_rate = 22050
        audio = np.zeros(sample_rate * 10, dtype=np.float32)
        click_length = 180
        pulse = np.hanning(click_length).astype(np.float32)
        for second in np.arange(0.25, 9.75, 0.5):
            start = int(second * sample_rate)
            audio[start:start + click_length] += pulse
        bpm, confidence, beats = analysis_worker.estimate_tempo(audio, sample_rate, librosa)
        self.assertIsNotNone(bpm)
        self.assertLessEqual(abs(bpm - 120.0), 1.0)
        self.assertGreater(confidence, 0.5)
        self.assertGreater(len(beats), 10)

    def test_full_audio_analysis_finds_tempo_scale_and_progression(self):
        try:
            import librosa  # noqa: F401
            import soundfile as sf
        except ImportError:
            self.skipTest("audio analysis dependencies are not installed")
        sample_rate = 22050
        seconds_per_chord = 2.0
        progression = (
            ("C", (261.6256, 329.6276, 391.9954)),
            ("Am", (220.0000, 261.6256, 329.6276)),
            ("F", (174.6141, 220.0000, 261.6256)),
            ("G", (195.9977, 246.9417, 293.6648)),
        )
        audio = np.zeros(int(len(progression) * seconds_per_chord * sample_rate), dtype=np.float32)
        chord_frames = int(seconds_per_chord * sample_rate)
        chord_time = np.arange(chord_frames, dtype=np.float64) / sample_rate
        fade = np.minimum(1.0, np.minimum(chord_time * 15.0, (seconds_per_chord - chord_time) * 15.0))
        for chord_index, (_, frequencies) in enumerate(progression):
            signal = sum(np.sin(2.0 * math.pi * frequency * chord_time) for frequency in frequencies)
            start = chord_index * chord_frames
            audio[start:start + chord_frames] += (0.12 * signal * fade).astype(np.float32)
        click = np.hanning(220).astype(np.float32) * 0.8
        for second in np.arange(0.25, len(progression) * seconds_per_chord, 0.5):
            start = int(second * sample_rate)
            audio[start:start + click.size] += click

        with tempfile.TemporaryDirectory() as temporary:
            source = Path(temporary) / "progression.wav"
            sf.write(source, audio, sample_rate)
            result = analysis_worker.analyze_audio(source, "progression", "mainChords")
        self.assertIsNotNone(result["tempo"]["bpm"])
        self.assertLessEqual(abs(result["tempo"]["bpm"] - 120.0), 1.0)
        self.assertEqual((result["scale"]["tonicPitchClass"], result["scale"]["mode"]), (0, "major"))
        labels = [segment["label"] for segment in result["chords"] if segment["quality"] != "none"]
        for expected in ("C", "Am", "F", "G"):
            self.assertIn(expected, labels)
        main_labels = [chord["label"] for chord in result["mainChords"]["chords"]]
        for expected in ("C", "Am", "F", "G"):
            self.assertIn(expected, main_labels)


if __name__ == "__main__":
    unittest.main()

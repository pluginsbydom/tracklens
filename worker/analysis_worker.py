"""TrackLens local tempo, scale, and chord analysis worker.

Reads one JSON request from stdin and emits newline-delimited JSON events on
stdout. Diagnostics go to stderr so the JUCE client can keep a strict protocol.
"""

from __future__ import annotations

import hashlib
import json
import math
import os
import shutil
import sys
import traceback
from pathlib import Path
from typing import Any

VENDOR_DIRECTORY = Path(__file__).resolve().parent / "vendor"
if VENDOR_DIRECTORY.is_dir():
    sys.path.insert(0, str(VENDOR_DIRECTORY))

SETTINGS_VERSION = "tracklens-dsp-v2"
SUPPORTED_EXTENSIONS = {".wav", ".flac", ".mp3"}
TARGET_SAMPLE_RATE = 22050
HOP_LENGTH = 256

PITCH_NAMES = ("C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B")
MAJOR_PROFILE = (6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88)
MINOR_PROFILE = (6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17)


class RequestError(ValueError):
    """The native client sent an invalid or unsafe request."""


def configure_utf8_stdio() -> None:
    for stream in (sys.stdin, sys.stdout, sys.stderr):
        reconfigure = getattr(stream, "reconfigure", None)
        if reconfigure is not None:
            reconfigure(encoding="utf-8", errors="strict")


def configure_frozen_numba() -> None:
    """Disable source-file caches that are unavailable inside a one-file bundle."""
    if not getattr(sys, "frozen", False):
        return
    import numba

    if getattr(numba, "_tracklens_no_cache", False):
        return
    for name in ("jit", "njit", "vectorize", "guvectorize"):
        original = getattr(numba, name, None)
        if original is None:
            continue

        def without_cache(*args: Any, _original: Any = original, **kwargs: Any) -> Any:
            kwargs["cache"] = False
            return _original(*args, **kwargs)

        setattr(numba, name, without_cache)
    numba._tracklens_no_cache = True


def emit(event_type: str, **payload: Any) -> None:
    print(json.dumps({"type": event_type, **payload}, ensure_ascii=False), flush=True)


def emit_progress(job_id: str, fraction: float, stage: str) -> None:
    emit("progress", jobId=job_id, fraction=max(0.0, min(1.0, fraction)), stage=stage)


def validate_request(raw: Any) -> dict[str, Any]:
    if not isinstance(raw, dict):
        raise RequestError("The request must be a JSON object.")
    required = ("jobId", "inputPath", "outputDir")
    missing = [key for key in required if not isinstance(raw.get(key), str) or not raw[key].strip()]
    if missing:
        raise RequestError("Missing or invalid fields: " + ", ".join(missing))
    mode = raw.get("analysisMode", "full")
    if mode not in ("full", "mainChords"):
        raise RequestError("Unsupported analysis mode.")

    supplied_input = Path(raw["inputPath"]).expanduser()
    if not supplied_input.is_file():
        raise RequestError(f"The input audio file is not accessible: {raw['inputPath']}")
    input_path = supplied_input.resolve()
    if input_path.suffix.lower() not in SUPPORTED_EXTENSIONS:
        raise RequestError("Only WAV, FLAC, and MP3 files are supported.")

    output_dir = Path(raw["outputDir"]).expanduser().resolve()
    output_dir.mkdir(parents=True, exist_ok=True)
    return {
        "jobId": raw["jobId"],
        "inputPath": input_path,
        "outputDir": output_dir,
        "force": bool(raw.get("force", False)),
        "analysisMode": mode,
    }


def source_fingerprint(path: Path, mode: str = "full") -> str:
    digest = hashlib.sha256()
    digest.update(SETTINGS_VERSION.encode("utf-8"))
    digest.update(mode.encode("utf-8"))
    digest.update(b"\0")
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def cache_directory(output_root: Path, fingerprint: str) -> Path:
    return output_root / f"{fingerprint[:20]}-{SETTINGS_VERSION}"


def load_valid_manifest(directory: Path, fingerprint: str) -> dict[str, Any] | None:
    manifest_path = directory / "analysis.json"
    try:
        manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
    except (OSError, ValueError, TypeError):
        return None
    if (
        manifest.get("schemaVersion") != 1
        or manifest.get("settingsVersion") != SETTINGS_VERSION
        or manifest.get("fingerprint") != fingerprint
        or not isinstance(manifest.get("tempo"), dict)
        or not isinstance(manifest.get("scale"), dict)
        or not isinstance(manifest.get("beats"), list)
        or not isinstance(manifest.get("chords"), list)
        or not isinstance(manifest.get("duration"), (int, float))
        or manifest.get("duration", 0) <= 0
    ):
        return None
    return manifest


def write_manifest(path: Path, manifest: dict[str, Any]) -> None:
    temporary = path.with_suffix(".json.tmp")
    temporary.write_text(json.dumps(manifest, ensure_ascii=False, indent=2), encoding="utf-8")
    os.replace(temporary, path)


def _normalise(vector: Any) -> Any:
    import numpy as np

    values = np.asarray(vector, dtype=np.float64)
    norm = float(np.linalg.norm(values))
    return values / norm if norm > 1.0e-12 else np.zeros_like(values)


def estimate_scale(chroma: Any) -> dict[str, Any] | None:
    import numpy as np

    values = np.asarray(chroma, dtype=np.float64)
    if values.ndim == 2:
        values = np.median(values, axis=1)
    if values.shape != (12,) or float(np.sum(values)) <= 1.0e-8:
        return None
    values = _normalise(values)
    candidates: list[tuple[float, int, str]] = []
    for tonic in range(12):
        candidates.append((float(np.dot(values, _normalise(np.roll(MAJOR_PROFILE, tonic)))), tonic, "major"))
        candidates.append((float(np.dot(values, _normalise(np.roll(MINOR_PROFILE, tonic)))), tonic, "minor"))
    candidates.sort(reverse=True)
    best_score, tonic, mode = candidates[0]
    margin = best_score - candidates[1][0]
    concentration = float(np.max(values)) / max(1.0e-9, float(np.mean(values)))
    confidence = max(0.0, min(1.0, margin * 7.0 + (concentration - 1.0) * 0.035))
    if best_score < 0.55 or confidence < 0.06:
        return None
    return {
        "tonicPitchClass": tonic,
        "mode": mode,
        "label": f"{PITCH_NAMES[tonic]} {mode}",
        "confidence": round(confidence, 4),
    }


def estimate_tempo(audio: Any, sample_rate: int, librosa_module: Any | None = None) -> tuple[float | None, float, list[float]]:
    import numpy as np

    librosa = librosa_module
    if librosa is None:
        import librosa as librosa_import

        librosa = librosa_import
    onset = librosa.onset.onset_strength(y=audio, sr=sample_rate, hop_length=HOP_LENGTH)
    if onset.size < 8 or float(np.max(onset)) <= 1.0e-7:
        return None, 0.0, []
    tempo_value, beat_frames = librosa.beat.beat_track(
        onset_envelope=onset,
        sr=sample_rate,
        hop_length=HOP_LENGTH,
        trim=False,
        bpm=None,
    )
    tempo = float(np.asarray(tempo_value).reshape(-1)[0])
    beat_times = np.asarray(librosa.frames_to_time(beat_frames, sr=sample_rate, hop_length=HOP_LENGTH), dtype=float)
    if beat_times.size >= 3:
        intervals = np.diff(beat_times)
        median_interval = float(np.median(intervals))
        if median_interval > 0.0:
            tempo = 60.0 / median_interval
        deviation = float(np.median(np.abs(intervals - median_interval))) / max(median_interval, 1.0e-6)
        regularity = max(0.0, min(1.0, 1.0 - deviation / 0.16))
    else:
        regularity = 0.0
    strength = float(np.mean(onset[np.clip(np.asarray(beat_frames, dtype=int), 0, onset.size - 1)]))
    strength_ratio = strength / max(1.0e-9, float(np.percentile(onset, 90)))
    confidence = max(0.0, min(1.0, regularity * 0.75 + min(1.0, strength_ratio) * 0.25))
    if len(beat_times) < 3 or not math.isfinite(tempo) or tempo < 35.0 or tempo > 280.0 or confidence < 0.12:
        return None, confidence, []
    return round(tempo, 3), round(confidence, 4), [round(float(value), 6) for value in beat_times]


def _diatonic_triads(scale: dict[str, Any] | None) -> set[tuple[int, str]]:
    if not scale:
        return set()
    tonic = int(scale["tonicPitchClass"])
    if scale["mode"] == "major":
        degrees = ((0, "major"), (2, "minor"), (4, "minor"), (5, "major"),
                   (7, "major"), (9, "minor"), (11, "diminished"))
    else:
        degrees = ((0, "minor"), (2, "diminished"), (3, "major"), (5, "minor"),
                   (7, "minor"), (8, "major"), (10, "major"))
    return {((tonic + offset) % 12, quality) for offset, quality in degrees}


def chord_states_and_templates() -> tuple[list[tuple[int, str]], Any]:
    import numpy as np

    states: list[tuple[int, str]] = [(-1, "none")]
    templates = [np.zeros(12, dtype=np.float64)]
    intervals_by_quality = {
        "major": (0, 4, 7),
        "minor": (0, 3, 7),
        "diminished": (0, 3, 6),
    }
    for quality in ("major", "minor", "diminished"):
        for root in range(12):
            template = np.zeros(12, dtype=np.float64)
            for interval in intervals_by_quality[quality]:
                template[(root + interval) % 12] = 1.0
            template[root] = 1.15
            states.append((root, quality))
            templates.append(_normalise(template))
    return states, np.asarray(templates)


def decode_chord_vectors(vectors: Any, energies: Any, scale: dict[str, Any] | None,
                         change_penalty: float = 0.14) -> tuple[list[int], list[float], list[tuple[int, str]]]:
    import numpy as np

    chroma_vectors = np.asarray(vectors, dtype=np.float64)
    frame_energies = np.asarray(energies, dtype=np.float64)
    states, templates = chord_states_and_templates()
    if chroma_vectors.size == 0:
        return [], [], states
    count = chroma_vectors.shape[0]
    state_count = len(states)
    emissions = np.full((count, state_count), -1.0, dtype=np.float64)
    energy_reference = max(1.0e-7, float(np.median(frame_energies[frame_energies > 0])) if np.any(frame_energies > 0) else 1.0e-7)
    diatonic = _diatonic_triads(scale)

    for index, vector in enumerate(chroma_vectors):
        total = float(np.sum(vector))
        low_energy = frame_energies[index] < energy_reference * 0.14 or total <= 1.0e-7
        emissions[index, 0] = 0.82 if low_energy else 0.06
        if low_energy:
            continue
        normalised = _normalise(vector)
        for state_index in range(1, state_count):
            root, quality = states[state_index]
            score = float(np.dot (normalised, templates[state_index]))
            score += 0.05 * float(normalised[root])
            if (root, quality) in diatonic:
                score += 0.035
            emissions[index, state_index] = score

    transitions = np.full((state_count, state_count), -change_penalty, dtype=np.float64)
    np.fill_diagonal(transitions, 0.0)
    transitions[0, :] = -0.08
    transitions[:, 0] = -0.08
    transitions[0, 0] = 0.0
    scores = np.empty_like(emissions)
    back = np.zeros((count, state_count), dtype=np.int32)
    scores[0] = emissions[0]
    for frame in range(1, count):
        candidates = scores[frame - 1][:, None] + transitions
        back[frame] = np.argmax(candidates, axis=0)
        scores[frame] = emissions[frame] + np.max(candidates, axis=0)
    path = [0] * count
    path[-1] = int(np.argmax(scores[-1]))
    for frame in range(count - 1, 0, -1):
        path[frame - 1] = int(back[frame, path[frame]])

    confidences: list[float] = []
    for frame, state_index in enumerate(path):
        ordered = np.sort(emissions[frame])
        margin = float(ordered[-1] - ordered[-2]) if ordered.size > 1 else 0.0
        confidence = max(0.0, min(1.0, margin * 4.5 + (0.15 if state_index != 0 else 0.0)))
        confidences.append(confidence)
    for index in range(1, count - 1):
        if path[index - 1] == path[index + 1] and path[index] != path[index - 1] and confidences[index] < 0.42:
            path[index] = path[index - 1]
            confidences[index] = min(confidences[index - 1], confidences[index + 1])
    return path, confidences, states


def chord_label(root: int, quality: str) -> str:
    if quality == "none" or root < 0:
        return "N"
    suffix = "m" if quality == "minor" else "dim" if quality == "diminished" else ""
    return PITCH_NAMES[root] + suffix


def estimate_chords(chroma: Any, rms: Any, frame_times: Any, boundaries: list[float], scale: dict[str, Any] | None,
                    change_penalty: float = 0.14) -> list[dict[str, Any]]:
    import numpy as np

    chroma_values = np.asarray(chroma, dtype=np.float64)
    rms_values = np.asarray(rms, dtype=np.float64)
    times = np.asarray(frame_times, dtype=np.float64)
    frame_count = min(chroma_values.shape[1], rms_values.size, times.size)
    if frame_count == 0 or len(boundaries) < 2:
        return []
    chroma_values = chroma_values[:, :frame_count]
    rms_values = rms_values[:frame_count]
    times = times[:frame_count]

    vectors = []
    energies = []
    intervals: list[tuple[float, float]] = []
    for start, end in zip(boundaries[:-1], boundaries[1:]):
        mask = (times >= start) & (times < end)
        if not np.any(mask):
            nearest = int(np.argmin(np.abs(times - (start + end) * 0.5)))
            mask = np.zeros(frame_count, dtype=bool)
            mask[nearest] = True
        vectors.append(np.median(chroma_values[:, mask], axis=1))
        energies.append(float(np.median(rms_values[mask])))
        intervals.append((float(start), float(end)))

    path, confidences, states = decode_chord_vectors(vectors, energies, scale, change_penalty)
    if not path:
        return []
    segments: list[dict[str, Any]] = []
    segment_start = 0
    for index in range(1, len(path) + 1):
        if index < len(path) and path[index] == path[segment_start]:
            continue
        root, quality = states[path[segment_start]]
        confidence = sum(confidences[segment_start:index]) / max(1, index - segment_start)
        segments.append({
            "start": round(intervals[segment_start][0], 6),
            "end": round(intervals[index - 1][1], 6),
            "rootPitchClass": root,
            "quality": quality,
            "label": chord_label(root, quality),
            "confidence": round(confidence, 4),
        })
        segment_start = index
    return segments


def summarize_main_chords(chords: list[dict[str, Any]], bpm: float | None) -> dict[str, Any]:
    """Find a compact recurring sequence, or explicitly fall back to a chord palette.

    Keep real section gaps, ignore short passing chords, and count non-overlapping
    occurrences with similar relative durations. This is a harmonic recurrence
    heuristic, not a semantic verse/chorus classifier. Work is bounded by eight
    chord positions per candidate and linear storage in the number of segments.
    """
    empty = {"kind": "unavailable", "chords": [], "occurrences": [], "confidence": 0.0}
    beat = 60.0 / bpm if bpm and bpm > 0.0 else 0.5
    minimum = max(0.25, beat * 0.75)
    runs: list[list[dict[str, Any]]] = [[]]
    for chord in chords:
        length = chord["end"] - chord["start"]
        if chord["quality"] == "none" or chord["confidence"] < 0.18:
            # A sustained unknown span is a boundary, not a missing chord to join across.
            if length >= minimum and runs[-1]:
                runs.append([])
            continue
        if length < minimum:
            continue
        run = runs[-1]
        if run and chord["start"] - run[-1]["end"] > beat * 1.5:
            runs.append([])
            run = runs[-1]
        if run and (run[-1]["rootPitchClass"], run[-1]["quality"]) == (chord["rootPitchClass"], chord["quality"]):
            previous = run[-1]
            old_length = previous["end"] - previous["start"]
            previous["confidence"] = (previous["confidence"] * old_length + chord["confidence"] * length) / (old_length + length)
            previous["end"] = chord["end"]
        else:
            run.append(dict(chord))
    retained = [chord for run in runs for chord in run]
    if not retained:
        return empty

    candidates: dict[tuple, list[list[dict[str, Any]]]] = {}
    for run in runs:
        for size in range(2, min(8, len(run)) + 1):
            for start in range(len(run) - size + 1):
                window = run[start:start + size]
                key = tuple((c["rootPitchClass"], c["quality"]) for c in window)
                # Do not present two copies of a shorter loop as a longer progression.
                if any(size % period == 0 and key == key[:period] * (size // period)
                       for period in range(1, size)):
                    continue
                candidates.setdefault(key, []).append(window)

    best = None
    best_score = 0.0
    total_duration = sum(c["end"] - c["start"] for c in retained)
    for windows in candidates.values():
        # Most common coarse rhythm variant supplies the reference, so a long intro
        # using the same chords does not hide the later repeated chorus rhythm.
        rhythms: dict[tuple, list] = {}
        for window in windows:
            lengths = [c["end"] - c["start"] for c in window]
            mean = sum(lengths) / len(lengths)
            rhythm = tuple(round(length / mean * 2) for length in lengths)
            rhythms.setdefault(rhythm, []).append(window)
        reference = max(rhythms.values(), key=len)[0]
        ref_lengths = [c["end"] - c["start"] for c in reference]
        ref_total = sum(ref_lengths)
        matches = []
        end = -1.0
        for window in windows:
            if window[0]["start"] < end - 1.0e-5:
                continue
            lengths = [c["end"] - c["start"] for c in window]
            length = sum(lengths)
            if not 0.5 <= length / ref_total <= 2.0:
                continue
            if any(abs(a / length - b / ref_total) > 0.16 for a, b in zip(lengths, ref_lengths)):
                continue
            matches.append(window)
            end = window[-1]["end"]
        if len(matches) < 2:
            continue
        covered = sum(c["end"] - c["start"] for window in matches for c in window)
        confidence = sum(c["confidence"] * (c["end"] - c["start"])
                         for window in matches for c in window) / covered
        coverage = covered / total_duration
        if coverage < 0.18:
            continue
        # Coverage rewards the complete phrase over frequently repeated fragments.
        score = covered * (0.65 + 0.35 * confidence)
        if score > best_score:
            best_score = score
            best = {"kind": "repeated", "chords": matches[0],
                    "occurrences": [{"start": w[0]["start"], "end": w[-1]["end"]} for w in matches],
                    "confidence": round(confidence * min(1.0, coverage * 1.5), 4)}
    if best is not None:
        return best

    # No reliable loop: report a duration-weighted set, without suggesting an order.
    totals: dict[tuple, float] = {}
    examples: dict[tuple, dict] = {}
    for chord in retained:
        key = (chord["rootPitchClass"], chord["quality"])
        totals[key] = totals.get(key, 0.0) + (chord["end"] - chord["start"]) * chord["confidence"]
        examples.setdefault(key, chord)
    ranked = sorted(totals, key=lambda key: totals[key], reverse=True)
    threshold = sum(totals.values()) * 0.035
    selected = [key for key in ranked[:8] if totals[key] >= threshold]
    return {"kind": "dominant", "chords": [examples[key] for key in selected],
            "occurrences": [], "confidence": 0.0}


def load_audio(path: Path) -> tuple[Any, int, float]:
    import numpy as np
    import soundfile as sf
    from scipy.signal import resample_poly

    try:
        audio, sample_rate = sf.read(str(path), dtype="float32", always_2d=True)
    except Exception as exc:
        raise RequestError(f"Could not decode the source audio: {exc}") from exc
    if audio.shape[0] == 0 or sample_rate <= 0:
        raise RequestError("The source audio is empty.")
    duration = float(audio.shape[0]) / float(sample_rate)
    mono = np.mean(audio, axis=1, dtype=np.float64).astype(np.float32)
    mono = np.nan_to_num(mono, copy=False)
    if sample_rate != TARGET_SAMPLE_RATE:
        divisor = math.gcd(int(sample_rate), TARGET_SAMPLE_RATE)
        mono = resample_poly(mono, TARGET_SAMPLE_RATE // divisor, int(sample_rate) // divisor).astype(np.float32)
        sample_rate = TARGET_SAMPLE_RATE
    return mono, int(sample_rate), duration


def analyze_audio(path: Path, job_id: str, mode: str = "full") -> dict[str, Any]:
    import numpy as np
    configure_frozen_numba()
    import librosa

    emit_progress(job_id, 0.14, "Loading and resampling audio...")
    audio, sample_rate, duration = load_audio(path)
    peak = float(np.max(np.abs(audio))) if audio.size else 0.0
    base = {
        "sampleRate": sample_rate,
        "duration": duration,
        "tempo": {"bpm": None, "confidence": 0.0},
        "scale": {"tonicPitchClass": -1, "mode": "", "label": "", "confidence": 0.0},
        "beats": [],
        "chords": [],
        "analysisMode": mode,
    }
    if mode == "mainChords":
        base["mainChords"] = summarize_main_chords([], None)
    if duration < 1.0 or peak < 1.0e-5:
        return base

    emit_progress(job_id, 0.28, "Separating rhythm and harmony features...")
    harmonic, percussive = librosa.effects.hpss(audio, margin=(1.0, 3.0))
    emit_progress(job_id, 0.42, "Finding tempo and beats...")
    bpm, tempo_confidence, beats = estimate_tempo(percussive, sample_rate, librosa)
    base["tempo"] = {"bpm": bpm, "confidence": tempo_confidence}
    base["beats"] = beats

    emit_progress(job_id, 0.58, "Estimating scale...")
    try:
        chroma = librosa.feature.chroma_cqt(y=harmonic, sr=sample_rate, hop_length=HOP_LENGTH)
    except Exception:
        chroma = librosa.feature.chroma_stft(y=harmonic, sr=sample_rate, hop_length=HOP_LENGTH)
    rms = librosa.feature.rms(y=harmonic, frame_length=2048, hop_length=HOP_LENGTH)[0]
    common = min(chroma.shape[1], rms.size)
    if common == 0:
        return base
    chroma = chroma[:, :common]
    rms = rms[:common]
    energetic = rms >= max(1.0e-6, float(np.percentile(rms, 25)))
    scale = estimate_scale(chroma[:, energetic] if np.any(energetic) else chroma)
    if scale is not None:
        base["scale"] = scale

    emit_progress(job_id, 0.75, "Building the chord timeline...")
    valid_beats = [value for value in beats if 0.0 < value < duration]
    boundaries = [0.0, *valid_beats, duration]
    boundaries = sorted(set(round(value, 6) for value in boundaries))
    if len(boundaries) < 3:
        step = 0.5
        boundaries = [0.0]
        while boundaries[-1] + step < duration:
            boundaries.append(boundaries[-1] + step)
        boundaries.append(duration)
    frame_times = librosa.frames_to_time(np.arange(common), sr=sample_rate, hop_length=HOP_LENGTH)
    base["chords"] = estimate_chords(chroma, rms, frame_times, boundaries, scale)
    if mode == "mainChords":
        emit_progress(job_id, 0.84, "Finding the main repeating chords...")
        focused = estimate_chords(chroma, rms, frame_times, boundaries, scale, change_penalty=0.28)
        base["mainChords"] = summarize_main_chords(focused, bpm)
    return base


def run_analysis(request: dict[str, Any]) -> dict[str, Any]:
    job_id: str = request["jobId"]
    input_path: Path = request["inputPath"]
    output_root: Path = request["outputDir"]
    emit_progress(job_id, 0.03, "Fingerprinting source file...")
    mode = request.get("analysisMode", "full")
    fingerprint = source_fingerprint(input_path, mode)
    final_directory = cache_directory(output_root, fingerprint)
    existing = None if request["force"] else load_valid_manifest(final_directory, fingerprint)
    if existing is not None:
        emit_progress(job_id, 1.0, "Using cached analysis.")
        return {
            "jobId": job_id,
            "manifestPath": existing["manifestPath"],
            "cached": True,
        }

    partial_directory = output_root / ".partial" / job_id
    if partial_directory.exists():
        shutil.rmtree(partial_directory)
    partial_directory.mkdir(parents=True, exist_ok=False)
    try:
        analysis = analyze_audio(input_path, job_id, mode)
        manifest_path = final_directory / "analysis.json"
        manifest = {
            "schemaVersion": 1,
            "settingsVersion": SETTINGS_VERSION,
            "jobId": job_id,
            "fingerprint": fingerprint,
            "inputPath": str(input_path),
            "manifestPath": str(manifest_path),
            **analysis,
        }
        emit_progress(job_id, 0.92, "Saving analysis cache...")
        write_manifest(partial_directory / "analysis.json", manifest)
        if final_directory.exists():
            shutil.rmtree(final_directory)
        final_directory.parent.mkdir(parents=True, exist_ok=True)
        os.replace(partial_directory, final_directory)
        emit_progress(job_id, 1.0, "Analysis complete.")
        return {"jobId": job_id, "manifestPath": str(manifest_path), "cached": False}
    except Exception:
        if partial_directory.exists():
            shutil.rmtree(partial_directory, ignore_errors=True)
        raise


def self_test() -> None:
    import numpy as np

    self_request = {"jobId": "x", "inputPath": "x", "outputDir": "x"}
    assert set(self_request) == {"jobId", "inputPath", "outputDir"}
    scale = estimate_scale(np.asarray(MAJOR_PROFILE, dtype=float))
    assert scale is not None and scale["tonicPitchClass"] == 0 and scale["mode"] == "major"
    assert chord_label(9, "minor") == "Am"
    assert chord_label(-1, "none") == "N"
    print("TrackLens worker self-test passed.")


def analysis_self_test() -> None:
    import tempfile
    import numpy as np
    import soundfile as sf

    sample_rate = TARGET_SAMPLE_RATE
    duration = 2.5
    time = np.arange(int(sample_rate * duration), dtype=np.float64) / sample_rate
    audio = (0.1 * np.sin(2.0 * math.pi * 261.6256 * time)
             + 0.1 * np.sin(2.0 * math.pi * 329.6276 * time)
             + 0.1 * np.sin(2.0 * math.pi * 391.9954 * time)).astype(np.float32)
    pulse = np.hanning(180).astype(np.float32) * 0.7
    for second in np.arange(0.25, duration, 0.5):
        start = int(second * sample_rate)
        audio[start:start + pulse.size] += pulse
    with tempfile.TemporaryDirectory(prefix="tracklens-self-test-") as temporary:
        source = Path(temporary) / "analysis-self-test.wav"
        sf.write(source, audio, sample_rate)
        result = analyze_audio(source, "self-test")
    assert result["sampleRate"] == sample_rate
    assert result["duration"] > 2.0
    assert result["chords"]
    print("TrackLens packaged analysis self-test passed.")


def main() -> int:
    configure_utf8_stdio()
    if "--self-test" in sys.argv:
        self_test()
        return 0
    if "--analysis-self-test" in sys.argv:
        analysis_self_test()
        return 0

    job_id = "unknown"
    try:
        line = sys.stdin.readline()
        if not line:
            raise RequestError("No request was received on standard input.")
        raw = json.loads(line)
        if isinstance(raw, dict) and isinstance(raw.get("jobId"), str):
            job_id = raw["jobId"]
        request = validate_request(raw)
        job_id = request["jobId"]
        result = run_analysis(request)
        emit("complete", **result)
        return 0
    except KeyboardInterrupt:
        emit("error", jobId=job_id, code="cancelled", message="Analysis cancelled.")
        return 2
    except Exception as exc:
        traceback.print_exc(file=sys.stderr)
        emit("error", jobId=job_id, code=type(exc).__name__, message=str(exc) or type(exc).__name__)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())

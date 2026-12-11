#include "MidiExporter.h"

#include <cmath>

namespace tracklens
{
namespace
{
constexpr short ticksPerQuarterNote = 960;

int keySignatureAccidentals (const ScaleResult& scale)
{
    static constexpr std::array<int, 12> major { 0, -5, 2, -3, 4, -1, 6, 1, -4, 3, -2, 5 };
    static constexpr std::array<int, 12> minor { -3, 4, -1, -6, 1, -4, 3, -2, 5, 0, -5, 2 };
    if (! scale.isAvailable())
        return 0;
    return scale.mode == "minor" ? minor[static_cast<std::size_t> (scale.tonicPitchClass)]
                                  : major[static_cast<std::size_t> (scale.tonicPitchClass)];
}
}

bool exportChordMidi (const AnalysisResult& result,
                      const double tempoMultiplier,
                      const juce::File& destination,
                      juce::String& error)
{
    const auto multiplier = tempoMultiplier == 0.5 || tempoMultiplier == 1.0 || tempoMultiplier == 2.0
        ? tempoMultiplier : 1.0;
    const auto selectedBpm = result.bpm * multiplier;
    if (selectedBpm <= 0.0)
    {
        error = "A reliable BPM is required before MIDI can be exported.";
        return false;
    }
    if (! result.hasChords())
    {
        error = "No chord progression is available to export.";
        return false;
    }

    const auto parent = destination.getParentDirectory();
    if (! parent.isDirectory() || ! parent.hasWriteAccess())
    {
        error = "The selected export folder is not writable.";
        return false;
    }

    juce::MidiMessageSequence conductor;
    conductor.addEvent (juce::MidiMessage::textMetaEvent (3, "TrackLens Conductor").withTimeStamp (0.0));
    conductor.addEvent (juce::MidiMessage::tempoMetaEvent (
        juce::roundToInt (60000000.0 / selectedBpm)).withTimeStamp (0.0));
    conductor.addEvent (juce::MidiMessage::timeSignatureMetaEvent (4, 4).withTimeStamp (0.0));
    if (result.scale.isAvailable())
        conductor.addEvent (juce::MidiMessage::keySignatureMetaEvent (
            keySignatureAccidentals (result.scale), result.scale.mode == "minor").withTimeStamp (0.0));

    juce::MidiMessageSequence notes;
    notes.addEvent (juce::MidiMessage::textMetaEvent (3, "TrackLens Chords").withTimeStamp (0.0));
    double lastTick = 0.0;
    const auto secondsToTicks = selectedBpm * static_cast<double> (ticksPerQuarterNote) / 60.0;

    for (const auto& chord : result.chords)
    {
        if (! chord.hasNotes())
            continue;

        const auto startTick = juce::jmax (0.0, std::round (chord.startSeconds * secondsToTicks));
        const auto endTick = juce::jmax (startTick + 1.0, std::round (chord.endSeconds * secondsToTicks));
        notes.addEvent (juce::MidiMessage::textMetaEvent (6, chord.label).withTimeStamp (startTick));

        const auto rootNote = 48 + chord.rootPitchClass;
        for (const auto interval : chordIntervals (chord.quality))
        {
            const auto note = rootNote + interval;
            notes.addEvent (juce::MidiMessage::noteOn (1, note, static_cast<juce::uint8> (96)).withTimeStamp (startTick));
            notes.addEvent (juce::MidiMessage::noteOff (1, note).withTimeStamp (endTick));
        }
        lastTick = juce::jmax (lastTick, endTick);
    }

    if (lastTick <= 0.0)
    {
        error = "The detected progression contains only no-chord regions.";
        return false;
    }

    conductor.addEvent (juce::MidiMessage::endOfTrack().withTimeStamp (lastTick + 1.0));
    notes.addEvent (juce::MidiMessage::endOfTrack().withTimeStamp (lastTick + 1.0));
    conductor.sort();
    notes.sort();

    juce::MidiFile midi;
    midi.setTicksPerQuarterNote (ticksPerQuarterNote);
    midi.addTrack (conductor);
    midi.addTrack (notes);

    const auto temporary = destination.getSiblingFile (destination.getFileNameWithoutExtension()
                                                        + "-writing-" + juce::Uuid().toString() + ".mid");
    {
        juce::FileOutputStream stream (temporary);
        if (! stream.openedOk() || ! midi.writeTo (stream))
        {
            error = "Could not write the MIDI file.";
            temporary.deleteFile();
            return false;
        }
        stream.flush();
    }

    if (destination.existsAsFile() && ! destination.deleteFile())
    {
        error = "Could not replace the existing MIDI file.";
        temporary.deleteFile();
        return false;
    }
    if (! temporary.moveFileTo (destination))
    {
        error = "Could not finalize the MIDI file.";
        temporary.deleteFile();
        return false;
    }
    return true;
}
}

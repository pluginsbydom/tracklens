#pragma once

#include "AnalysisTypes.h"

namespace tracklens
{
bool exportChordMidi (const AnalysisResult& result,
                      double tempoMultiplier,
                      const juce::File& destination,
                      juce::String& error);
}

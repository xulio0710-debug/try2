#pragma once
#include <juce_dsp/juce_dsp.h>
using Audio = juce::AudioBuffer<float>;

// "ye-ye-yes": copias de la primera sílaba ANTES de que entre la frase.
struct StutterEngine
{
    static int slice (double sr, double bpm, int rate)
    {
        const int divisions[] = { 2, 4, 8, 16, 32, 64 };
        return juce::jmax (64, juce::roundToInt (sr * 240.0 / juce::jmax (20.0, bpm) / divisions[rate]));
    }
    static Audio syllable (const Audio& in, double sr, float fadeMs, float pan)
    {
        Audio b (in);
        const int n = b.getNumSamples(), edge = juce::jmin (n / 4, (int) (0.002 * sr));
        const int fadeIn = juce::jlimit (edge, n / 2, (int) (fadeMs * 0.001 * sr));
        for (int c = 0; c < 2; ++c)
        {
            b.applyGainRamp (c, 0, fadeIn, 0.0f, 1.0f);
            b.applyGainRamp (c, n - edge, edge, 1.0f, 0.0f);
            b.applyGain (c, 0, n, c == 0 ? juce::jmin (1.0f, 1.0f - pan) : juce::jmin (1.0f, 1.0f + pan));
        }
        return b;
    }
};

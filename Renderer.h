#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "TapeStopEngine.h"
#include "DistortionEngine.h"
#include "PhoneEngine.h"
#include "ModulationEngine.h"
#include "BackverbEngine.h"
#include "CaptureEngine.h"

inline float rmsOf (const Audio& a)
{
    return a.getNumSamples() == 0 ? 0.0f
         : 0.5f * (a.getRMSLevel (0, 0, a.getNumSamples()) + a.getRMSLevel (1, 0, a.getNumSamples()));
}

// Procesa solo lo pintado. Orden: Tape, Distortion, Phone, Modulation, Stutter, Reverb, Backverb.
// 'active' recibe las zonas donde debe sonar el resultado en lugar de la señal en directo.
inline Audio renderTimeline (const Audio& take, const Lanes& lanes, double sr, double bpm,
                             juce::AudioProcessorValueTreeState& s, juce::SparseSet<int>& active)
{
    auto v   = [&s] (const char* id) { return s.getRawParameterValue (id)->load(); };
    auto pc  = [&v] (const char* id) { return v (id) / 100.0f; };
    auto idx = [&v] (const char* id) { return juce::roundToInt (v (id)); };

    const int length = take.getNumSamples();
    const int extra = (int) (10.0 * sr);
    Audio out (2, length + extra);
    out.clear();
    for (int c = 0; c < 2; ++c) out.copyFrom (c, 0, take, c, 0, length);
    active.clear();

    const char* autoIds[] = { "stutterAuto", "tapeAuto", "distAuto", "phoneAuto", "modAuto", "verbAuto", "revAuto" };
    for (int fx : { 1, 2, 3, 4, 0, 6, 5 })
    {
        const bool autoGain = v (autoIds[fx]) > 0.5f;
        for (int n = 0; n < lanes[(size_t) fx].getNumRanges(); ++n)
        {
            const auto r = lanes[(size_t) fx].getRange (n).getIntersectionWith ({ 0, length });
            const int len = r.getLength();
            if (len < 32) continue;
            if (fx == 0) // copias de la sílaba antes del punto pintado
            {
                const int slice = juce::jmin (StutterEngine::slice (sr, bpm, idx ("stutterRate")), length - r.getStart());
                const int reps = idx ("stutterRepeats");
                Audio first (2, slice);
                for (int c = 0; c < 2; ++c) first.copyFrom (c, 0, out, c, r.getStart(), slice);
                auto copy = StutterEngine::syllable (first, sr, v ("stutterFade"), pc ("stutterPan"));
                const float after = rmsOf (copy);
                if (autoGain && after > 1.0e-6f) copy.applyGain (juce::jlimit (0.5f, 2.0f, rmsOf (first) / after));
                copy.applyGain (pc ("stutterOutput"));
                for (int k = 1; k <= reps; ++k)
                {
                    const int at = r.getStart() - k * slice;
                    if (at < 0) break;
                    for (int c = 0; c < 2; ++c) out.copyFrom (c, at, copy, c, 0, slice);
                    active.addRange ({ at, at + slice });
                }
                continue;
            }
            Audio seg (2, len);
            for (int c = 0; c < 2; ++c) seg.copyFrom (c, 0, out, c, r.getStart(), len);
            const Audio dry (seg);
            const float level = rmsOf (dry);
            active.addRange (r);

            if (fx >= 5) // reverbs: capa que se suma a la voz
            {
                const bool back = fx == 5;
                auto wet = back ? BackverbEngine::swell (dry, sr, pc ("verbSize"), v ("verbDecay"), pc ("verbTone"))
                                : ReverbEngine::wet (dry, sr, pc ("revSize"), v ("revDecay"), pc ("revTone"));
                float gain = pc (back ? "verbMix" : "revMix");
                const float wetLevel = rmsOf (wet);
                if (autoGain && wetLevel > 1.0e-6f) gain *= juce::jmin (8.0f, level * 0.7f / wetLevel);
                const int at = back ? r.getStart() - wet.getNumSamples() : r.getStart();
                const int skip = juce::jmax (0, -at), count = juce::jmin (wet.getNumSamples(), out.getNumSamples() - at) - skip;
                if (count <= 0) continue;
                for (int c = 0; c < 2; ++c) out.addFrom (c, at + skip, wet, c, skip, count, gain);
                active.addRange ({ at + skip, at + skip + count });
                continue;
            }

            switch (fx)
            {
                case 1: TapeStopEngine::process (seg, sr, v ("tapeTime"), pc ("tapeSpeed"), idx ("tapeCurve"), pc ("tapeMix")); break;
                case 2: DistortionEngine::process (seg, sr, pc ("distDrive"), pc ("distTone"), pc ("distMix"), idx ("distMode"),
                                                   juce::jlimit (1, 3, (int) s.state.getProperty ("oversampling", 2))); break;
                case 3: PhoneEngine::process (seg, sr, v ("phoneLowCut"), v ("phoneHighCut"), pc ("phoneReso"), pc ("phoneMix")); break;
                default: ModulationEngine::process (seg, sr, idx ("modAlgo"), v ("modRate"), pc ("modDepth"), pc ("modWidth"), pc ("modMix"));
            }
            const float after = rmsOf (seg);
            if (autoGain && after > 1.0e-6f) seg.applyGain (juce::jlimit (0.25f, fx == 1 ? 1.4f : 4.0f, level / after));

            const int fade = juce::jmin (len / 2, (int) (0.004 * sr)); // sin chasquidos en los bordes
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < len; ++i)
                {
                    const float w = juce::jmin (1.0f, (float) juce::jmin (i, len - 1 - i) / (float) juce::jmax (1, fade));
                    out.setSample (c, r.getStart() + i, dry.getSample (c, i) * (1.0f - w) + seg.getSample (c, i) * w);
                }
        }
    }
    for (int c = 0; c < 2; ++c) // recorte de seguridad
        juce::FloatVectorOperations::clip (out.getWritePointer (c), out.getReadPointer (c), -0.99f, 0.99f, out.getNumSamples());
    return out;
}

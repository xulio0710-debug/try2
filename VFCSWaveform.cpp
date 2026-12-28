#include "VFCSWaveform.h"

using namespace vfcs;

juce::Range<int> VFCSWaveform::view() const
{
    if (zoomed) return zoom;
    const int a = processor.capture.start();
    return { a, juce::jmax (a + 1, processor.capture.end()) };
}

int VFCSWaveform::sampleAt (float x) const
{
    const auto v = view();
    return v.getStart() + (int) (juce::jlimit (0.0f, 1.0f, x / (float) getWidth()) * (float) v.getLength());
}

float VFCSWaveform::xFor (int sample) const
{
    const auto v = view();
    return (float) (sample - v.getStart()) * (float) getWidth() / (float) juce::jmax (1, v.getLength());
}

void VFCSWaveform::paint (juce::Graphics& g)
{
    auto& capture = processor.capture;
    const juce::ScopedLock lock (capture.resizeLock);
    drawCard (g, getLocalBounds().toFloat(), 14.0f, colours::well);
    const double rate = capture.sampleRate();

    if (rate <= 0.0 || capture.end() == 0)
    {
        g.setColour (colours::dim);
        g.setFont (font (18.0f, false));
        g.drawText (juce::String::fromUTF8 (capture.recording.load() ? "Grabando: dale play en FL Studio"
                                                                     : "Pulsa REC y dale play en FL Studio"),
                    getLocalBounds(), juce::Justification::centred);
        return;
    }

    const auto v = view();
    const float mid = (float) getHeight() * 0.5f + 8.0f;
    if (v != cached || capture.revision.load() != cachedRevision || (int) peaks.size() != getWidth())
    {
        cached = v; cachedRevision = capture.revision.load();
        peaks.assign ((size_t) getWidth(), {});
        for (int x = 0; x < getWidth(); ++x)
        {
            const int a = sampleAt ((float) x), b = juce::jmin (capture.end(), juce::jmax (a + 1, sampleAt ((float) x + 1.0f)));
            if (a < b)
                peaks[(size_t) x] = juce::FloatVectorOperations::findMinAndMax (capture.data (0) + a, b - a);
        }
    }

    // Compases y pulsos tomados de la posición de FL
    const double beat = rate * 60.0 / processor.hostBpm.load() * 4.0 / processor.sigDen.load();
    const int num = juce::jmax (1, processor.sigNum.load());
    const double origin = processor.gridOrigin.load();
    const float spacing = (float) (beat / v.getLength()) * (float) getWidth();
    const int stride = juce::jmax (1, (int) std::ceil (40.0f / (spacing * (float) num)));
    g.setFont (font (11.0f));
    for (int k = (int) std::floor ((v.getStart() - origin) / beat); origin + k * beat < v.getEnd(); ++k)
    {
        const bool isBar = k % num == 0;
        const float x = xFor ((int) std::llround (origin + k * beat));
        if (x < 0.0f || (! isBar && spacing < 12.0f)) continue;
        g.setColour (isBar ? colours::dim.withAlpha (0.55f) : colours::line);
        g.drawVerticalLine ((int) x, isBar ? 4.0f : 22.0f, (float) getHeight() - 4.0f);
        if (isBar && (k / num) % stride == 0)
        {
            g.setColour (colours::text);
            g.drawText (juce::String (k / num + 1), (int) x + 4, 4, 40, 16, juce::Justification::centredLeft);
        }
    }

    g.setColour (colours::cyan.withAlpha (0.85f));
    for (int x = 2; x < getWidth() - 2; ++x)
    {
        const auto r = peaks[(size_t) x];
        g.drawVerticalLine (x, mid - juce::jlimit (-1.0f, 1.0f, r.getEnd()) * (mid - 34.0f),
                               mid - juce::jlimit (-1.0f, 1.0f, r.getStart()) * (mid - 34.0f) + 1.0f);
    }

    { // lo que cambia: resultado superpuesto en blanco
        const juce::ScopedLock view (processor.viewLock);
        g.setColour (colours::text.withAlpha (0.9f));
        for (int x = 2; x < getWidth() - 2; ++x)
        {
            const int a = sampleAt ((float) x), b = juce::jmin (processor.result.getNumSamples(), juce::jmax (a + 1, sampleAt ((float) x + 1.0f)));
            if (a >= b || ! processor.zones.contains (a)) continue;
            const auto r = juce::FloatVectorOperations::findMinAndMax (processor.result.getReadPointer (0) + a, b - a);
            g.setColour (colours::well);
            g.drawVerticalLine (x, 24.0f + 0.0f * mid, (float) getHeight() - 30.0f);
            g.setColour (colours::text.withAlpha (0.9f));
            g.drawVerticalLine (x, mid - r.getEnd() * (mid - 34.0f), mid - r.getStart() * (mid - 34.0f) + 1.0f);
        }
    }
    // Repeticiones del stutter, delante de la zona pintada
    for (int n = 0; n < processor.lanes[0].getNumRanges(); ++n)
    {
        const int start = processor.lanes[0].getRange (n).getStart(), slice = processor.stutterSlice();
        for (int k = processor.stutterLead() / juce::jmax (1, slice); k >= 1; --k)
        {
            const float x1 = xFor (start - k * slice), x2 = xFor (start - (k - 1) * slice);
            g.setColour (juce::Colour (effects[0].colour));
            g.drawRoundedRectangle (x1 + 1.0f, 26.0f, juce::jmax (1.0f, x2 - x1 - 2.0f), (float) getHeight() - 34.0f, 4.0f, 1.0f);
        }
    }

    // Zonas pintadas: cada efecto con su color; los nombres se escalonan
    for (int i = 0; i < numEffects; ++i)
    {
        const juce::Colour colour (effects[i].colour);
        const auto& lane = processor.lanes[(size_t) i];
        for (int n = 0; n < lane.getNumRanges(); ++n)
        {
            const float x1 = xFor (lane.getRange (n).getStart()), x2 = xFor (lane.getRange (n).getEnd());
            g.setColour (colour.withAlpha (0.16f));
            g.fillRect (x1, 24.0f, x2 - x1, (float) getHeight() - 28.0f);
            g.setColour (colour);
            g.fillRect (x1, (float) getHeight() - 8.0f - 5.0f * (float) i, x2 - x1, 3.0f);
            g.setFont (font (11.0f));
            g.drawText (effects[i].name, (int) x1 + 4, 26 + 14 * i, 90, 14, juce::Justification::centredLeft);
        }
    }

    if (! drag.isEmpty())
    {
        g.setColour ((erasing ? colours::dim : colours::text).withAlpha (0.25f));
        g.fillRect (xFor (drag.getStart()), 24.0f, xFor (drag.getEnd()) - xFor (drag.getStart()), (float) getHeight() - 28.0f);
    }
    if (capture.playing.load())
    {
        g.setColour (capture.recording.load() ? juce::Colour (0xffff6b81) : colours::text);
        g.fillRect (xFor (capture.position.load()), 20.0f, 2.0f, (float) getHeight() - 22.0f);
    }
}

void VFCSWaveform::mouseDown (const juce::MouseEvent& e)
{
    anchor = sampleAt (e.position.x);
    drag = {};
}

void VFCSWaveform::mouseDrag (const juce::MouseEvent& e)
{
    if (processor.capture.end() == 0) return;
    drag = juce::Range<int>::between (anchor, sampleAt (e.position.x));
    repaint();
}

void VFCSWaveform::mouseUp (const juce::MouseEvent& e)
{
    processor.paintRange (drag, brush, erasing || e.mods.isRightButtonDown());
    drag = {};
    processor.update();
    repaint();
}

void VFCSWaveform::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    const int a = processor.capture.start(), b = processor.capture.end();
    if (b - a <= getWidth() || juce::approximatelyEqual (w.deltaY, 0.0f)) return;
    const int focus = sampleAt (e.position.x);
    const int length = juce::jlimit (getWidth(), b - a, (int) ((float) view().getLength() * (w.deltaY > 0 ? 0.8f : 1.25f)));
    const int start = juce::jlimit (a, b - length, focus - (int) (e.position.x / (float) getWidth() * (float) length));
    zoom = { start, start + length };
    zoomed = length < b - a;
    repaint();
}

void ResultView::paint (juce::Graphics& g)
{
    const Effect& fx = effects[effect];
    const juce::Colour colour (fx.colour);
    drawCard (g, getLocalBounds().toFloat(), 14.0f, colours::well);
    g.setColour (colour);
    g.setFont (font (13.0f));
    g.drawText (juce::String ("Resultado de ") + fx.name, 16, 8, 300, 18, juce::Justification::centredLeft);

    auto& capture = processor.capture;
    const juce::ScopedLock take (capture.resizeLock);
    const juce::ScopedLock view (processor.viewLock);
    const auto& lane = processor.lanes[(size_t) effect];
    auto r = processor.lastPainted[(size_t) effect];
    if (! lane.overlapsRange (r) && ! lane.isEmpty()) r = lane.getRange (lane.getNumRanges() - 1);
    if (lane.isEmpty() || capture.end() == 0)
    {
        g.setColour (colours::dim);
        g.setFont (font (14.0f, false));
        g.drawText (juce::String::fromUTF8 ("Pinta este efecto sobre la voz para ver cómo queda"),
                    getLocalBounds(), juce::Justification::centred);
        return;
    }

    const int rate = (int) capture.sampleRate();
    const int before = effect == 0 ? processor.stutterLead() : effect == 5 ? rate * 3 / 2 : 0;
    const int after = effect == 6 ? rate * 3 / 2 : effect == 0 ? processor.stutterSlice() * 2 : 0;
    const int from = juce::jmax (0, r.getStart() - before - rate / 20);
    const int to = effect == 0 ? r.getStart() + after : r.getEnd() + after + rate / 20;
    const float left = 100.0f, width = (float) getWidth() - left - 16.0f;
    auto xFor = [&] (int s) { return left + width * (float) (s - from) / (float) juce::jmax (1, to - from); };

    auto row = [&] (const float* data, int length, float middle, juce::Colour c, const char* label)
    {
        g.setColour (colours::dim);
        g.setFont (font (12.0f));
        g.drawText (label, 16, (int) middle - 10, 80, 20, juce::Justification::centredLeft);
        g.setColour (c);
        for (int x = 0; x < (int) width; ++x)
        {
            const int a = from + (int) ((double) x / width * (to - from));
            const int b = juce::jmin (length, juce::jmax (a + 1, from + (int) ((double) (x + 1) / width * (to - from))));
            if (a >= b) continue;
            const auto m = juce::FloatVectorOperations::findMinAndMax (data + a, b - a);
            g.drawVerticalLine ((int) left + x, middle - m.getEnd() * 34.0f, middle - m.getStart() * 34.0f + 1.0f);
        }
    };
    row (capture.data (0), capture.end(), 66.0f, colours::dim.withAlpha (0.7f), "Original");
    if (processor.result.getNumSamples() > 0)
        row (processor.result.getReadPointer (0), processor.result.getNumSamples(), 134.0f, colour, "Con efecto");

    if (effect == 0) // ye | ye | yes
    {
        const int slice = processor.stutterSlice(), reps = processor.stutterLead() / juce::jmax (1, slice);
        g.setFont (font (11.0f));
        for (int k = reps; k >= 0; --k)
        {
            const float x1 = xFor (r.getStart() - k * slice), x2 = xFor (k > 0 ? r.getStart() - (k - 1) * slice : to);
            g.setColour (colour.withAlpha (k > 0 ? 0.9f : 0.5f));
            g.drawRoundedRectangle (x1 + 1.0f, 96.0f, x2 - x1 - 2.0f, 76.0f, 5.0f, 1.2f);
            g.drawText (k > 0 ? "rep. " + juce::String (reps - k + 1) : juce::String ("tu frase"),
                        (int) x1 + 5, 98, (int) (x2 - x1), 14, juce::Justification::centredLeft);
        }
    }
    else
    {
        g.setColour (colour.withAlpha (0.12f));
        g.fillRect (xFor (r.getStart()), 30.0f, xFor (r.getEnd()) - xFor (r.getStart()), (float) getHeight() - 38.0f);
    }
}

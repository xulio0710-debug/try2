#include "VFCSComponents.h"

namespace vfcs
{
Knob::Knob (APVTS& s, const juce::String& id, const juce::String& t, juce::Colour accent) : title (t)
{
    slider.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
    slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 90, 20);
    slider.setColour (juce::Slider::rotarySliderFillColourId, accent);
    addAndMakeVisible (slider);
    attachment = std::make_unique<APVTS::SliderAttachment> (s, id, slider);
    auto* p = s.getParameter (id);
    slider.setDoubleClickReturnValue (true, p->convertFrom0to1 (p->getDefaultValue()));
}

void Knob::paint (juce::Graphics& g)
{
    g.setColour (colours::dim);
    g.setFont (font (11.0f));
    g.drawText (title, getLocalBounds().removeFromTop (16), juce::Justification::centred);
}

Toggle::Toggle (APVTS& s, const juce::String& id)
    : attachment (std::make_unique<APVTS::ButtonAttachment> (s, id, *this)) {}

Segmented::Segmented (APVTS& s, const juce::String& id)
{
    auto* p = s.getParameter (id);
    for (auto& name : p->getAllValueStrings())
    {
        auto* b = buttons.add (new juce::TextButton (name));
        const int index = buttons.size() - 1;
        b->onClick = [this, index] { attachment->setValueAsCompleteGesture ((float) index); };
        addAndMakeVisible (b);
    }
    attachment = std::make_unique<juce::ParameterAttachment> (*p, [this] (float v)
    {
        for (int i = 0; i < buttons.size(); ++i)
            buttons[i]->setToggleState (i == juce::roundToInt (v), juce::dontSendNotification);
    });
    attachment->sendInitialUpdate();
}

void Segmented::resized()
{
    const int w = getWidth() / juce::jmax (1, buttons.size());
    for (int i = 0; i < buttons.size(); ++i)
        buttons[i]->setBounds (i * w, 0, w - 4, getHeight());
}

void EffectButton::paintButton (juce::Graphics& g, bool over, bool)
{
    const juce::Colour colour (effects[index].colour);
    const bool on = getToggleState();
    drawCard (g, getLocalBounds().toFloat(), 12.0f,
              on ? colours::card.interpolatedWith (colour, 0.16f) : (over ? colours::card.brighter (0.1f) : colours::card),
              on ? colour : colours::line);
    drawIcon (g, effects[index].icon, { 14.0f, (float) getHeight() * 0.5f - 11.0f, 22.0f, 22.0f }, colour);
    g.setColour (on ? colours::text : colours::dim);
    g.setFont (font (13.0f));
    g.drawText (effects[index].name, 44, 0, getWidth() - 46, getHeight(), juce::Justification::centredLeft);
}

void EffectPanel::show (int effect)
{
    current = effect;
    controls.clear();
    const juce::Colour accent (effects[effect].colour);
    struct K { const char* id; const char* title; };
    const std::vector<K> knobs[] = {
        { { "stutterRepeats", "REPEATS" }, { "stutterRate", "RATE" }, { "stutterFade", "FADE IN" }, { "stutterPan", "PAN" }, { "stutterOutput", "OUTPUT" } },
        { { "tapeTime", "TIME" }, { "tapeSpeed", "SPEED" }, { "tapeMix", "MIX" } },
        { { "distDrive", "DRIVE" }, { "distTone", "TONE" }, { "distMix", "MIX" } },
        { { "phoneLowCut", "LOW CUT" }, { "phoneHighCut", "HIGH CUT" }, { "phoneReso", "RESONANCE" }, { "phoneMix", "MIX" } },
        { { "modRate", "RATE" }, { "modDepth", "DEPTH" }, { "modWidth", "WIDTH" }, { "modMix", "MIX" } },
        { { "verbSize", "SIZE" }, { "verbDecay", "DECAY" }, { "verbTone", "TONE" }, { "verbMix", "MIX" } },
        { { "revSize", "SIZE" }, { "revDecay", "DECAY" }, { "revTone", "TONE" }, { "revMix", "MIX" } } };
    const char* autos[] = { "stutterAuto", "tapeAuto", "distAuto", "phoneAuto", "modAuto", "verbAuto", "revAuto" };
    const char* modes[] = { nullptr, "tapeCurve", "distMode", nullptr, "modAlgo", nullptr, nullptr };

    auto add = [this] (juce::Component* c, juce::Rectangle<int> r)
    { controls.add (c); addAndMakeVisible (c); c->setBounds (r); };

    add (new Toggle (state, autos[effect]), { 20, 100, 140, 24 });
    int x = 1052 - 20 - 104 * (int) knobs[effect].size();
    for (auto& k : knobs[effect])
    {
        add (new Knob (state, k.id, k.title, accent), { x, 14, 104, 122 });
        x += 104;
    }
    if (modes[effect] != nullptr)
        add (new Segmented (state, modes[effect]), { 196, 60, effect == 4 ? 380 : 270, 34 });
    for (auto* c : controls)
        c->sendLookAndFeelChange();
    repaint();
}

void EffectPanel::paint (juce::Graphics& g)
{
    drawCard (g, getLocalBounds().toFloat(), 14.0f);
    const float left = current == 0 ? 504.0f : (current == 1 || current == 2) ? 712.0f : 608.0f;
    drawCard (g, { left, 8.0f, 1044.0f - left, 134.0f }, 10.0f, colours::well);
    g.setColour (juce::Colour (effects[current].colour));
    g.fillRoundedRectangle (0.0f, 24.0f, 4.0f, 102.0f, 2.0f);
    g.setFont (font (20.0f));
    g.drawText (effects[current].name, 20, 34, 170, 28, juce::Justification::centredLeft);
    g.setColour (colours::dim);
    g.setFont (font (12.0f, false));
    g.drawText (juce::String::fromUTF8 (effects[current].info), 20, 64, 170, 20, juce::Justification::centredLeft);

    if (current != 3) return;
    // Curva del filtro de teléfono
    juce::Rectangle<float> r (196.0f, 16.0f, 380.0f, 118.0f);
    drawCard (g, r, 10.0f, colours::well);
    const float low = state.getRawParameterValue ("phoneLowCut")->load();
    const float high = state.getRawParameterValue ("phoneHighCut")->load();
    const float reso = state.getRawParameterValue ("phoneReso")->load() / 100.0f;
    juce::Path p;
    for (int i = 0; i <= 180; ++i)
    {
        const float f = 20.0f * std::pow (1000.0f, (float) i / 180.0f);
        float m = 1.0f / std::sqrt ((1.0f + std::pow (low / f, 4.0f)) * (1.0f + std::pow (f / high, 4.0f)));
        for (float edge : { low, high })
            m *= 1.0f + reso * std::exp (-8.0f * std::pow (std::log10 (f / edge), 2.0f) * 4.0f);
        const float y = r.getY() + 36.0f - juce::jlimit (-60.0f, 12.0f, 20.0f * std::log10 (m + 1.0e-6f)) * 1.4f;
        const float x = r.getX() + 6.0f + (r.getWidth() - 12.0f) * (float) i / 180.0f;
        if (i == 0) p.startNewSubPath (x, juce::jmin (y, r.getBottom() - 4.0f));
        else        p.lineTo (x, juce::jmin (y, r.getBottom() - 4.0f));
    }
    g.setColour (juce::Colour (effects[3].colour));
    g.strokePath (p, juce::PathStrokeType (2.0f));
}
}

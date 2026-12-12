#pragma once
#include "PluginProcessor.h"

class MasterLookAndFeel : public juce::LookAndFeel_V4
{
public:
    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider&) override
    {
        auto b = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (6.0f);
        const float r = juce::jmin (b.getWidth(), b.getHeight()) * 0.5f;
        const auto c = b.getCentre();
        const float ang = startAngle + pos * (endAngle - startAngle);

        juce::Path bg;
        bg.addCentredArc (c.x, c.y, r, r, 0.0f, startAngle, endAngle, true);
        g.setColour (juce::Colour (0xff2a2f3a));
        g.strokePath (bg, juce::PathStrokeType (4.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        juce::Path val;
        val.addCentredArc (c.x, c.y, r, r, 0.0f, startAngle, ang, true);
        g.setColour (juce::Colour (0xff35d0ba));
        g.strokePath (val, juce::PathStrokeType (4.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        juce::Path p;
        p.addRectangle (-1.5f, -r + 7.0f, 3.0f, r * 0.42f);
        g.setColour (juce::Colours::white);
        g.fillPath (p, juce::AffineTransform::rotation (ang).translated (c.x, c.y));
    }
};

class AutoMasterEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit AutoMasterEditor (AutoMasterProcessor&);
    ~AutoMasterEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;

    AutoMasterProcessor& proc;
    MasterLookAndFeel laf;

    struct Knob
    {
        juce::Slider slider;
        juce::Label label;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> att;
    };
    static constexpr int kNumKnobs = 14;
    Knob knobs[kNumKnobs];

    juce::TextButton analyzeBtn { "ANALYZE & AUTO-MASTER" };
    juce::ToggleButton bypassBtn { "Bypass" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> bypassAtt;

    juce::String statusText;
    float peakDb = -100.f, lufs = -100.f, limGr = 0.f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AutoMasterEditor)
};

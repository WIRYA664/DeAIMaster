#include "PluginEditor.h"

namespace
{
struct KnobDef { int param; const char* caption; };
const KnobDef kKnobDefs[] = {
    { AutoMasterProcessor::PInGain,    "Input dB" },
    { AutoMasterProcessor::PHarshFreq, "Harsh Hz" },
    { AutoMasterProcessor::PDeHarsh,   "De-Harsh %" },
    { AutoMasterProcessor::PDeAir,     "De-Air %" },
    { AutoMasterProcessor::PLp,        "Low-Pass Hz" },
    { AutoMasterProcessor::PWarmth,    "Warmth dB" },
    { AutoMasterProcessor::PWidth,     "Width %" },
    { AutoMasterProcessor::PBassMono,  "Bass Mono Hz" },
    { AutoMasterProcessor::PTransient, "Transient %" },
    { AutoMasterProcessor::PSat,       "Saturation %" },
    { AutoMasterProcessor::PGlue,      "Glue %" },
    { AutoMasterProcessor::PMakeup,    "Makeup dB" },
    { AutoMasterProcessor::PTarget,    "Target LUFS" },
    { AutoMasterProcessor::PCeiling,   "Ceiling dB" },
};
}

AutoMasterEditor::AutoMasterEditor (AutoMasterProcessor& p)
    : AudioProcessorEditor (&p), proc (p)
{
    setLookAndFeel (&laf);

    for (int i = 0; i < kNumKnobs; ++i)
    {
        auto& k = knobs[i];
        const char* id = AutoMasterProcessor::kIds[kKnobDefs[i].param];

        k.slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        k.slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 80, 16);
        k.slider.setColour (juce::Slider::textBoxTextColourId, juce::Colours::white);
        k.slider.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        addAndMakeVisible (k.slider);

        k.label.setText (kKnobDefs[i].caption, juce::dontSendNotification);
        k.label.setJustificationType (juce::Justification::centred);
        k.label.setColour (juce::Label::textColourId, juce::Colour (0xff9aa4b2));
        addAndMakeVisible (k.label);

        k.att = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, id, k.slider);

        if (auto* par = proc.apvts.getParameter (id))
            k.slider.setDoubleClickReturnValue (true, (double) par->convertFrom0to1 (par->getDefaultValue()));
    }

    analyzeBtn.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff35d0ba));
    analyzeBtn.setColour (juce::TextButton::textColourOffId, juce::Colour (0xff0b0e14));
    analyzeBtn.onClick = [this]
    {
        const int st = proc.getAnalysisState();
        if (st == 0)      proc.requestAnalysis();
        else if (st == 1) proc.requestStop();
    };
    addAndMakeVisible (analyzeBtn);

    bypassBtn.setColour (juce::ToggleButton::textColourId, juce::Colours::white);
    addAndMakeVisible (bypassBtn);
    bypassAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
        proc.apvts, AutoMasterProcessor::kIds[AutoMasterProcessor::PBypass], bypassBtn);

    setSize (790, 450);
    startTimerHz (30);
}

AutoMasterEditor::~AutoMasterEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void AutoMasterEditor::timerCallback()
{
    const int st = proc.getAnalysisState();
    if (st == 2) proc.applyAnalysisResults();   // aman: dijalankan di thread UI

    const int now = proc.getAnalysisState();
    if (now == 1)
    {
        statusText = "Analyzing... " + juce::String ((int) (proc.getAnalysisProgress() * 100.f))
                     + "%  (play the loudest part of the song; press again to finish)";
        analyzeBtn.setButtonText ("STOP & APPLY");
    }
    else
    {
        analyzeBtn.setButtonText ("ANALYZE & AUTO-MASTER");
        const int msg = proc.getAnalysisMsg();
        if (msg == 1)      statusText = "Done. Settings applied automatically - fine-tune by ear.";
        else if (msg == 2) statusText = "Not enough signal. Play the track, then press Analyze again.";
        else               statusText = "Play the track, press ANALYZE, and the plugin sets the chain for you.";
    }

    peakDb = proc.meterPeakDb.load();
    lufs   = proc.meterLufs.load();
    limGr  = proc.meterLimGr.load();
    repaint();
}

void AutoMasterEditor::paint (juce::Graphics& g)
{
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff10141c), 0.f, 0.f,
                                             juce::Colour (0xff0a0c12), 0.f, (float) getHeight(), false));
    g.fillAll();

    g.setColour (juce::Colours::white);
    g.setFont (juce::FontOptions (26.0f, juce::Font::bold));
    g.drawText ("DeAI MASTER", 20, 12, 300, 34, juce::Justification::centredLeft);
    g.setColour (juce::Colour (0xff9aa4b2));
    g.setFont (juce::FontOptions (12.0f));
    g.drawText ("automatic mastering for AI-generated music", 22, 44, 360, 16, juce::Justification::centredLeft);

    // footer: meter + status
    auto foot = getLocalBounds().removeFromBottom (70).reduced (20, 8);
    g.setColour (juce::Colour (0xff9aa4b2));
    g.setFont (juce::FontOptions (13.0f));
    g.drawText (statusText, foot.removeFromTop (22), juce::Justification::centredLeft);

    auto meter = foot.removeFromTop (14).toFloat();
    g.setColour (juce::Colour (0xff1c212b));
    g.fillRoundedRectangle (meter.removeFromLeft (360.f), 4.f);
    const float frac = juce::jlimit (0.f, 1.f, (peakDb + 36.f) / 36.f);
    g.setColour (peakDb > -0.5f ? juce::Colours::orangered : juce::Colour (0xff35d0ba));
    g.fillRoundedRectangle (20.f, meter.getY(), 360.f * frac, 14.f, 4.f);

    g.setColour (juce::Colours::white);
    g.drawText ("Peak " + juce::String (peakDb, 1) + " dB    Loudness " + juce::String (lufs, 1)
                    + " LUFS    Limiter GR " + juce::String (limGr, 1) + " dB",
                400, (int) meter.getY() - 3, 370, 20, juce::Justification::centredLeft);
}

void AutoMasterEditor::resized()
{
    auto area = getLocalBounds();
    auto header = area.removeFromTop (70);
    analyzeBtn.setBounds (header.removeFromRight (250).reduced (10, 16));
    bypassBtn.setBounds (header.removeFromRight (90).reduced (6, 22));

    area.removeFromBottom (70);
    area.reduce (14, 4);

    const int cols = 7;
    const int cw = area.getWidth() / cols;
    const int rh = area.getHeight() / 2;
    for (int i = 0; i < kNumKnobs; ++i)
    {
        auto cell = juce::Rectangle<int> (area.getX() + (i % cols) * cw, area.getY() + (i / cols) * rh, cw, rh);
        knobs[i].label.setBounds (cell.removeFromTop (18));
        knobs[i].slider.setBounds (cell);
    }
}

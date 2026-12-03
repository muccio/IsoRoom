#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include "PluginProcessor.h"
#include "dsp/ContourFilterBank.h"

#include <memory>

namespace isoroom
{

class IsoRoomLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    IsoRoomLookAndFeel();

    void drawRotarySlider(juce::Graphics& g,
                          int x,
                          int y,
                          int width,
                          int height,
                          float sliderPosProportional,
                          float rotaryStartAngle,
                          float rotaryEndAngle,
                          juce::Slider& slider) override;

    void drawToggleButton(juce::Graphics& g,
                          juce::ToggleButton& button,
                          bool shouldDrawButtonAsHighlighted,
                          bool shouldDrawButtonAsDown) override;
};

class ContourGraphComponent final : public juce::Component,
                                    private juce::Timer
{
public:
    explicit ContourGraphComponent(IsoRoomAudioProcessor& p);
    ~ContourGraphComponent() override;

    void paint(juce::Graphics& g) override;

private:
    void timerCallback() override;
    void refreshCurveCache();

    IsoRoomAudioProcessor& processor_;
    dsp::ContourFilterBank previewBank_;
    dsp::ContourFilterBank::Parameters lastParams_ {};
    double lastSampleRate_ { 0.0 };
    bool hasCached_ { false };

    float inMeterDb_ { -100.0f };
    float outMeterDb_ { -100.0f };
};

class IsoRoomAudioProcessorEditor final : public juce::AudioProcessorEditor
{
public:
    explicit IsoRoomAudioProcessorEditor(IsoRoomAudioProcessor& p);
    ~IsoRoomAudioProcessorEditor() override;

    void paint(juce::Graphics& g) override;
    void resized() override;

private:
    struct KnobControl
    {
        juce::Slider slider;
        juce::Label titleLabel;
        juce::Label valueLabel;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    };

    void setupKnob(KnobControl& knob,
                   const juce::String& title,
                   const juce::String& paramId,
                   const juce::String& suffix,
                   juce::Colour accentColour);

    void applyPreset(float refPhon, float listenVolDb, float amountPct, bool subGuard);
    void refreshLinkedControlStates();

    IsoRoomAudioProcessor& processor_;
    IsoRoomLookAndFeel lookAndFeel_;
    ContourGraphComponent graph_;

    KnobControl listenVolKnob_;
    KnobControl refKnob_;
    KnobControl monKnob_;
    KnobControl amountKnob_;
    KnobControl subGuardFreqKnob_;
    KnobControl trimKnob_;

    juce::ToggleButton linkVolToggle_  { "LINK VOL" };
    juce::ToggleButton subGuardToggle_ { "SUB GUARD" };
    juce::ToggleButton eqBypassToggle_ { "EQ BYPASS" };

    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> linkVolAttachment_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> subGuardAttachment_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> eqBypassAttachment_;

    juce::TextButton presetNight_  { "Night -25" };
    juce::TextButton presetDesk_   { "Desk -15" };
    juce::TextButton presetLoud_   { "Loud +8" };
    juce::TextButton presetFlat_   { "0 dB Ref" };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(IsoRoomAudioProcessorEditor)
};

} // namespace isoroom

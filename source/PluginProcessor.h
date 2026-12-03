#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "dsp/ContourFilterBank.h"

#include <atomic>

namespace isoroom
{

class IsoRoomAudioProcessor final : public juce::AudioProcessor
{
public:
    struct ParamIDs
    {
        static constexpr const char* refLevel     = "refLevel";
        static constexpr const char* monLevel     = "monLevel";
        static constexpr const char* listenVolume = "listenVolume";
        static constexpr const char* linkVolume   = "linkVolume";
        static constexpr const char* amount       = "amount";
        static constexpr const char* subGuardOn   = "subGuardOn";
        static constexpr const char* subGuardHz   = "subGuardHz";
        static constexpr const char* outputTrim   = "outputTrim";
        static constexpr const char* eqBypass     = "eqBypass";
        static constexpr const char* bypass       = "bypass";
    };

    IsoRoomAudioProcessor();
    ~IsoRoomAudioProcessor() override = default;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;

    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }

    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    juce::AudioProcessorParameter* getBypassParameter() const override;

    juce::AudioProcessorValueTreeState& getAPVTS() noexcept { return apvts_; }
    const juce::AudioProcessorValueTreeState& getAPVTS() const noexcept { return apvts_; }

    dsp::ContourFilterBank::Parameters getCurrentFilterParameters() const noexcept;
    double getSampleRateSafe() const noexcept;

    float getInputLevelDb() const noexcept { return inputLevelDb_.load(std::memory_order_relaxed); }
    float getOutputLevelDb() const noexcept { return outputLevelDb_.load(std::memory_order_relaxed); }

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

private:
    juce::AudioProcessorValueTreeState apvts_;
    dsp::ContourFilterBank filterBank_;

    std::atomic<float>* refLevelParam_     { nullptr };
    std::atomic<float>* monLevelParam_     { nullptr };
    std::atomic<float>* listenVolumeParam_ { nullptr };
    std::atomic<float>* linkVolumeParam_   { nullptr };
    std::atomic<float>* amountParam_       { nullptr };
    std::atomic<float>* subGuardOnParam_   { nullptr };
    std::atomic<float>* subGuardHzParam_   { nullptr };
    std::atomic<float>* outputTrimParam_   { nullptr };
    std::atomic<float>* eqBypassParam_     { nullptr };
    std::atomic<float>* bypassParam_       { nullptr };

    std::atomic<float> inputLevelDb_  { -100.0f };
    std::atomic<float> outputLevelDb_ { -100.0f };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(IsoRoomAudioProcessor)
};

} // namespace isoroom

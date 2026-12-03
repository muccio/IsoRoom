#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <algorithm>
#include <cmath>

namespace isoroom
{
namespace
{

float computePeakDb(const juce::AudioBuffer<float>& buffer) noexcept
{
    float peak = 0.0f;
    for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
        peak = std::max(peak, buffer.getMagnitude(ch, 0, buffer.getNumSamples()));

    return peak > 1e-5f ? juce::Decibels::gainToDecibels(peak, -100.0f) : -100.0f;
}

} // namespace

IsoRoomAudioProcessor::IsoRoomAudioProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts_(*this, nullptr, "PARAMETERS", createParameterLayout())
{
    refLevelParam_     = apvts_.getRawParameterValue(ParamIDs::refLevel);
    monLevelParam_     = apvts_.getRawParameterValue(ParamIDs::monLevel);
    listenVolumeParam_ = apvts_.getRawParameterValue(ParamIDs::listenVolume);
    linkVolumeParam_   = apvts_.getRawParameterValue(ParamIDs::linkVolume);
    amountParam_       = apvts_.getRawParameterValue(ParamIDs::amount);
    subGuardOnParam_   = apvts_.getRawParameterValue(ParamIDs::subGuardOn);
    subGuardHzParam_   = apvts_.getRawParameterValue(ParamIDs::subGuardHz);
    outputTrimParam_   = apvts_.getRawParameterValue(ParamIDs::outputTrim);
    eqBypassParam_     = apvts_.getRawParameterValue(ParamIDs::eqBypass);
    bypassParam_       = apvts_.getRawParameterValue(ParamIDs::bypass);
}

juce::AudioProcessorValueTreeState::ParameterLayout IsoRoomAudioProcessor::createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { ParamIDs::refLevel, 1 },
        "Reference Level",
        juce::NormalisableRange<float>(40.0f, 90.0f, 0.1f),
        80.0f,
        juce::AudioParameterFloatAttributes().withLabel("phon")));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { ParamIDs::monLevel, 1 },
        "Monitoring Level",
        juce::NormalisableRange<float>(20.0f, 90.0f, 0.1f),
        65.0f,
        juce::AudioParameterFloatAttributes().withLabel("phon")));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { ParamIDs::listenVolume, 1 },
        "Listen Volume",
        juce::NormalisableRange<float>(-45.0f, 10.0f, 0.1f),
        0.0f,
        juce::AudioParameterFloatAttributes().withLabel("dB")));

    params.push_back(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID { ParamIDs::linkVolume, 1 },
        "Link Listen Volume",
        true));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { ParamIDs::amount, 1 },
        "Compensation",
        juce::NormalisableRange<float>(0.0f, 150.0f, 1.0f),
        100.0f,
        juce::AudioParameterFloatAttributes().withLabel("%")));

    params.push_back(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID { ParamIDs::subGuardOn, 1 },
        "Sub Guard",
        false));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { ParamIDs::subGuardHz, 1 },
        "Sub Guard Freq",
        juce::NormalisableRange<float>(20.0f, 60.0f, 0.5f),
        30.0f,
        juce::AudioParameterFloatAttributes().withLabel("Hz")));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { ParamIDs::outputTrim, 1 },
        "Output Trim",
        juce::NormalisableRange<float>(-18.0f, 18.0f, 0.1f),
        0.0f,
        juce::AudioParameterFloatAttributes().withLabel("dB")));

    params.push_back(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID { ParamIDs::eqBypass, 1 },
        "EQ Bypass",
        false));

    params.push_back(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID { ParamIDs::bypass, 1 },
        "Bypass",
        false));

    return { params.begin(), params.end() };
}

void IsoRoomAudioProcessor::prepareToPlay(double sampleRate, int /*samplesPerBlock*/)
{
    const auto numChannels = static_cast<std::size_t>(std::max(1, getTotalNumOutputChannels()));
    filterBank_.prepare(sampleRate, numChannels);
    filterBank_.setParameters(getCurrentFilterParameters());
    filterBank_.snapToTarget();
}

void IsoRoomAudioProcessor::releaseResources()
{
    filterBank_.reset();
}

bool IsoRoomAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    const auto mainOut = layouts.getMainOutputChannelSet();
    if (mainOut != juce::AudioChannelSet::mono() &&
        mainOut != juce::AudioChannelSet::stereo())
        return false;

    return layouts.getMainInputChannelSet() == mainOut;
}

dsp::ContourFilterBank::Parameters IsoRoomAudioProcessor::getCurrentFilterParameters() const noexcept
{
    dsp::ContourFilterBank::Parameters p {};
    p.referencePhon      = static_cast<double>(refLevelParam_->load(std::memory_order_relaxed));
    p.monitoringPhon     = static_cast<double>(monLevelParam_->load(std::memory_order_relaxed));
    p.listenVolumeDb     = static_cast<double>(listenVolumeParam_->load(std::memory_order_relaxed));
    p.linkListenVolume   = linkVolumeParam_->load(std::memory_order_relaxed) > 0.5f;
    p.compensationAmount = static_cast<double>(amountParam_->load(std::memory_order_relaxed)) * 0.01;
    p.subGuardEnabled    = subGuardOnParam_->load(std::memory_order_relaxed) > 0.5f;
    p.subGuardHz         = static_cast<double>(subGuardHzParam_->load(std::memory_order_relaxed));
    p.outputTrimDb       = static_cast<double>(outputTrimParam_->load(std::memory_order_relaxed));
    p.eqBypassed         = eqBypassParam_->load(std::memory_order_relaxed) > 0.5f;
    p.bypassed           = bypassParam_->load(std::memory_order_relaxed) > 0.5f;
    return p;
}

double IsoRoomAudioProcessor::getSampleRateSafe() const noexcept
{
    const double sr = getSampleRate();
    return sr > 0.0 ? sr : 48000.0;
}

void IsoRoomAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer,
                                         juce::MidiBuffer& midiMessages)
{
    juce::ScopedNoDenormals noDenormals;
    midiMessages.clear();

    const int totalNumInputChannels  = getTotalNumInputChannels();
    const int totalNumOutputChannels = getTotalNumOutputChannels();

    for (int ch = totalNumInputChannels; ch < totalNumOutputChannels; ++ch)
        buffer.clear(ch, 0, buffer.getNumSamples());

    const float inDb = computePeakDb(buffer);
    const float prevIn = inputLevelDb_.load(std::memory_order_relaxed);
    inputLevelDb_.store(inDb > prevIn ? inDb : prevIn * 0.9f + inDb * 0.1f, std::memory_order_relaxed);

    filterBank_.setParameters(getCurrentFilterParameters());
    filterBank_.processBlock(buffer.getArrayOfWritePointers(),
                             static_cast<std::size_t>(totalNumOutputChannels),
                             static_cast<std::size_t>(buffer.getNumSamples()));

    const float outDb = computePeakDb(buffer);
    const float prevOut = outputLevelDb_.load(std::memory_order_relaxed);
    outputLevelDb_.store(outDb > prevOut ? outDb : prevOut * 0.9f + outDb * 0.1f, std::memory_order_relaxed);
}

juce::AudioProcessorEditor* IsoRoomAudioProcessor::createEditor()
{
    return new IsoRoomAudioProcessorEditor(*this);
}

juce::AudioProcessorParameter* IsoRoomAudioProcessor::getBypassParameter() const
{
    return apvts_.getParameter(ParamIDs::bypass);
}

void IsoRoomAudioProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    const auto state = apvts_.copyState();
    if (const auto xml = state.createXml())
        copyXmlToBinary(*xml, destData);
}

void IsoRoomAudioProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    if (const auto xml = getXmlFromBinary(data, sizeInBytes))
    {
        if (xml->hasTagName(apvts_.state.getType()))
            apvts_.replaceState(juce::ValueTree::fromXml(*xml));
    }
}

} // namespace isoroom

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new isoroom::IsoRoomAudioProcessor();
}

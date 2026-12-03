#include "PluginEditor.h"
#include "dsp/Iso226.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace isoroom
{
namespace
{

const juce::Colour kBgTop        { 0xff10141b };
const juce::Colour kBgBottom     { 0xff090c11 };
const juce::Colour kPanelBg      { 0xff151b24 };
const juce::Colour kPanelBorder  { 0xff253041 };
const juce::Colour kTextPrimary  { 0xffeef2f7 };
const juce::Colour kTextMuted    { 0xff8c9bb0 };
const juce::Colour kAccentCyan   { 0xff38bdf8 };
const juce::Colour kAccentAmber  { 0xfff59e0b };
const juce::Colour kAccentMint   { 0xff34d399 };
const juce::Colour kAccentCoral  { 0xfff87171 };

bool paramsDiffer(const dsp::ContourFilterBank::Parameters& a,
                  const dsp::ContourFilterBank::Parameters& b) noexcept
{
    return std::abs(a.referencePhon - b.referencePhon) > 1e-4 ||
           std::abs(a.monitoringPhon - b.monitoringPhon) > 1e-4 ||
           std::abs(a.listenVolumeDb - b.listenVolumeDb) > 1e-3 ||
           a.linkListenVolume != b.linkListenVolume ||
           std::abs(a.compensationAmount - b.compensationAmount) > 1e-4 ||
           a.subGuardEnabled != b.subGuardEnabled ||
           std::abs(a.subGuardHz - b.subGuardHz) > 1e-3 ||
           std::abs(a.outputTrimDb - b.outputTrimDb) > 1e-3 ||
           a.eqBypassed != b.eqBypassed ||
           a.bypassed != b.bypassed;
}

} // namespace

IsoRoomLookAndFeel::IsoRoomLookAndFeel()
{
    setColour(juce::TextButton::buttonColourId, juce::Colour(0xff1c2430));
    setColour(juce::TextButton::buttonOnColourId, juce::Colour(0xff273446));
    setColour(juce::TextButton::textColourOffId, kTextPrimary);
    setColour(juce::TextButton::textColourOnId, kAccentCyan);
}

void IsoRoomLookAndFeel::drawRotarySlider(juce::Graphics& g,
                                          int x,
                                          int y,
                                          int width,
                                          int height,
                                          float sliderPos,
                                          float rotaryStartAngle,
                                          float rotaryEndAngle,
                                          juce::Slider& slider)
{
    const auto bounds = juce::Rectangle<int>(x, y, width, height).toFloat().reduced(6.0f);
    const float radius = std::min(bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const auto center = bounds.getCentre();
    const float angle = rotaryStartAngle + sliderPos * (rotaryEndAngle - rotaryStartAngle);
    const auto accent = slider.findColour(juce::Slider::rotarySliderFillColourId);

    const float arcRadius = radius - 4.0f;
    juce::Path trackArc;
    trackArc.addCentredArc(center.x, center.y, arcRadius, arcRadius, 0.0f,
                           rotaryStartAngle, rotaryEndAngle, true);
    g.setColour(juce::Colour(0xff253041));
    g.strokePath(trackArc, juce::PathStrokeType(3.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    juce::Path valueArc;
    valueArc.addCentredArc(center.x, center.y, arcRadius, arcRadius, 0.0f,
                           rotaryStartAngle, angle, true);
    g.setColour(slider.isEnabled() ? accent : kTextMuted.withAlpha(0.4f));
    g.strokePath(valueArc, juce::PathStrokeType(3.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    const float capRadius = std::max(6.0f, arcRadius - 7.0f);
    juce::ColourGradient capGrad(juce::Colour(0xff242e3d), center.x, center.y - capRadius,
                                 juce::Colour(0xff121821), center.x, center.y + capRadius, false);
    g.setGradientFill(capGrad);
    g.fillEllipse(center.x - capRadius, center.y - capRadius, capRadius * 2.0f, capRadius * 2.0f);

    g.setColour(juce::Colour(0xff334155));
    g.drawEllipse(center.x - capRadius, center.y - capRadius, capRadius * 2.0f, capRadius * 2.0f, 1.0f);

    juce::Path pointer;
    const float ptrLen = capRadius * 0.65f;
    pointer.addRoundedRectangle(-1.5f, -capRadius + 3.0f, 3.0f, ptrLen, 1.5f);
    pointer.applyTransform(juce::AffineTransform::rotation(angle).translated(center.x, center.y));
    g.setColour(slider.isEnabled() ? kTextPrimary : kTextMuted);
    g.fillPath(pointer);
}

void IsoRoomLookAndFeel::drawToggleButton(juce::Graphics& g,
                                          juce::ToggleButton& button,
                                          bool shouldDrawButtonAsHighlighted,
                                          bool /*shouldDrawButtonAsDown*/)
{
    const auto bounds = button.getLocalBounds().toFloat().reduced(1.0f);
    const bool toggled = button.getToggleState();
    const bool isBypass = button.getButtonText().containsIgnoreCase("BYPASS");
    const bool isLink = button.getButtonText().containsIgnoreCase("LINK");
    const auto activeCol = isBypass ? kAccentCoral : (isLink ? kAccentCyan : kAccentMint);

    g.setColour(toggled ? activeCol.withAlpha(0.18f) : juce::Colour(0xff19212c));
    g.fillRoundedRectangle(bounds, 6.0f);

    g.setColour(toggled ? activeCol : (shouldDrawButtonAsHighlighted ? kTextMuted : kPanelBorder));
    g.drawRoundedRectangle(bounds, 6.0f, 1.2f);

    g.setColour(toggled ? activeCol : kTextMuted);
    g.setFont(juce::Font(juce::FontOptions(12.0f, juce::Font::bold)));
    g.drawFittedText(button.getButtonText(), button.getLocalBounds(), juce::Justification::centred, 1);
}

ContourGraphComponent::ContourGraphComponent(IsoRoomAudioProcessor& p)
    : processor_(p)
{
    refreshCurveCache();
    startTimerHz(30);
}

ContourGraphComponent::~ContourGraphComponent()
{
    stopTimer();
}

void ContourGraphComponent::refreshCurveCache()
{
    const auto params = processor_.getCurrentFilterParameters();
    const double sr = processor_.getSampleRateSafe();

    if (!hasCached_ || paramsDiffer(params, lastParams_) || std::abs(sr - lastSampleRate_) > 1.0)
    {
        previewBank_.prepare(sr, 2);
        previewBank_.setParameters(params);
        previewBank_.snapToTarget();
        lastParams_ = params;
        lastSampleRate_ = sr;
        hasCached_ = true;
    }
}

void ContourGraphComponent::timerCallback()
{
    refreshCurveCache();
    inMeterDb_ = processor_.getInputLevelDb();
    outMeterDb_ = processor_.getOutputLevelDb();
    repaint();
}

void ContourGraphComponent::paint(juce::Graphics& g)
{
    refreshCurveCache();

    const auto full = getLocalBounds().toFloat();
    g.setColour(kPanelBg);
    g.fillRoundedRectangle(full, 10.0f);
    g.setColour(kPanelBorder);
    g.drawRoundedRectangle(full, 10.0f, 1.0f);

    const auto meterArea = full.reduced(12.0f).removeFromRight(34.0f);
    auto plot = full.reduced(14.0f);
    plot.removeFromRight(46.0f);
    plot.removeFromTop(24.0f);
    plot.removeFromBottom(18.0f);
    plot.removeFromLeft(30.0f);

    constexpr float minDb = -15.0f;
    constexpr float maxDb = 25.0f;
    constexpr double minFreq = 20.0;
    constexpr double maxFreq = 20000.0;
    const double logMin = std::log10(minFreq);
    const double logMax = std::log10(maxFreq);

    auto freqToX = [&](double f) -> float {
        const double t = (std::log10(std::clamp(f, minFreq, maxFreq)) - logMin) / (logMax - logMin);
        return plot.getX() + static_cast<float>(t) * plot.getWidth();
    };

    auto dbToY = [&](double db) -> float {
        const double t = (std::clamp(db, static_cast<double>(minDb), static_cast<double>(maxDb)) - minDb) /
                         (maxDb - minDb);
        return plot.getBottom() - static_cast<float>(t) * plot.getHeight();
    };

    // Grid: frequencies
    constexpr std::array<double, 10> gridFreqs { 20, 50, 100, 200, 500, 1000, 2000, 5000, 10000, 20000 };
    constexpr std::array<const char*, 10> gridLabels { "20", "50", "100", "200", "500", "1k", "2k", "5k", "10k", "20k" };

    g.setFont(juce::Font(juce::FontOptions(10.5f)));
    for (std::size_t i = 0; i < gridFreqs.size(); ++i)
    {
        const float gx = freqToX(gridFreqs[i]);
        const bool is1k = std::abs(gridFreqs[i] - 1000.0) < 1.0;
        g.setColour(is1k ? kPanelBorder.brighter(0.35f) : kPanelBorder.withAlpha(0.55f));
        g.drawVerticalLine(juce::roundToInt(gx), plot.getY(), plot.getBottom());

        g.setColour(kTextMuted);
        g.drawText(gridLabels[i], juce::roundToInt(gx) - 16, juce::roundToInt(plot.getBottom()) + 3,
                   32, 14, juce::Justification::centred);
    }

    // Grid: dB lines
    for (int db = -12; db <= 24; db += 6)
    {
        const float gy = dbToY(static_cast<double>(db));
        g.setColour(db == 0 ? kTextMuted.withAlpha(0.45f) : kPanelBorder.withAlpha(0.55f));
        g.drawHorizontalLine(juce::roundToInt(gy), plot.getX(), plot.getRight());

        g.setColour(kTextMuted);
        g.drawText(juce::String(db > 0 ? "+" : "") + juce::String(db),
                   juce::roundToInt(plot.getX()) - 32, juce::roundToInt(gy) - 7,
                   28, 14, juce::Justification::right);
    }

    // Build target ISO 226:2003 curve & active filter response curve
    constexpr int numSteps = 160;
    juce::Path targetPath;
    juce::Path filterPath;
    juce::Path fillPath;

    const float zeroY = dbToY(0.0);

    const double effectiveMonPhon = previewBank_.getEffectiveMonitoringPhon();
    const bool eqInactive = lastParams_.bypassed || lastParams_.eqBypassed;

    for (int i = 0; i <= numSteps; ++i)
    {
        const double t = static_cast<double>(i) / static_cast<double>(numSteps);
        const double freq = std::pow(10.0, logMin + t * (logMax - logMin));
        const float px = plot.getX() + static_cast<float>(t) * plot.getWidth();

        const double targetDb = lastParams_.compensationAmount *
                                dsp::Iso226::differentialContourDb(freq,
                                                                   lastParams_.referencePhon,
                                                                   effectiveMonPhon);
        const double filterDb = eqInactive
                                    ? 0.0
                                    : previewBank_.evaluateTargetMagnitudeDb(freq, false);

        const float ty = dbToY(targetDb);
        const float fy = dbToY(filterDb);

        if (i == 0)
        {
            targetPath.startNewSubPath(px, ty);
            filterPath.startNewSubPath(px, fy);
            fillPath.startNewSubPath(px, zeroY);
            fillPath.lineTo(px, fy);
        }
        else
        {
            targetPath.lineTo(px, ty);
            filterPath.lineTo(px, fy);
            fillPath.lineTo(px, fy);
        }
    }
    fillPath.lineTo(plot.getRight(), zeroY);
    fillPath.closeSubPath();

    {
        juce::Graphics::ScopedSaveState state(g);
        g.reduceClipRegion(plot.toNearestInt());

        const auto activeCol = eqInactive ? kTextMuted : kAccentCyan;
        juce::ColourGradient fillGrad(activeCol.withAlpha(0.24f), 0.0f, plot.getY(),
                                      activeCol.withAlpha(0.02f), 0.0f, plot.getBottom(), false);
        g.setGradientFill(fillGrad);
        g.fillPath(fillPath);

        // Dashed theoretical ISO 226:2003 contour
        juce::Path dashedTarget;
        const std::array<float, 2> dashPattern { 5.0f, 4.0f };
        juce::PathStrokeType(1.5f).createDashedStroke(dashedTarget, targetPath, dashPattern.data(), 2);
        g.setColour(kAccentAmber.withAlpha(eqInactive ? 0.35f : 0.85f));
        g.fillPath(dashedTarget);

        // Active biquad response
        g.setColour(activeCol);
        g.strokePath(filterPath, juce::PathStrokeType(2.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    // Header badge inside graph
    const double delta50 = lastParams_.compensationAmount *
                           dsp::Iso226::differentialContourDb(50.0, lastParams_.referencePhon, effectiveMonPhon);
    const double delta10k = lastParams_.compensationAmount *
                            dsp::Iso226::differentialContourDb(10000.0, lastParams_.referencePhon, effectiveMonPhon);

    const auto headerRect = full.reduced(14.0f).removeFromTop(20.0f);
    g.setFont(juce::Font(juce::FontOptions(11.5f, juce::Font::bold)));
    g.setColour(kAccentAmber);
    g.drawText("--- ISO 226:2003 Target",
               juce::Rectangle<float>(headerRect.getX() + 30.0f, headerRect.getY(), 150.0f, 18.0f),
               juce::Justification::left);

    g.setColour(eqInactive ? kTextMuted : kAccentCyan);
    g.drawText(eqInactive ? "--- EQ Bypassed" : "--- Filter Response",
               juce::Rectangle<float>(headerRect.getX() + 185.0f, headerRect.getY(), 140.0f, 18.0f),
               juce::Justification::left);

    g.setColour(kTextMuted);
    g.setFont(juce::Font(juce::FontOptions(11.0f)));
    const juce::String summary = lastParams_.linkListenVolume
        ? juce::String::formatted("Out %+.1f dB (%.1f phon)  |  50Hz %+.1f dB  |  10kHz %+.1f dB",
                                  lastParams_.listenVolumeDb, effectiveMonPhon, delta50, delta10k)
        : juce::String::formatted("Manual %.1f phon  |  50Hz %+.1f dB  |  10kHz %+.1f dB",
                                  effectiveMonPhon, delta50, delta10k);
    g.drawText(summary,
               juce::Rectangle<float>(plot.getRight() - 350.0f, headerRect.getY(), 350.0f, 18.0f),
               juce::Justification::right);

    // Input / Output meters on right
    auto drawMeter = [&](juce::Rectangle<float> r, float db, const juce::String& label) {
        g.setColour(juce::Colour(0xff0c1017));
        g.fillRoundedRectangle(r, 3.0f);
        g.setColour(kPanelBorder);
        g.drawRoundedRectangle(r, 3.0f, 1.0f);

        const float norm = std::clamp((db + 60.0f) / 60.0f, 0.0f, 1.0f);
        auto inner = r.reduced(2.0f);
        const float fillH = inner.getHeight() * norm;
        auto bar = inner.removeFromBottom(fillH);
        const auto barCol = db > -0.5f ? kAccentCoral : (db > -6.0f ? kAccentAmber : kAccentMint);
        g.setColour(barCol);
        g.fillRoundedRectangle(bar, 2.0f);

        g.setColour(kTextMuted);
        g.setFont(juce::Font(juce::FontOptions(9.5f, juce::Font::bold)));
        g.drawText(label, juce::roundToInt(r.getX()) - 2, juce::roundToInt(r.getBottom()) + 2,
                   juce::roundToInt(r.getWidth()) + 4, 12, juce::Justification::centred);
    };

    auto mArea = meterArea;
    mArea.removeFromBottom(14.0f);
    mArea.removeFromTop(20.0f);
    const auto inBar = mArea.removeFromLeft(13.0f);
    mArea.removeFromLeft(6.0f);
    const auto outBar = mArea.removeFromLeft(13.0f);
    drawMeter(inBar, inMeterDb_, "IN");
    drawMeter(outBar, outMeterDb_, "OUT");
}

IsoRoomAudioProcessorEditor::IsoRoomAudioProcessorEditor(IsoRoomAudioProcessor& p)
    : AudioProcessorEditor(&p),
      processor_(p),
      graph_(p)
{
    setLookAndFeel(&lookAndFeel_);

    addAndMakeVisible(graph_);

    setupKnob(listenVolKnob_, "LISTEN VOL", IsoRoomAudioProcessor::ParamIDs::listenVolume, " dB", kAccentCyan);
    setupKnob(refKnob_, "REFERENCE", IsoRoomAudioProcessor::ParamIDs::refLevel, " phon", kAccentAmber);
    setupKnob(monKnob_, "MON LEVEL", IsoRoomAudioProcessor::ParamIDs::monLevel, " phon", kAccentCyan);
    setupKnob(amountKnob_, "COMPENSATION", IsoRoomAudioProcessor::ParamIDs::amount, " %", kAccentMint);
    setupKnob(subGuardFreqKnob_, "SUB GUARD HPF", IsoRoomAudioProcessor::ParamIDs::subGuardHz, " Hz", kAccentMint);
    setupKnob(trimKnob_, "CAL TRIM", IsoRoomAudioProcessor::ParamIDs::outputTrim, " dB", kTextPrimary);

    addAndMakeVisible(linkVolToggle_);
    addAndMakeVisible(subGuardToggle_);
    addAndMakeVisible(eqBypassToggle_);

    linkVolAttachment_ = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        processor_.getAPVTS(), IsoRoomAudioProcessor::ParamIDs::linkVolume, linkVolToggle_);
    subGuardAttachment_ = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        processor_.getAPVTS(), IsoRoomAudioProcessor::ParamIDs::subGuardOn, subGuardToggle_);
    eqBypassAttachment_ = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        processor_.getAPVTS(), IsoRoomAudioProcessor::ParamIDs::eqBypass, eqBypassToggle_);

    linkVolToggle_.onStateChange = [this] { refreshLinkedControlStates(); };
    subGuardToggle_.onStateChange = [this] { refreshLinkedControlStates(); };

    const auto prevListenChange = listenVolKnob_.slider.onValueChange;
    listenVolKnob_.slider.onValueChange = [this, prevListenChange] {
        if (prevListenChange)
            prevListenChange();
        refreshLinkedControlStates();
    };

    const auto prevRefChange = refKnob_.slider.onValueChange;
    refKnob_.slider.onValueChange = [this, prevRefChange] {
        if (prevRefChange)
            prevRefChange();
        refreshLinkedControlStates();
    };

    refreshLinkedControlStates();

    for (auto* btn : { &presetNight_, &presetDesk_, &presetLoud_, &presetFlat_ })
        addAndMakeVisible(btn);

    presetNight_.onClick = [this] { applyPreset(80.0f, -25.0f, 100.0f, true); };
    presetDesk_.onClick  = [this] { applyPreset(80.0f, -15.0f, 100.0f, false); };
    presetLoud_.onClick  = [this] { applyPreset(80.0f,   8.0f, 100.0f, false); };
    presetFlat_.onClick  = [this] { applyPreset(80.0f,   0.0f, 100.0f, false); };

    setResizable(true, true);
    setResizeLimits(720, 460, 1240, 780);
    setSize(860, 520);
}

IsoRoomAudioProcessorEditor::~IsoRoomAudioProcessorEditor()
{
    setLookAndFeel(nullptr);
}

void IsoRoomAudioProcessorEditor::refreshLinkedControlStates()
{
    const bool linked = linkVolToggle_.getToggleState();
    listenVolKnob_.slider.setEnabled(linked);
    monKnob_.slider.setEnabled(!linked);

    if (linked)
    {
        const double effectivePhon = dsp::Iso226::monitoringPhonFromListenVolume(
            refKnob_.slider.getValue(), listenVolKnob_.slider.getValue());
        monKnob_.titleLabel.setText("AUTO MON", juce::dontSendNotification);
        monKnob_.valueLabel.setText(juce::String(effectivePhon, 1) + " phon", juce::dontSendNotification);
        monKnob_.valueLabel.setColour(juce::Label::textColourId, kAccentCyan);
    }
    else
    {
        monKnob_.titleLabel.setText("MANUAL MON", juce::dontSendNotification);
        monKnob_.valueLabel.setText(juce::String(monKnob_.slider.getValue(), 1) + " phon", juce::dontSendNotification);
        monKnob_.valueLabel.setColour(juce::Label::textColourId, kTextPrimary);
    }

    subGuardFreqKnob_.slider.setEnabled(subGuardToggle_.getToggleState());
}

void IsoRoomAudioProcessorEditor::setupKnob(KnobControl& knob,
                                            const juce::String& title,
                                            const juce::String& paramId,
                                            const juce::String& suffix,
                                            juce::Colour accentColour)
{
    knob.slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    knob.slider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    knob.slider.setColour(juce::Slider::rotarySliderFillColourId, accentColour);
    addAndMakeVisible(knob.slider);

    knob.titleLabel.setText(title, juce::dontSendNotification);
    knob.titleLabel.setJustificationType(juce::Justification::centred);
    knob.titleLabel.setColour(juce::Label::textColourId, kTextMuted);
    knob.titleLabel.setFont(juce::Font(juce::FontOptions(11.0f, juce::Font::bold)));
    addAndMakeVisible(knob.titleLabel);

    knob.valueLabel.setJustificationType(juce::Justification::centred);
    knob.valueLabel.setColour(juce::Label::textColourId, kTextPrimary);
    knob.valueLabel.setFont(juce::Font(juce::FontOptions(13.0f, juce::Font::bold)));
    addAndMakeVisible(knob.valueLabel);

    knob.attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        processor_.getAPVTS(), paramId, knob.slider);

    auto updateLabel = [&knob, suffix]() {
        const double v = knob.slider.getValue();
        const int decimals = suffix == " %" ? 0 : 1;
        juce::String text = juce::String(v, decimals) + suffix;
        if (suffix == " dB" && v > 0.05)
            text = "+" + text;
        knob.valueLabel.setText(text, juce::dontSendNotification);
    };
    knob.slider.onValueChange = updateLabel;
    updateLabel();
}

void IsoRoomAudioProcessorEditor::applyPreset(float refPhon, float listenVolDb, float amountPct, bool subGuard)
{
    auto setParam = [this](const char* id, float plainValue) {
        if (auto* param = processor_.getAPVTS().getParameter(id))
            param->setValueNotifyingHost(param->convertTo0to1(plainValue));
    };

    const float targetMon = static_cast<float>(
        dsp::Iso226::monitoringPhonFromListenVolume(static_cast<double>(refPhon),
                                                    static_cast<double>(listenVolDb)));

    setParam(IsoRoomAudioProcessor::ParamIDs::refLevel, refPhon);
    setParam(IsoRoomAudioProcessor::ParamIDs::listenVolume, listenVolDb);
    setParam(IsoRoomAudioProcessor::ParamIDs::monLevel, targetMon);
    setParam(IsoRoomAudioProcessor::ParamIDs::linkVolume, 1.0f);
    setParam(IsoRoomAudioProcessor::ParamIDs::amount, amountPct);
    setParam(IsoRoomAudioProcessor::ParamIDs::subGuardOn, subGuard ? 1.0f : 0.0f);
    setParam(IsoRoomAudioProcessor::ParamIDs::eqBypass, 0.0f);
    setParam(IsoRoomAudioProcessor::ParamIDs::bypass, 0.0f);
}

void IsoRoomAudioProcessorEditor::paint(juce::Graphics& g)
{
    juce::ColourGradient bgGrad(kBgTop, 0.0f, 0.0f, kBgBottom, 0.0f, static_cast<float>(getHeight()), false);
    g.setGradientFill(bgGrad);
    g.fillAll();

    // Header brand title
    g.setColour(kTextPrimary);
    g.setFont(juce::Font(juce::FontOptions(20.0f, juce::Font::bold)));
    g.drawText("IsoRoom", 20, 12, 110, 26, juce::Justification::left);

    g.setColour(kTextMuted);
    g.setFont(juce::Font(juce::FontOptions(11.5f)));
    g.drawText("ISO 226:2003 Control Room Monitor", 112, 17, 230, 20, juce::Justification::left);
}

void IsoRoomAudioProcessorEditor::resized()
{
    auto area = getLocalBounds().reduced(16);

    // Header row
    auto header = area.removeFromTop(34);
    auto rightHeader = header.removeFromRight(520);
    eqBypassToggle_.setBounds(rightHeader.removeFromRight(88).reduced(2));
    rightHeader.removeFromRight(5);
    subGuardToggle_.setBounds(rightHeader.removeFromRight(92).reduced(2));
    rightHeader.removeFromRight(5);
    linkVolToggle_.setBounds(rightHeader.removeFromRight(82).reduced(2));
    rightHeader.removeFromRight(8);

    const int presetWidth = rightHeader.getWidth() / 4;
    presetNight_.setBounds(rightHeader.removeFromLeft(presetWidth).reduced(2));
    presetDesk_.setBounds(rightHeader.removeFromLeft(presetWidth).reduced(2));
    presetLoud_.setBounds(rightHeader.removeFromLeft(presetWidth).reduced(2));
    presetFlat_.setBounds(rightHeader.reduced(2));

    area.removeFromTop(10);

    // Bottom knob strip
    auto controls = area.removeFromBottom(145);
    area.removeFromBottom(12);

    // Graph fills middle
    graph_.setBounds(area);

    const std::array<KnobControl*, 6> knobs {
        &listenVolKnob_, &refKnob_, &monKnob_, &amountKnob_, &subGuardFreqKnob_, &trimKnob_
    };

    const int slotW = controls.getWidth() / static_cast<int>(knobs.size());
    for (auto* k : knobs)
    {
        auto cell = controls.removeFromLeft(slotW).reduced(5, 2);
        k->titleLabel.setBounds(cell.removeFromTop(18));
        k->valueLabel.setBounds(cell.removeFromBottom(20));
        k->slider.setBounds(cell);
    }
}

} // namespace isoroom

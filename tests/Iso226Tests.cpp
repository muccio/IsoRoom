#include "dsp/ContourFilterBank.h"
#include "dsp/Iso226.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <concepts>
#include <iostream>
#include <numbers>
#include <span>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace
{

template <std::floating_point T>
void expectNear(T actual, T expected, T tolerance, const std::string& label)
{
    if (!std::isfinite(actual) || std::abs(actual - expected) > tolerance)
    {
        std::ostringstream oss;
        oss << label << ": expected " << expected << " (+/- " << tolerance << "), got " << actual;
        throw std::runtime_error(oss.str());
    }
}

void expectTrue(bool condition, const std::string& label)
{
    if (!condition)
        throw std::runtime_error("Assertion failed: " + label);
}

double measureSteadyStateGainDb(isoroom::dsp::ContourFilterBank& bank,
                                double sampleRate,
                                double freqHz)
{
    bank.reset();
    bank.snapToTarget();

    const std::size_t totalSamples = static_cast<std::size_t>(sampleRate * 0.5);
    const std::size_t settleSamples = totalSamples / 2;
    const double omega = 2.0 * std::numbers::pi * freqHz / sampleRate;

    double sumSqIn = 0.0;
    double sumSqOut = 0.0;

    for (std::size_t n = 0; n < totalSamples; ++n)
    {
        const double x = 0.25 * std::sin(omega * static_cast<double>(n));
        double l = x;
        double r = x;
        bank.processStereoSample(l, r);

        if (!std::isfinite(l) || !std::isfinite(r))
            throw std::runtime_error("Non-finite output encountered during DSP processing");

        if (n >= settleSamples)
        {
            sumSqIn += x * x;
            sumSqOut += l * l;
        }
    }

    return 10.0 * std::log10(std::max(sumSqOut, 1e-24) / std::max(sumSqIn, 1e-24));
}

void testTableConstantsAndExactNodes()
{
    using isoroom::dsp::Iso226;

    expectTrue(Iso226::kFrequenciesHz.size() == 29, "Table has 29 bands");
    expectNear(Iso226::kFrequenciesHz.front(), 20.0, 1e-9, "First band is 20 Hz");
    expectNear(Iso226::kFrequenciesHz[17], 1000.0, 1e-9, "Band 17 is 1000 Hz");
    expectNear(Iso226::kFrequenciesHz.back(), 12500.0, 1e-9, "Last band is 12.5 kHz");

    for (std::size_t i = 0; i < Iso226::kNumBands; ++i)
    {
        const auto p = Iso226::interpolateParameters(Iso226::kFrequenciesHz[i]);
        expectNear(p.alphaF, Iso226::kAlphaF[i], 1e-12, "Exact alpha_f at node");
        expectNear(p.lU, Iso226::kLU[i], 1e-12, "Exact L_U at node");
        expectNear(p.tF, Iso226::kTF[i], 1e-12, "Exact T_f at node");
    }
}

void testIso226StandardReferenceValues()
{
    using isoroom::dsp::Iso226;

    // By definition, every contour passes through its phon value at 1 kHz.
    for (double phon : { 20.0, 40.0, 60.0, 80.0, 90.0 })
    {
        const double spl1k = Iso226::contourSplDb(1000.0, phon);
        expectNear(spl1k, phon, 0.05, "1 kHz contour matches phon");
    }

    // Published ISO 226:2003 40-phon reference points (dB SPL)
    struct RefPoint { double freq; double spl; };
    const std::array<RefPoint, 9> ref40Phon { {
        {   31.5, 88.2 },
        {   63.0, 73.1 },
        {  125.0, 60.6 },
        {  250.0, 50.4 },
        {  500.0, 43.1 },
        { 1000.0, 40.0 },
        { 2000.0, 39.2 },
        { 4000.0, 36.6 },
        { 8000.0, 51.8 }
    } };

    for (const auto& pt : ref40Phon)
    {
        const double actual = Iso226::contourSplDb(pt.freq, 40.0);
        expectNear(actual, pt.spl, 0.15, "ISO 226:2003 40 phon @ " + std::to_string(pt.freq) + " Hz");
    }

    // Monotonicity with loudness level across representative frequencies
    for (double f : { 25.0, 63.0, 250.0, 1000.0, 4000.0, 10000.0 })
    {
        double prev = Iso226::contourSplDb(f, 20.0);
        for (double phon : { 40.0, 60.0, 80.0 })
        {
            const double cur = Iso226::contourSplDb(f, phon);
            expectTrue(cur > prev, "SPL strictly increases with phon");
            prev = cur;
        }
    }
}

void testInterpolationContinuityAndBounds()
{
    using isoroom::dsp::Iso226;

    // Clamping outside [20, 12500] Hz
    expectNear(Iso226::contourSplDb(10.0, 60.0), Iso226::contourSplDb(20.0, 60.0), 1e-12, "Sub-20Hz clamp");
    expectNear(Iso226::contourSplDb(18000.0, 60.0), Iso226::contourSplDb(12500.0, 60.0), 1e-12, "Above-12.5kHz clamp");

    // Smoothness check between 40 Hz and 100 Hz
    double prevSpl = Iso226::contourSplDb(40.0, 50.0);
    for (int f = 42; f <= 100; f += 2)
    {
        const double spl = Iso226::contourSplDb(static_cast<double>(f), 50.0);
        expectTrue(spl < prevSpl, "Contour decreases monotonically from 40 to 100 Hz");
        prevSpl = spl;
    }
}

void testDifferentialContourSymmetry()
{
    using isoroom::dsp::Iso226;

    const std::array<double, 7> freqs { 25.0, 50.0, 125.0, 500.0, 1000.0, 4000.0, 10000.0 };
    for (double f : freqs)
    {
        expectNear(Iso226::differentialContourDb(f, 80.0, 80.0), 0.0, 1e-12, "Zero delta when ref == mon");

        const double forward = Iso226::differentialContourDb(f, 80.0, 55.0);
        const double reverse = Iso226::differentialContourDb(f, 55.0, 80.0);
        expectNear(forward, -reverse, 1e-12, "Antisymmetry of differential contour");
    }

    expectNear(Iso226::differentialContourDb(1000.0, 80.0, 45.0), 0.0, 1e-12, "1 kHz anchor is 0 dB");
    expectTrue(Iso226::differentialContourDb(50.0, 80.0, 50.0) > 8.0, "Bass boost > 8 dB at 50 Hz for 80->50 phon");
    expectTrue(Iso226::differentialContourDb(50.0, 75.0, 88.0) < -1.0, "Bass cut when monitoring louder than ref");
}

void testFilterBankFittingPrecision()
{
    using isoroom::dsp::ContourFilterBank;
    using isoroom::dsp::Iso226;

    struct Scenario { double refPhon; double monPhon; double maxRmsErrDb; double maxAbsErrDb; };
    const std::array<Scenario, 3> scenarios { {
        { 80.0, 65.0, 0.25, 0.60 },
        { 80.0, 50.0, 0.45, 1.10 },
        { 75.0, 88.0, 0.25, 0.60 }
    } };

    for (double sr : { 44100.0, 48000.0, 96000.0, 192000.0 })
    {
        ContourFilterBank bank;
        bank.prepare(sr, 2);

        for (const auto& sc : scenarios)
        {
            ContourFilterBank::Parameters p {};
            p.referencePhon = sc.refPhon;
            p.monitoringPhon = sc.monPhon;
            p.linkListenVolume = false;
            p.compensationAmount = 1.0;
            bank.setParameters(p);
            bank.snapToTarget();

            double sumSqErr = 0.0;
            double maxErr = 0.0;
            constexpr int kNumCheckPts = 40;
            const double logMin = std::log10(25.0);
            const double logMax = std::log10(12500.0);

            for (int i = 0; i < kNumCheckPts; ++i)
            {
                const double t = static_cast<double>(i) / static_cast<double>(kNumCheckPts - 1);
                const double f = std::pow(10.0, logMin + t * (logMax - logMin));
                const double target = Iso226::differentialContourDb(f, sc.refPhon, sc.monPhon);
                const double actual = bank.evaluateTargetMagnitudeDb(f, false);
                const double err = std::abs(actual - target);
                sumSqErr += err * err;
                maxErr = std::max(maxErr, err);
            }

            const double rmsErr = std::sqrt(sumSqErr / static_cast<double>(kNumCheckPts));
            expectTrue(rmsErr <= sc.maxRmsErrDb,
                       "RMS fit error <= limit at SR=" + std::to_string(sr) + " (" + std::to_string(rmsErr) + " dB)");
            expectTrue(maxErr <= sc.maxAbsErrDb,
                       "Max fit error <= limit at SR=" + std::to_string(sr) + " (" + std::to_string(maxErr) + " dB)");
        }
    }
}

void testFilterBankAudioProcessingAndSubGuard()
{
    using isoroom::dsp::ContourFilterBank;

    ContourFilterBank bank;
    bank.prepare(48000.0, 2);

    // 1. Flat unity response when ref == mon (manual mode)
    {
        ContourFilterBank::Parameters p {};
        p.referencePhon = 80.0;
        p.monitoringPhon = 80.0;
        p.linkListenVolume = false;
        bank.setParameters(p);
        bank.snapToTarget();

        const double g63 = measureSteadyStateGainDb(bank, 48000.0, 63.0);
        const double g1k = measureSteadyStateGainDb(bank, 48000.0, 1000.0);
        expectNear(g63, 0.0, 1e-4, "Flat 63 Hz gain");
        expectNear(g1k, 0.0, 1e-4, "Flat 1 kHz gain");
    }

    // 2. Active contour boost measured through actual processBlock / processStereoSample
    {
        ContourFilterBank::Parameters p {};
        p.referencePhon = 80.0;
        p.monitoringPhon = 55.0;
        p.linkListenVolume = false;
        p.compensationAmount = 1.0;
        bank.setParameters(p);
        bank.snapToTarget();

        const double measured63 = measureSteadyStateGainDb(bank, 48000.0, 63.0);
        const double expected63 = bank.evaluateTargetMagnitudeDb(63.0, false);
        expectNear(measured63, expected63, 0.15, "Measured audio gain @ 63 Hz matches transfer function");

        const double measured1k = measureSteadyStateGainDb(bank, 48000.0, 1000.0);
        expectNear(measured1k, 0.0, 0.35, "Measured audio gain @ 1 kHz stays anchored near 0 dB");
    }

    // 3. Sub Guard HPF attenuates subsonic 15 Hz energy relative to Sub Guard OFF
    {
        ContourFilterBank::Parameters p {};
        p.referencePhon = 80.0;
        p.monitoringPhon = 55.0;
        p.linkListenVolume = false;
        p.subGuardEnabled = false;
        p.subGuardHz = 40.0;
        bank.setParameters(p);
        bank.snapToTarget();
        const double gain15HzNoGuard = measureSteadyStateGainDb(bank, 48000.0, 15.0);

        p.subGuardEnabled = true;
        bank.setParameters(p);
        bank.snapToTarget();
        const double gain15HzWithGuard = measureSteadyStateGainDb(bank, 48000.0, 15.0);

        expectTrue(gain15HzWithGuard < gain15HzNoGuard - 14.0,
                   "Sub Guard 40 Hz HPF strongly attenuates 15 Hz (" +
                   std::to_string(gain15HzNoGuard - gain15HzWithGuard) + " dB reduction)");
    }

    // 4. processBlock multi-sample smoothness & bypass test
    {
        ContourFilterBank::Parameters p {};
        p.referencePhon = 80.0;
        p.monitoringPhon = 55.0;
        p.linkListenVolume = false;
        p.bypassed = true;
        bank.setParameters(p);
        bank.snapToTarget();

        std::vector<float> left(2048, 0.0f);
        std::vector<float> right(2048, 0.0f);
        for (std::size_t i = 0; i < left.size(); ++i)
        {
            const float s = 0.3f * std::sin(2.0f * std::numbers::pi_v<float> * 80.0f * static_cast<float>(i) / 48000.0f);
            left[i] = s;
            right[i] = s;
        }
        const std::vector<float> orig = left;
        std::array<float*, 2> ptrs { left.data(), right.data() };
        bank.processBlock(ptrs.data(), ptrs.size(), left.size());

        for (std::size_t i = 0; i < left.size(); ++i)
        {
            expectNear(static_cast<double>(left[i]), static_cast<double>(orig[i]), 1e-5, "Bypassed block matches input");
            expectNear(static_cast<double>(right[i]), static_cast<double>(orig[i]), 1e-5, "Bypassed R channel matches input");
        }
    }
}

void testControlRoomListenVolumeCoupling()
{
    using isoroom::dsp::ContourFilterBank;
    using isoroom::dsp::Iso226;

    // 1. Direct phon conversion helper clamps properly to ISO 226 bounds
    expectNear(Iso226::monitoringPhonFromListenVolume(80.0, 0.0), 80.0, 1e-12, "0 dB keeps reference phon");
    expectNear(Iso226::monitoringPhonFromListenVolume(80.0, -25.0), 55.0, 1e-12, "-25 dB maps 80 -> 55 phon");
    expectNear(Iso226::monitoringPhonFromListenVolume(80.0, 10.0), 90.0, 1e-12, "+10 dB maps 80 -> 90 phon");
    expectNear(Iso226::monitoringPhonFromListenVolume(40.0, -30.0), 20.0, 1e-12, "Clamps lower bound to 20 phon");
    expectNear(Iso226::monitoringPhonFromListenVolume(85.0, 10.0), 90.0, 1e-12, "Clamps upper bound to 90 phon");

    // 2. Calling setListenVolumeDb(-20 dB) attenuates output by -20 dB AND applies 80->60 phon ISO 226 EQ
    ContourFilterBank bank;
    bank.prepare(48000.0, 2);

    ContourFilterBank::Parameters p {};
    p.referencePhon = 80.0;
    p.linkListenVolume = true;
    p.compensationAmount = 1.0;
    bank.setParameters(p);
    bank.setListenVolumeDb(-20.0);
    bank.snapToTarget();

    expectNear(bank.getEffectiveMonitoringPhon(), 60.0, 1e-9, "Effective monitoring phon updates to 60 phon");
    expectNear(bank.getEffectiveOutputGainDb(), -20.0, 1e-9, "Effective output gain updates to -20 dB");

    const double gain1k = measureSteadyStateGainDb(bank, 48000.0, 1000.0);
    expectNear(gain1k, -20.0, 0.35, "1 kHz output tracks -20 dB listen volume");

    const double gain63 = measureSteadyStateGainDb(bank, 48000.0, 63.0);
    const double expectedEqBoost63 = Iso226::differentialContourDb(63.0, 80.0, 60.0);
    expectTrue(expectedEqBoost63 > 5.0, "63 Hz boost > 5 dB for 80->60 phon");
    expectNear(gain63 - gain1k, expectedEqBoost63, 0.50,
               "63 Hz relative to 1 kHz applies exact ISO 226:2003 boost when turning down listen volume");

    // 3. EQ Bypass keeps -20 dB listening attenuation intact (safe A/B without volume jump)
    ContourFilterBank::Parameters eqBypassParams = bank.getParameters();
    eqBypassParams.eqBypassed = true;
    bank.setParameters(eqBypassParams);
    bank.snapToTarget();

    const double bypassed1k = measureSteadyStateGainDb(bank, 48000.0, 1000.0);
    const double bypassed63 = measureSteadyStateGainDb(bank, 48000.0, 63.0);
    expectNear(bypassed1k, -20.0, 1e-4, "EQ Bypass preserves -20 dB output attenuation at 1 kHz");
    expectNear(bypassed63, -20.0, 1e-4, "EQ Bypass flattens 63 Hz while preserving -20 dB attenuation");
}

} // namespace

int main()
{
    struct TestCase
    {
        const char* name;
        void (*fn)();
    };

    const std::array<TestCase, 7> tests { {
        { "TableConstantsAndExactNodes", testTableConstantsAndExactNodes },
        { "Iso226StandardReferenceValues", testIso226StandardReferenceValues },
        { "InterpolationContinuityAndBounds", testInterpolationContinuityAndBounds },
        { "DifferentialContourSymmetry", testDifferentialContourSymmetry },
        { "FilterBankFittingPrecision", testFilterBankFittingPrecision },
        { "FilterBankAudioProcessingAndSubGuard", testFilterBankAudioProcessingAndSubGuard },
        { "ControlRoomListenVolumeCoupling", testControlRoomListenVolumeCoupling }
    } };

    int passed = 0;
    for (const auto& t : tests)
    {
        try
        {
            t.fn();
            ++passed;
            std::cout << "[PASS] " << t.name << '\n';
        }
        catch (const std::exception& ex)
        {
            std::cerr << "[FAIL] " << t.name << ": " << ex.what() << '\n';
            return 1;
        }
    }

    std::cout << "All " << passed << " C++20 IsoRoom tests passed.\n";
    return 0;
}

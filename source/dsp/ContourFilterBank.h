#pragma once

#include <array>
#include <cstddef>

namespace isoroom::dsp
{

/**
 * Minimum-phase 8-band double-precision IIR biquad cascade fitted to the
 * ISO 226:2003 differential equal-loudness contour, plus an optional 2nd-order
 * Butterworth sub-bass room protection high-pass filter and output trim.
 *
 * Designed for real-time stereo (or multi-channel up to kMaxChannels) audio
 * with zero dynamic allocations in process().
 */
class ContourFilterBank
{
public:
    static constexpr std::size_t kNumContourBands = 8;
    static constexpr std::size_t kMaxChannels = 8;
    static constexpr double kMinBandGainDb = -24.0;
    static constexpr double kMaxBandGainDb = 24.0;

    enum class FilterType
    {
        LowShelf,
        Peaking,
        HighShelf,
        HighPass
    };

    struct BandSpec
    {
        FilterType type;
        double freqHz;
        double q;
    };

    struct Parameters
    {
        double referencePhon { 80.0 };
        double monitoringPhon { 65.0 };
        double listenVolumeDb { 0.0 };      // -45.0 .. +10.0 dB relative to calibrated reference
        bool linkListenVolume { true };     // Couples listenVolumeDb to output gain + ISO 226 phon
        double compensationAmount { 1.0 };  // 0.0 .. 1.5
        bool subGuardEnabled { false };
        double subGuardHz { 30.0 };
        double outputTrimDb { 0.0 };
        bool eqBypassed { false };          // Bypasses EQ/SubGuard while keeping listen volume gain
        bool bypassed { false };            // Full plugin bypass (unity passthrough)
    };

    static constexpr std::array<BandSpec, kNumContourBands> kBandSpecs { {
        { FilterType::LowShelf,   28.0,   0.65 },
        { FilterType::Peaking,    55.0,   0.85 },
        { FilterType::Peaking,   110.0,   0.85 },
        { FilterType::Peaking,   230.0,   0.80 },
        { FilterType::Peaking,   480.0,   0.80 },
        { FilterType::Peaking,  1600.0,   0.85 },
        { FilterType::Peaking,  4200.0,   0.85 },
        { FilterType::HighShelf, 9500.0,  0.65 }
    } };

    ContourFilterBank() noexcept;

    void prepare(double sampleRate, std::size_t numChannels = 2) noexcept;
    void reset() noexcept;

    /// Updates target parameters and refits the 8-band ISO 226:2003 filter gains if needed.
    void setParameters(const Parameters& params) noexcept;
    const Parameters& getParameters() const noexcept { return params_; }

    /**
     * Directly sets the Control Room / Master output listening volume (dB),
     * enabling volume-linked ISO 226:2003 compensation so output level and
     * equal-loudness EQ curve update simultaneously.
     */
    void setListenVolumeDb(double listenVolumeDb) noexcept;

    /// Returns the effective monitoring loudness (phon) used for the ISO 226:2003 curve.
    double getEffectiveMonitoringPhon() const noexcept;

    /// Returns the total output gain in dB (outputTrimDb + linked listenVolumeDb).
    double getEffectiveOutputGainDb() const noexcept;

    /// Forces immediate jump to target filter gains & trim (useful in tests or after reset).
    void snapToTarget() noexcept;

    /// Processes an in-place block of audio buffers (`channels[ch][sample]`).
    void processBlock(float* const* channels, std::size_t numChannels, std::size_t numSamples) noexcept;

    /// Processes a single stereo sample pair in-place.
    void processStereoSample(double& left, double& right) noexcept;

    /// Returns fitted band gains (in dB) for the 8 contour bands.
    const std::array<double, kNumContourBands>& getTargetBandGainsDb() const noexcept
    {
        return targetGainsDb_;
    }

    /// Evaluates the target discrete-time magnitude response (in dB) at `freqHz`.
    double evaluateTargetMagnitudeDb(double freqHz, bool includeOutputTrim = false) const noexcept;

    double getSampleRate() const noexcept { return sampleRate_; }

private:
    struct BiquadCoeffs
    {
        double b0 { 1.0 };
        double b1 { 0.0 };
        double b2 { 0.0 };
        double a1 { 0.0 };
        double a2 { 0.0 };
    };

    struct BiquadState
    {
        double z1 { 0.0 };
        double z2 { 0.0 };
    };

    static BiquadCoeffs makeCoeffs(FilterType type,
                                   double freqHz,
                                   double q,
                                   double gainDb,
                                   double sampleRate) noexcept;

    static double evalCoeffsMagnitudeSquared(const BiquadCoeffs& c,
                                             double freqHz,
                                             double sampleRate) noexcept;

    void fitContourGains() noexcept;
    void updateActiveCoeffs(bool forceAll) noexcept;

    double sampleRate_ { 48000.0 };
    std::size_t numChannels_ { 2 };
    Parameters params_ {};

    std::array<double, kNumContourBands> targetGainsDb_ {};
    std::array<double, kNumContourBands> currentGainsDb_ {};
    std::array<double, kNumContourBands> lastAppliedGainsDb_ {};
    std::array<BiquadCoeffs, kNumContourBands> bandCoeffs_ {};

    BiquadCoeffs subGuardCoeffs_ {};
    double currentSubGuardHz_ { 30.0 };
    bool currentSubGuardActive_ { false };

    double targetTrimGain_ { 1.0 };
    double currentTrimGain_ { 1.0 };
    double targetEqWetMix_ { 1.0 };
    double currentEqWetMix_ { 1.0 };
    double targetWetMix_ { 1.0 };
    double currentWetMix_ { 1.0 };

    double blockSmoothCoeff_ { 0.1 };
    double sampleSmoothCoeff_ { 0.002 };
    std::size_t controlCountdown_ { 0 };

    std::array<std::array<BiquadState, kMaxChannels>, kNumContourBands> bandStates_ {};
    std::array<BiquadState, kMaxChannels> subGuardStates_ {};
};

} // namespace isoroom::dsp

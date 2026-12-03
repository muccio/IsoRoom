#pragma once

#include <array>
#include <cstddef>

namespace isoroom::dsp
{

/**
 * Implements ISO 226:2003 ("Acoustics — Normal equal-loudness-level contours")
 * Table 1 and Equations (1) / (2), with smooth monotone cubic Hermite (PCHIP)
 * interpolation in log10(frequency) space across the 29 one-third-octave bands
 * from 20 Hz to 12.5 kHz.
 */
class Iso226
{
public:
    static constexpr std::size_t kNumBands = 29;
    static constexpr double kMinFreqHz = 20.0;
    static constexpr double kMaxFreqHz = 12500.0;
    static constexpr double kMinPhon = 0.0;
    static constexpr double kMaxPhon = 90.0;

    struct BandParameters
    {
        double freqHz {};
        double alphaF {};
        double lU {};
        double tF {};
    };

    /// ISO 226:2003 Table 1 (29 one-third-octave center frequencies, 20 Hz .. 12.5 kHz).
    static constexpr std::array<double, kNumBands> kFrequenciesHz {
        20.0, 25.0, 31.5, 40.0, 50.0, 63.0, 80.0, 100.0, 125.0, 160.0,
        200.0, 250.0, 315.0, 400.0, 500.0, 630.0, 800.0, 1000.0, 1250.0, 1600.0,
        2000.0, 2500.0, 3150.0, 4000.0, 5000.0, 6300.0, 8000.0, 10000.0, 12500.0
    };

    static constexpr std::array<double, kNumBands> kAlphaF {
        0.532, 0.506, 0.480, 0.455, 0.432, 0.409, 0.387, 0.367, 0.349, 0.330,
        0.315, 0.301, 0.288, 0.276, 0.267, 0.259, 0.253, 0.250, 0.246, 0.244,
        0.243, 0.243, 0.243, 0.242, 0.242, 0.245, 0.254, 0.271, 0.301
    };

    static constexpr std::array<double, kNumBands> kLU {
        -31.6, -27.2, -23.0, -19.1, -15.9, -13.0, -10.3, -8.1, -6.2, -4.5,
        -3.1, -2.0, -1.1, -0.4, 0.0, 0.3, 0.5, 0.0, -2.7, -4.1,
        -1.0, 1.7, 2.5, 1.2, -2.1, -7.1, -11.2, -10.7, -3.1
    };

    static constexpr std::array<double, kNumBands> kTF {
        78.5, 68.7, 59.5, 51.1, 44.0, 37.5, 31.5, 26.5, 22.1, 17.9,
        14.4, 11.4, 8.6, 6.2, 4.4, 3.0, 2.2, 2.4, 3.5, 1.7,
        -1.3, -4.2, -6.0, -5.4, -1.5, 6.0, 12.6, 13.9, 12.3
    };

    /// Evaluates ISO 226:2003 parameters at an arbitrary frequency using PCHIP in log10(f).
    static BandParameters interpolateParameters(double freqHz) noexcept;

    /// Computes sound pressure level L_p (dB SPL) from frequency (Hz) and loudness level (phon).
    static double contourSplDb(double freqHz, double loudnessPhon) noexcept;

    /// Computes exact ISO 226:2003 SPL for a tabulated band index [0, kNumBands - 1].
    static double contourSplDbForBand(std::size_t bandIndex, double loudnessPhon) noexcept;

    /**
     * Computes the differential equal-loudness compensation curve (in dB), anchored at 0 dB @ 1 kHz,
     * needed when monitoring at `monitoringPhon` relative to a calibrated `referencePhon`.
     *
     * Positive values indicate frequencies where the ear loses sensitivity at quieter monitoring
     * levels and therefore require boost to preserve perceived tonal balance.
     */
    static double differentialContourDb(double freqHz,
                                        double referencePhon,
                                        double monitoringPhon) noexcept;

    /**
     * Converts a Control Room / Master output listen volume offset (in dB relative to the
     * calibrated 0 dB reference) into the effective ISO 226:2003 monitoring loudness level (phon),
     * clamped to the standard valid contour bounds [20.0, 90.0] phon.
     */
    static double monitoringPhonFromListenVolume(double referencePhon,
                                                 double listenVolumeDb) noexcept;
};

} // namespace isoroom::dsp

#include "Iso226.h"

#include <algorithm>
#include <cmath>

namespace isoroom::dsp
{
namespace
{

constexpr double kReferenceFreqHz = 1000.0;

struct PchipTable
{
    std::array<double, Iso226::kNumBands> x {};
    std::array<double, Iso226::kNumBands> alphaSlopes {};
    std::array<double, Iso226::kNumBands> lUSlopes {};
    std::array<double, Iso226::kNumBands> tFSlopes {};
};

double computeEndpointSlope(double h0, double h1, double d0, double d1) noexcept
{
    double m = ((2.0 * h0 + h1) * d0 - h0 * d1) / (h0 + h1);
    if ((m > 0.0 && d0 <= 0.0) || (m < 0.0 && d0 >= 0.0))
        return 0.0;
    if ((d0 > 0.0 && d1 < 0.0) || (d0 < 0.0 && d1 > 0.0))
    {
        const double maxSlope = 3.0 * std::abs(d0);
        if (std::abs(m) > maxSlope)
            m = (d0 >= 0.0 ? maxSlope : -maxSlope);
    }
    return m;
}

std::array<double, Iso226::kNumBands> computePchipSlopes(
    const std::array<double, Iso226::kNumBands>& x,
    const std::array<double, Iso226::kNumBands>& y) noexcept
{
    constexpr std::size_t n = Iso226::kNumBands;
    std::array<double, n> h {};
    std::array<double, n> d {};
    std::array<double, n> m {};

    for (std::size_t i = 0; i < n - 1; ++i)
    {
        h[i] = x[i + 1] - x[i];
        d[i] = (y[i + 1] - y[i]) / h[i];
    }

    for (std::size_t i = 1; i < n - 1; ++i)
    {
        if ((d[i - 1] > 0.0 && d[i] > 0.0) || (d[i - 1] < 0.0 && d[i] < 0.0))
        {
            const double w1 = 2.0 * h[i] + h[i - 1];
            const double w2 = h[i] + 2.0 * h[i - 1];
            m[i] = (w1 + w2) / (w1 / d[i - 1] + w2 / d[i]);
        }
        else
        {
            m[i] = 0.0;
        }
    }

    m[0] = computeEndpointSlope(h[0], h[1], d[0], d[1]);
    m[n - 1] = computeEndpointSlope(h[n - 2], h[n - 3], d[n - 2], d[n - 3]);
    return m;
}

const PchipTable& getPchipTable() noexcept
{
    static const PchipTable table = [] {
        PchipTable t {};
        for (std::size_t i = 0; i < Iso226::kNumBands; ++i)
            t.x[i] = std::log10(Iso226::kFrequenciesHz[i]);

        t.alphaSlopes = computePchipSlopes(t.x, Iso226::kAlphaF);
        t.lUSlopes = computePchipSlopes(t.x, Iso226::kLU);
        t.tFSlopes = computePchipSlopes(t.x, Iso226::kTF);
        return t;
    }();
    return table;
}

double evalHermite(double xQuery,
                   std::size_t seg,
                   const std::array<double, Iso226::kNumBands>& x,
                   const std::array<double, Iso226::kNumBands>& y,
                   const std::array<double, Iso226::kNumBands>& m) noexcept
{
    const double h = x[seg + 1] - x[seg];
    const double t = (xQuery - x[seg]) / h;
    const double t2 = t * t;
    const double t3 = t2 * t;

    const double h00 = 2.0 * t3 - 3.0 * t2 + 1.0;
    const double h10 = t3 - 2.0 * t2 + t;
    const double h01 = -2.0 * t3 + 3.0 * t2;
    const double h11 = t3 - t2;

    return h00 * y[seg] + h10 * h * m[seg] + h01 * y[seg + 1] + h11 * h * m[seg + 1];
}

double evalContourEquation(double alphaF, double lU, double tF, double loudnessPhon) noexcept
{
    const double phon = std::clamp(loudnessPhon, Iso226::kMinPhon, Iso226::kMaxPhon);
    const double term1 = 4.47e-3 * (std::pow(10.0, 0.025 * phon) - 1.15);
    const double term2Base = 0.4 * std::pow(10.0, (tF + lU) / 10.0 - 9.0);
    const double term2 = std::pow(term2Base, alphaF);
    const double aF = std::max(term1 + term2, 1e-12);
    return (10.0 / alphaF) * std::log10(aF) - lU + 94.0;
}

} // namespace

Iso226::BandParameters Iso226::interpolateParameters(double freqHz) noexcept
{
    const double clampedFreq = std::clamp(freqHz, kMinFreqHz, kMaxFreqHz);
    if (clampedFreq <= kFrequenciesHz.front())
        return { clampedFreq, kAlphaF.front(), kLU.front(), kTF.front() };
    if (clampedFreq >= kFrequenciesHz.back())
        return { clampedFreq, kAlphaF.back(), kLU.back(), kTF.back() };

    const auto& table = getPchipTable();
    const double logFreq = std::log10(clampedFreq);

    const auto it = std::upper_bound(table.x.begin(), table.x.end(), logFreq);
    const std::size_t upperIdx = static_cast<std::size_t>(std::distance(table.x.begin(), it));
    const std::size_t seg = std::clamp<std::size_t>(upperIdx - 1, 0, kNumBands - 2);

    return {
        clampedFreq,
        evalHermite(logFreq, seg, table.x, kAlphaF, table.alphaSlopes),
        evalHermite(logFreq, seg, table.x, kLU, table.lUSlopes),
        evalHermite(logFreq, seg, table.x, kTF, table.tFSlopes)
    };
}

double Iso226::contourSplDb(double freqHz, double loudnessPhon) noexcept
{
    const auto params = interpolateParameters(freqHz);
    return evalContourEquation(params.alphaF, params.lU, params.tF, loudnessPhon);
}

double Iso226::contourSplDbForBand(std::size_t bandIndex, double loudnessPhon) noexcept
{
    const std::size_t idx = std::min(bandIndex, kNumBands - 1);
    return evalContourEquation(kAlphaF[idx], kLU[idx], kTF[idx], loudnessPhon);
}

double Iso226::differentialContourDb(double freqHz,
                                     double referencePhon,
                                     double monitoringPhon) noexcept
{
    const double monRel = contourSplDb(freqHz, monitoringPhon) - contourSplDb(kReferenceFreqHz, monitoringPhon);
    const double refRel = contourSplDb(freqHz, referencePhon) - contourSplDb(kReferenceFreqHz, referencePhon);
    return monRel - refRel;
}

double Iso226::monitoringPhonFromListenVolume(double referencePhon,
                                              double listenVolumeDb) noexcept
{
    return std::clamp(referencePhon + listenVolumeDb, 20.0, kMaxPhon);
}

} // namespace isoroom::dsp

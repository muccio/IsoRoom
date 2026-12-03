#include "ContourFilterBank.h"
#include "Iso226.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace isoroom::dsp
{
namespace
{

constexpr std::size_t kControlIntervalSamples = 32;
constexpr std::size_t kFitPoints = 36;
constexpr double kTwoPi = 2.0 * std::numbers::pi;

bool solveLinearSystem8x8(std::array<std::array<double, ContourFilterBank::kNumContourBands>,
                                     ContourFilterBank::kNumContourBands>& a,
                          std::array<double, ContourFilterBank::kNumContourBands>& b,
                          std::array<double, ContourFilterBank::kNumContourBands>& x) noexcept
{
    constexpr std::size_t n = ContourFilterBank::kNumContourBands;

    for (std::size_t col = 0; col < n; ++col)
    {
        std::size_t pivotRow = col;
        double maxAbs = std::abs(a[col][col]);
        for (std::size_t row = col + 1; row < n; ++row)
        {
            const double val = std::abs(a[row][col]);
            if (val > maxAbs)
            {
                maxAbs = val;
                pivotRow = row;
            }
        }

        if (maxAbs < 1e-14)
            return false;

        if (pivotRow != col)
        {
            std::swap(a[col], a[pivotRow]);
            std::swap(b[col], b[pivotRow]);
        }

        const double diag = a[col][col];
        for (std::size_t row = col + 1; row < n; ++row)
        {
            const double factor = a[row][col] / diag;
            if (factor == 0.0)
                continue;

            for (std::size_t k = col; k < n; ++k)
                a[row][k] -= factor * a[col][k];
            b[row] -= factor * b[col];
        }
    }

    for (std::size_t idx = n; idx-- > 0;)
    {
        double sum = b[idx];
        for (std::size_t k = idx + 1; k < n; ++k)
            sum -= a[idx][k] * x[k];
        x[idx] = sum / a[idx][idx];
    }

    return true;
}

inline double processBiquadTdf2(double input,
                                const double b0,
                                const double b1,
                                const double b2,
                                const double a1,
                                const double a2,
                                double& z1,
                                double& z2) noexcept
{
    const double y = b0 * input + z1;
    z1 = b1 * input - a1 * y + z2;
    z2 = b2 * input - a2 * y;
    return y;
}

} // namespace

ContourFilterBank::ContourFilterBank() noexcept
{
    prepare(48000.0, 2);
    setParameters(Parameters {});
    snapToTarget();
}

void ContourFilterBank::prepare(double sampleRate, std::size_t numChannels) noexcept
{
    sampleRate_ = std::max(sampleRate, 8000.0);
    numChannels_ = std::clamp<std::size_t>(numChannels, 1, kMaxChannels);

    constexpr double smoothTimeSec = 0.015;
    sampleSmoothCoeff_ = 1.0 - std::exp(-1.0 / (smoothTimeSec * sampleRate_));
    blockSmoothCoeff_ = 1.0 - std::exp(-static_cast<double>(kControlIntervalSamples) / (smoothTimeSec * sampleRate_));

    fitContourGains();
    updateActiveCoeffs(true);
    reset();
}

void ContourFilterBank::reset() noexcept
{
    for (auto& band : bandStates_)
        for (auto& st : band)
            st = {};

    for (auto& st : subGuardStates_)
        st = {};

    controlCountdown_ = 0;
}

void ContourFilterBank::setParameters(const Parameters& params) noexcept
{
    const double prevEffectiveMon = getEffectiveMonitoringPhon();

    Parameters sanitized = params;
    sanitized.referencePhon = std::clamp(sanitized.referencePhon, Iso226::kMinPhon, Iso226::kMaxPhon);
    sanitized.monitoringPhon = std::clamp(sanitized.monitoringPhon, Iso226::kMinPhon, Iso226::kMaxPhon);
    sanitized.listenVolumeDb = std::clamp(sanitized.listenVolumeDb, -45.0, 10.0);
    sanitized.compensationAmount = std::clamp(sanitized.compensationAmount, 0.0, 1.5);
    sanitized.subGuardHz = std::clamp(sanitized.subGuardHz, 15.0, 80.0);
    sanitized.outputTrimDb = std::clamp(sanitized.outputTrimDb, -24.0, 24.0);

    const double nextEffectiveMon = sanitized.linkListenVolume
        ? Iso226::monitoringPhonFromListenVolume(sanitized.referencePhon, sanitized.listenVolumeDb)
        : sanitized.monitoringPhon;

    const bool contourChanged =
        std::abs(sanitized.referencePhon - params_.referencePhon) > 1e-6 ||
        std::abs(nextEffectiveMon - prevEffectiveMon) > 1e-6 ||
        std::abs(sanitized.compensationAmount - params_.compensationAmount) > 1e-6;

    const bool subGuardChanged =
        sanitized.subGuardEnabled != params_.subGuardEnabled ||
        std::abs(sanitized.subGuardHz - params_.subGuardHz) > 1e-4;

    params_ = sanitized;

    targetTrimGain_ = std::pow(10.0, getEffectiveOutputGainDb() / 20.0);
    targetEqWetMix_ = params_.eqBypassed ? 0.0 : 1.0;
    targetWetMix_ = params_.bypassed ? 0.0 : 1.0;

    if (contourChanged)
        fitContourGains();

    if (subGuardChanged)
    {
        currentSubGuardHz_ = params_.subGuardHz;
        currentSubGuardActive_ = params_.subGuardEnabled;
        subGuardCoeffs_ = makeCoeffs(FilterType::HighPass,
                                     currentSubGuardHz_,
                                     1.0 / std::numbers::sqrt2,
                                     0.0,
                                     sampleRate_);
    }
}

void ContourFilterBank::setListenVolumeDb(double listenVolumeDb) noexcept
{
    Parameters next = params_;
    next.listenVolumeDb = listenVolumeDb;
    next.linkListenVolume = true;
    setParameters(next);
}

double ContourFilterBank::getEffectiveMonitoringPhon() const noexcept
{
    if (params_.linkListenVolume)
        return Iso226::monitoringPhonFromListenVolume(params_.referencePhon, params_.listenVolumeDb);
    return params_.monitoringPhon;
}

double ContourFilterBank::getEffectiveOutputGainDb() const noexcept
{
    return params_.outputTrimDb + (params_.linkListenVolume ? params_.listenVolumeDb : 0.0);
}

void ContourFilterBank::snapToTarget() noexcept
{
    currentGainsDb_ = targetGainsDb_;
    currentTrimGain_ = targetTrimGain_;
    currentEqWetMix_ = targetEqWetMix_;
    currentWetMix_ = targetWetMix_;
    currentSubGuardHz_ = params_.subGuardHz;
    currentSubGuardActive_ = params_.subGuardEnabled;
    subGuardCoeffs_ = makeCoeffs(FilterType::HighPass,
                                 currentSubGuardHz_,
                                 1.0 / std::numbers::sqrt2,
                                 0.0,
                                 sampleRate_);
    updateActiveCoeffs(true);
}

ContourFilterBank::BiquadCoeffs ContourFilterBank::makeCoeffs(FilterType type,
                                                               double freqHz,
                                                               double q,
                                                               double gainDb,
                                                               double sampleRate) noexcept
{
    if (type != FilterType::HighPass && std::abs(gainDb) < 1e-6)
        return {}; // Exact identity biquad

    const double maxSafeFreq = 0.45 * sampleRate;
    const double f0 = std::clamp(freqHz, 5.0, maxSafeFreq);
    const double omega0 = kTwoPi * f0 / sampleRate;
    const double cosW0 = std::cos(omega0);
    const double sinW0 = std::sin(omega0);
    const double safeQ = std::max(q, 0.1);
    const double alpha = sinW0 / (2.0 * safeQ);

    double b0 = 1.0;
    double b1 = 0.0;
    double b2 = 0.0;
    double a0 = 1.0;
    double a1 = 0.0;
    double a2 = 0.0;

    switch (type)
    {
        case FilterType::Peaking:
        {
            const double a = std::pow(10.0, gainDb / 40.0);
            b0 = 1.0 + alpha * a;
            b1 = -2.0 * cosW0;
            b2 = 1.0 - alpha * a;
            a0 = 1.0 + alpha / a;
            a1 = -2.0 * cosW0;
            a2 = 1.0 - alpha / a;
            break;
        }
        case FilterType::LowShelf:
        {
            const double a = std::pow(10.0, gainDb / 40.0);
            const double twoSqrtAAlpha = 2.0 * std::sqrt(a) * alpha;
            b0 = a * ((a + 1.0) - (a - 1.0) * cosW0 + twoSqrtAAlpha);
            b1 = 2.0 * a * ((a - 1.0) - (a + 1.0) * cosW0);
            b2 = a * ((a + 1.0) - (a - 1.0) * cosW0 - twoSqrtAAlpha);
            a0 = (a + 1.0) + (a - 1.0) * cosW0 + twoSqrtAAlpha;
            a1 = -2.0 * ((a - 1.0) + (a + 1.0) * cosW0);
            a2 = (a + 1.0) + (a - 1.0) * cosW0 - twoSqrtAAlpha;
            break;
        }
        case FilterType::HighShelf:
        {
            const double a = std::pow(10.0, gainDb / 40.0);
            const double twoSqrtAAlpha = 2.0 * std::sqrt(a) * alpha;
            b0 = a * ((a + 1.0) + (a - 1.0) * cosW0 + twoSqrtAAlpha);
            b1 = -2.0 * a * ((a - 1.0) + (a + 1.0) * cosW0);
            b2 = a * ((a + 1.0) + (a - 1.0) * cosW0 - twoSqrtAAlpha);
            a0 = (a + 1.0) - (a - 1.0) * cosW0 + twoSqrtAAlpha;
            a1 = 2.0 * ((a - 1.0) - (a + 1.0) * cosW0);
            a2 = (a + 1.0) - (a - 1.0) * cosW0 - twoSqrtAAlpha;
            break;
        }
        case FilterType::HighPass:
        {
            b0 = (1.0 + cosW0) * 0.5;
            b1 = -(1.0 + cosW0);
            b2 = (1.0 + cosW0) * 0.5;
            a0 = 1.0 + alpha;
            a1 = -2.0 * cosW0;
            a2 = 1.0 - alpha;
            break;
        }
    }

    const double invA0 = 1.0 / a0;
    return {
        b0 * invA0,
        b1 * invA0,
        b2 * invA0,
        a1 * invA0,
        a2 * invA0
    };
}

double ContourFilterBank::evalCoeffsMagnitudeSquared(const BiquadCoeffs& c,
                                                     double freqHz,
                                                     double sampleRate) noexcept
{
    const double w = kTwoPi * std::clamp(freqHz, 1.0, 0.49 * sampleRate) / sampleRate;
    const double cosW = std::cos(w);
    const double sinW = std::sin(w);
    const double cos2W = 2.0 * cosW * cosW - 1.0;
    const double sin2W = 2.0 * sinW * cosW;

    const double numRe = c.b0 + c.b1 * cosW + c.b2 * cos2W;
    const double numIm = -(c.b1 * sinW + c.b2 * sin2W);
    const double denRe = 1.0 + c.a1 * cosW + c.a2 * cos2W;
    const double denIm = -(c.a1 * sinW + c.a2 * sin2W);

    const double numMag2 = numRe * numRe + numIm * numIm;
    const double denMag2 = std::max(denRe * denRe + denIm * denIm, 1e-24);
    return std::max(numMag2 / denMag2, 1e-24);
}

void ContourFilterBank::fitContourGains() noexcept
{
    const double effectiveMonPhon = getEffectiveMonitoringPhon();

    if (params_.compensationAmount < 1e-6 ||
        std::abs(params_.referencePhon - effectiveMonPhon) < 1e-5)
    {
        targetGainsDb_.fill(0.0);
        return;
    }

    const double maxFitFreq = std::min(15000.0, 0.42 * sampleRate_);
    const double logMin = std::log10(20.0);
    const double logMax = std::log10(maxFitFreq);

    std::array<double, kFitPoints> fitFreqs {};
    std::array<double, kFitPoints> targetDb {};

    for (std::size_t m = 0; m < kFitPoints; ++m)
    {
        const double t = static_cast<double>(m) / static_cast<double>(kFitPoints - 1);
        fitFreqs[m] = std::pow(10.0, logMin + t * (logMax - logMin));
        targetDb[m] = params_.compensationAmount *
                      Iso226::differentialContourDb(fitFreqs[m],
                                                    params_.referencePhon,
                                                    effectiveMonPhon);
    }

    std::array<double, kNumContourBands> gains = targetGainsDb_;
    // Reasonable warm-start near 0 if previous gains were zeroed
    constexpr double kDelta = 0.05;
    constexpr double kLambda = 1e-2;
    constexpr std::size_t kIterations = 5;

    for (std::size_t iter = 0; iter < kIterations; ++iter)
    {
        std::array<std::array<double, kFitPoints>, kNumContourBands> bandDb {};
        for (std::size_t k = 0; k < kNumContourBands; ++k)
        {
            const auto coeffs = makeCoeffs(kBandSpecs[k].type,
                                           kBandSpecs[k].freqHz,
                                           kBandSpecs[k].q,
                                           gains[k],
                                           sampleRate_);
            for (std::size_t m = 0; m < kFitPoints; ++m)
                bandDb[k][m] = 10.0 * std::log10(evalCoeffsMagnitudeSquared(coeffs, fitFreqs[m], sampleRate_));
        }

        std::array<double, kFitPoints> residual {};
        for (std::size_t m = 0; m < kFitPoints; ++m)
        {
            double totalDb = 0.0;
            for (std::size_t k = 0; k < kNumContourBands; ++k)
                totalDb += bandDb[k][m];
            residual[m] = targetDb[m] - totalDb;
        }

        std::array<std::array<double, kFitPoints>, kNumContourBands> jac {};
        for (std::size_t k = 0; k < kNumContourBands; ++k)
        {
            const auto pertCoeffs = makeCoeffs(kBandSpecs[k].type,
                                               kBandSpecs[k].freqHz,
                                               kBandSpecs[k].q,
                                               gains[k] + kDelta,
                                               sampleRate_);
            for (std::size_t m = 0; m < kFitPoints; ++m)
            {
                const double pertDb = 10.0 * std::log10(evalCoeffsMagnitudeSquared(pertCoeffs, fitFreqs[m], sampleRate_));
                jac[k][m] = (pertDb - bandDb[k][m]) / kDelta;
            }
        }

        std::array<std::array<double, kNumContourBands>, kNumContourBands> hMat {};
        std::array<double, kNumContourBands> rhs {};

        for (std::size_t i = 0; i < kNumContourBands; ++i)
        {
            double grad = 0.0;
            for (std::size_t m = 0; m < kFitPoints; ++m)
                grad += jac[i][m] * residual[m];
            rhs[i] = grad;

            for (std::size_t j = i; j < kNumContourBands; ++j)
            {
                double sum = 0.0;
                for (std::size_t m = 0; m < kFitPoints; ++m)
                    sum += jac[i][m] * jac[j][m];
                if (i == j)
                    sum += kLambda;
                hMat[i][j] = sum;
                hMat[j][i] = sum;
            }
        }

        std::array<double, kNumContourBands> step {};
        if (!solveLinearSystem8x8(hMat, rhs, step))
            break;

        for (std::size_t k = 0; k < kNumContourBands; ++k)
            gains[k] = std::clamp(gains[k] + step[k], kMinBandGainDb, kMaxBandGainDb);
    }

    targetGainsDb_ = gains;
}

void ContourFilterBank::updateActiveCoeffs(bool forceAll) noexcept
{
    for (std::size_t k = 0; k < kNumContourBands; ++k)
    {
        if (forceAll || std::abs(currentGainsDb_[k] - lastAppliedGainsDb_[k]) > 1e-4)
        {
            bandCoeffs_[k] = makeCoeffs(kBandSpecs[k].type,
                                        kBandSpecs[k].freqHz,
                                        kBandSpecs[k].q,
                                        currentGainsDb_[k],
                                        sampleRate_);
            lastAppliedGainsDb_[k] = currentGainsDb_[k];
        }
    }
}

void ContourFilterBank::processBlock(float* const* channels,
                                     std::size_t numChannels,
                                     std::size_t numSamples) noexcept
{
    if (channels == nullptr || numChannels == 0 || numSamples == 0)
        return;

    const std::size_t chCount = std::min(numChannels, kMaxChannels);

    for (std::size_t n = 0; n < numSamples; ++n)
    {
        if (controlCountdown_ == 0)
        {
            for (std::size_t k = 0; k < kNumContourBands; ++k)
                currentGainsDb_[k] += blockSmoothCoeff_ * (targetGainsDb_[k] - currentGainsDb_[k]);

            updateActiveCoeffs(false);
            controlCountdown_ = kControlIntervalSamples;
        }
        --controlCountdown_;

        currentTrimGain_ += sampleSmoothCoeff_ * (targetTrimGain_ - currentTrimGain_);
        currentEqWetMix_ += sampleSmoothCoeff_ * (targetEqWetMix_ - currentEqWetMix_);
        currentWetMix_ += sampleSmoothCoeff_ * (targetWetMix_ - currentWetMix_);

        for (std::size_t ch = 0; ch < chCount; ++ch)
        {
            const double dry = static_cast<double>(channels[ch][n]);
            double eqSignal = dry;

            if (currentSubGuardActive_)
            {
                auto& st = subGuardStates_[ch];
                eqSignal = processBiquadTdf2(eqSignal,
                                             subGuardCoeffs_.b0,
                                             subGuardCoeffs_.b1,
                                             subGuardCoeffs_.b2,
                                             subGuardCoeffs_.a1,
                                             subGuardCoeffs_.a2,
                                             st.z1,
                                             st.z2);
            }

            for (std::size_t k = 0; k < kNumContourBands; ++k)
            {
                const auto& c = bandCoeffs_[k];
                auto& st = bandStates_[k][ch];
                eqSignal = processBiquadTdf2(eqSignal, c.b0, c.b1, c.b2, c.a1, c.a2, st.z1, st.z2);
            }

            const double eqBlended = dry + currentEqWetMix_ * (eqSignal - dry);
            const double wet = eqBlended * currentTrimGain_;
            const double out = dry + currentWetMix_ * (wet - dry);
            channels[ch][n] = static_cast<float>(out);
        }
    }
}

void ContourFilterBank::processStereoSample(double& left, double& right) noexcept
{
    if (controlCountdown_ == 0)
    {
        for (std::size_t k = 0; k < kNumContourBands; ++k)
            currentGainsDb_[k] += blockSmoothCoeff_ * (targetGainsDb_[k] - currentGainsDb_[k]);

        updateActiveCoeffs(false);
        controlCountdown_ = kControlIntervalSamples;
    }
    --controlCountdown_;

    currentTrimGain_ += sampleSmoothCoeff_ * (targetTrimGain_ - currentTrimGain_);
    currentEqWetMix_ += sampleSmoothCoeff_ * (targetEqWetMix_ - currentEqWetMix_);
    currentWetMix_ += sampleSmoothCoeff_ * (targetWetMix_ - currentWetMix_);

    const double dryL = left;
    const double dryR = right;
    double eqL = dryL;
    double eqR = dryR;

    if (currentSubGuardActive_)
    {
        eqL = processBiquadTdf2(eqL,
                                subGuardCoeffs_.b0,
                                subGuardCoeffs_.b1,
                                subGuardCoeffs_.b2,
                                subGuardCoeffs_.a1,
                                subGuardCoeffs_.a2,
                                subGuardStates_[0].z1,
                                subGuardStates_[0].z2);
        eqR = processBiquadTdf2(eqR,
                                subGuardCoeffs_.b0,
                                subGuardCoeffs_.b1,
                                subGuardCoeffs_.b2,
                                subGuardCoeffs_.a1,
                                subGuardCoeffs_.a2,
                                subGuardStates_[1].z1,
                                subGuardStates_[1].z2);
    }

    for (std::size_t k = 0; k < kNumContourBands; ++k)
    {
        const auto& c = bandCoeffs_[k];
        eqL = processBiquadTdf2(eqL, c.b0, c.b1, c.b2, c.a1, c.a2, bandStates_[k][0].z1, bandStates_[k][0].z2);
        eqR = processBiquadTdf2(eqR, c.b0, c.b1, c.b2, c.a1, c.a2, bandStates_[k][1].z1, bandStates_[k][1].z2);
    }

    const double blendedL = dryL + currentEqWetMix_ * (eqL - dryL);
    const double blendedR = dryR + currentEqWetMix_ * (eqR - dryR);
    const double wetL = blendedL * currentTrimGain_;
    const double wetR = blendedR * currentTrimGain_;
    left = dryL + currentWetMix_ * (wetL - dryL);
    right = dryR + currentWetMix_ * (wetR - dryR);
}

double ContourFilterBank::evaluateTargetMagnitudeDb(double freqHz, bool includeOutputTrim) const noexcept
{
    double mag2 = 1.0;

    if (!params_.eqBypassed && !params_.bypassed)
    {
        if (params_.subGuardEnabled)
        {
            const auto hpf = makeCoeffs(FilterType::HighPass,
                                        params_.subGuardHz,
                                        1.0 / std::numbers::sqrt2,
                                        0.0,
                                        sampleRate_);
            mag2 *= evalCoeffsMagnitudeSquared(hpf, freqHz, sampleRate_);
        }

        for (std::size_t k = 0; k < kNumContourBands; ++k)
        {
            const auto c = makeCoeffs(kBandSpecs[k].type,
                                      kBandSpecs[k].freqHz,
                                      kBandSpecs[k].q,
                                      targetGainsDb_[k],
                                      sampleRate_);
            mag2 *= evalCoeffsMagnitudeSquared(c, freqHz, sampleRate_);
        }
    }

    double db = 10.0 * std::log10(std::max(mag2, 1e-24));
    if (includeOutputTrim && !params_.bypassed)
        db += getEffectiveOutputGainDb();
    return db;
}

} // namespace isoroom::dsp

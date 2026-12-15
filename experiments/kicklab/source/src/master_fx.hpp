// SPDX-License-Identifier: AGPL-3.0-or-later
#pragma once

#include "engine.hpp"
#include <cmath>

namespace lab {

class MasterFx {
public:
    void beginBlock(const MasterSettings& settings);
    void process(float& left, float& right);
    float compressorReduction() const { return reduction(compressorMinimum); }
    float limiterReduction() const { return reduction(limiterMinimum); }

private:
    struct Biquad {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
        std::array<double, 2> z1{}, z2{};
        void configure(int band, double hz, double decibels);
        float process(float sample, int channel);
    };
    static float reduction(float gain) {
        return gain < 1.f ? -20.f * std::log10(std::max(gain, 1.e-6f)) : 0.f;
    }

    MasterSettings active;
    std::array<Biquad, 3> eq;
    float inputTrim = 1, currentTrim = 1, threshold = 1, slope = 0, attack = 0, release = 0;
    float compressorGain = 1, compressorMinimum = 1;
    float limiterTrim = 1, ceiling = 1, limiterRelease = 0, limiterGain = 1, limiterMinimum = 1;
};

inline void MasterFx::Biquad::configure(int band, double hz, double decibels) {
    if (decibels == 0) {
        *this = {};
        return;
    }
    constexpr double pi = 3.14159265358979323846;
    const double amplitude = std::pow(10., decibels / 40.);
    const double angle = 2. * pi * hz / Rate;
    const double cosine = std::cos(angle), sine = std::sin(angle);
    double a0 = 1;
    if (band == 1) {
        const double alpha = sine / 2.;
        b0 = 1. + alpha * amplitude;
        b1 = -2. * cosine;
        b2 = 1. - alpha * amplitude;
        a0 = 1. + alpha / amplitude;
        a1 = b1;
        a2 = 1. - alpha / amplitude;
    } else {
        const double sign = band == 0 ? -1. : 1.;
        const double sum = amplitude + 1., difference = amplitude - 1.;
        const double beta = std::sqrt(2. * amplitude) * sine;
        b0 = amplitude * (sum + sign * difference * cosine + beta);
        b1 = -2. * sign * amplitude * (difference + sign * sum * cosine);
        b2 = amplitude * (sum + sign * difference * cosine - beta);
        a0 = sum - sign * difference * cosine + beta;
        a1 = 2. * sign * (difference - sign * sum * cosine);
        a2 = sum - sign * difference * cosine - beta;
    }
    b0 /= a0;
    b1 /= a0;
    b2 /= a0;
    a1 /= a0;
    a2 /= a0;
}

inline float MasterFx::Biquad::process(float sample, int channel) {
    const double filtered = sample * b0 + z1[channel];
    z1[channel] = sample * b1 + z2[channel] - a1 * filtered;
    z2[channel] = sample * b2 - a2 * filtered;
    if (std::abs(z1[channel]) < 1.e-20)
        z1[channel] = 0;
    if (std::abs(z2[channel]) < 1.e-20)
        z2[channel] = 0;
    return float(filtered);
}

inline void MasterFx::beginBlock(const MasterSettings& settings) {
    compressorMinimum = limiterMinimum = 1;
    if (active.enabled == settings.enabled && active.values == settings.values)
        return;
    const auto on = [&](MasterStage stage) {
        return settings.enabled[int(stage)];
    };
    const auto unit = [&](MasterControl control) {
        return masterControlUnits(control, settings.values[int(control)]);
    };
    const auto gain = [](double db) {
        return float(std::pow(10., db / 20.));
    };
    const auto speed = [](double ms) {
        return float(-std::expm1(-1000. / (Rate * ms)));
    };
    inputTrim = on(MasterStage::Gain) ? gain(unit(MasterControl::InputGain)) : 1.f;
    if (!on(MasterStage::Eq))
        eq = {};
    else {
        eq[0].configure(0, 120, unit(MasterControl::Low));
        eq[1].configure(1, unit(MasterControl::MidFrequency), unit(MasterControl::Mid));
        eq[2].configure(2, 8000, unit(MasterControl::High));
    }
    threshold = gain(unit(MasterControl::Threshold));
    slope = float(1. - 1. / unit(MasterControl::Ratio));
    attack = speed(unit(MasterControl::Attack));
    release = speed(unit(MasterControl::Release));
    limiterTrim = gain(unit(MasterControl::LimiterGain));
    ceiling = gain(unit(MasterControl::Ceiling));
    limiterRelease = speed(unit(MasterControl::LimiterRelease));
    if (!on(MasterStage::Compressor))
        compressorGain = 1;
    if (!on(MasterStage::Limiter))
        limiterGain = 1;
    active = settings;
}

inline void MasterFx::process(float& left, float& right) {
    currentTrim += (inputTrim - currentTrim) * .004f;
    left *= currentTrim;
    right *= currentTrim;
    if (active.enabled[int(MasterStage::Eq)])
        for (auto& filter : eq) {
            left = filter.process(left, 0);
            right = filter.process(right, 1);
        }
    if (active.enabled[int(MasterStage::Compressor)]) {
        const float peak = std::max(std::abs(left), std::abs(right));
        const float target = peak > threshold ? std::pow(threshold / peak, slope) : 1.f;
        compressorGain += (target - compressorGain) * (target < compressorGain ? attack : release);
        compressorMinimum = std::min(compressorMinimum, compressorGain);
        left *= compressorGain;
        right *= compressorGain;
    }
    if (active.enabled[int(MasterStage::Limiter)]) {
        left *= limiterTrim;
        right *= limiterTrim;
        const float peak = std::max(std::abs(left), std::abs(right));
        const float target = peak > ceiling ? ceiling / peak : 1.f;
        limiterGain = std::min(target, limiterGain + (1.f - limiterGain) * limiterRelease);
        limiterMinimum = std::min(limiterMinimum, limiterGain);
        left *= limiterGain;
        right *= limiterGain;
    }
}

} // namespace lab

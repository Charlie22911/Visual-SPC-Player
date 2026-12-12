#pragma once
#include <array>
#include <cmath>

namespace visual_spc {
enum class SpectrumFrequencyScale { Linear, Mel, Log };
inline constexpr std::array spectrumFrequencyScaleNames{"linear", "mel", "log"};

inline double spectrumFrequency(double fraction, SpectrumFrequencyScale scale) {
    switch (scale) {
    case SpectrumFrequencyScale::Log: return 20 * std::pow(800.0, fraction);
    case SpectrumFrequencyScale::Mel: {
        static const double range = std::log1p(16000.0 / 700);
        return 700 * std::expm1(range * fraction);
    }
    case SpectrumFrequencyScale::Linear: return 16000 * fraction;
    }
    return 16000 * fraction;
}
}

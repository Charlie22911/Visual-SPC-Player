#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <span>
#include <string>

namespace visual_spc {
inline constexpr unsigned voicePageSize = 64, voicePageWords = voicePageSize + 1;
using VoiceMasks = std::array<uint16_t, 65536>;
inline constexpr std::array<uint32_t, 8> voiceColors{
    0xffffb456, 0xff32b2fa, 0xff94da44, 0xfffc84d9,
    0xff7076ff, 0xfff0f06e, 0xff5ce3f4, 0xffd09eff
};
inline void mergeVoiceTrace(std::span<const uint16_t> trace, VoiceMasks& masks) {
    for (size_t start=0; start<trace.size(); start+=voicePageWords) {
        const unsigned address=trace[start]*voicePageSize;
        for (unsigned i=0; i<voicePageSize; ++i) masks[address+i] |= trace[start+i+1];
    }
}
inline unsigned voiceMaskAt(std::span<const uint16_t> trace, unsigned address) {
    size_t low=0, high=trace.size()/voicePageWords;
    while (low<high) {
        const size_t middle=(low+high)/2;
        if (trace[middle*voicePageWords] < address/voicePageSize) low=middle+1;
        else high=middle;
    }
    const size_t offset=low*voicePageWords;
    return offset<trace.size() && trace[offset]==address/voicePageSize ? trace[offset+1+address%voicePageSize] : 0;
}
inline std::string describeVoiceAccess(unsigned kind) {
    const unsigned sources=kind>>3;
    std::string label;
    for (unsigned voice=0; voice<8; ++voice) if (sources & (1u<<voice)) {
        label += label.empty() ? "DSP voices " : ", ";
        label += std::to_string(voice+1);
    }
    if (sources & 256) label += label.empty() ? "Shared echo" : " · Shared echo";
    return label.empty() ? (kind & 7 ? "Other access" : "No access") : label;
}
}

#pragma once
#include "History.h"
#include <bit>

namespace visual_spc {
// Only visit addresses with access bits set. Replay retained captures when the
// view becomes active again, stopping at a gap or the persistence boundary.
class MapPersistence {
    std::array<uint64_t, 65536> seen_{};
    std::vector<uint16_t> active_;
    std::vector<const HistoryRecord*> pending_;
    uint64_t last_ = 0;
    int duration_ = 0;
public:
    std::array<uint8_t, 65536> visible{};
    bool update(const History& history, double frame, int milliseconds) {
        const auto* selected = history.selected();
        if (!selected) return false;
        const double cutoff = frame - milliseconds * 32.0;
        const auto* record = selected;
        pending_.clear();
        while (record && (record->id != last_ || milliseconds != duration_) && record->nativeFrame >= cutoff) {
            pending_.push_back(record);
            record = history.previous(*record);
        }
        bool changed = false;
        if (!record || record->id != last_ || milliseconds != duration_) {
            changed = !active_.empty();
            for (auto a : active_) visible[a] = 0;
            active_.clear();
        }
        for (auto i = pending_.rbegin(); i != pending_.rend(); ++i) {
            const auto& access = (*i)->access;
            for (unsigned b = 0; b < 8192; ++b) {
                const unsigned r = access[b], w = access[b+8192], x = access[b+16384];
                for (unsigned mask = r | w | x; mask; mask &= mask - 1) {
                    const unsigned bit = std::countr_zero(mask);
                    const auto a = static_cast<uint16_t>(8*b + bit);
                    if (!visible[a]) active_.push_back(a);
                    const auto kind = static_cast<uint8_t>(((r >> bit) & 1) | (((w >> bit) & 1) << 1) | (((x >> bit) & 1) << 2));
                    changed |= visible[a] != kind;
                    visible[a] = kind;
                    seen_[a] = (*i)->nativeFrame;
                }
            }
        }
        last_ = selected->id;
        duration_ = milliseconds;
        std::erase_if(active_, [&](uint16_t a) {
            if (seen_[a] >= cutoff) return false;
            visible[a] = 0;
            changed = true;
            return true;
        });
        return changed;
    }
};
}

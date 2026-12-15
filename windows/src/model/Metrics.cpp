#include "Metrics.h"
#include <algorithm>
#include <cmath>
#include <stdexcept>
namespace visual_spc {
namespace {
// Access planes are packed little-endian. Mask both partial bytes before
// scanning the interior. Once all three kinds are present, the OR is final.
unsigned bucketAccess(const Capture& record, unsigned begin, unsigned end) {
    const unsigned first = begin >> 3, last = (end - 1) >> 3;
    const unsigned left = 255u << (begin & 7), right = 255u >> (7 - ((end - 1) & 7));
    const auto read = [&](unsigned i, unsigned mask) {
        return (record.access[i] & mask ? 1u : 0u) |
            (record.access[i + 8192] & mask ? 2u : 0u) |
            (record.access[i + 16384] & mask ? 4u : 0u);
    };
    if (first == last) return read(first, left & right);
    unsigned kinds = read(first, left) | read(last, right);
    for (unsigned i = first + 1; kinds != 7 && i < last; ++i) kinds |= read(i, 255);
    return kinds;
}
}
std::pair<uint32_t, uint32_t> bucketRange(uint32_t start, uint32_t span, uint32_t columns, uint32_t x) {
    if (!columns || columns > span || !span || span > 65536 || start > 65536 - span || x >= columns)
        throw std::invalid_argument("Invalid address buckets");
    return {start + static_cast<uint32_t>(uint64_t(x) * span / columns),
        start + static_cast<uint32_t>(uint64_t(x + 1) * span / columns)};
}
Metrics::Metrics(const AnalysisKernels& kernels) : kernels_(kernels) {
    for (unsigned i = 1; i <= 256; ++i) countLog_[i] = i * std::log2(i);
    for (unsigned i = 1; i < 256; ++i) {
        const double p = i / 256.0;
        binary_[i] = static_cast<float>(-p * std::log2(p) - (1 - p) * std::log2(1 - p));
    }
}
std::vector<float> Metrics::entropy(const std::array<uint8_t, 65536>& ram, bool bits) const {
    std::vector<float> output(bits ? 2048 : 256);
    for (unsigned block = 0; block < 256; ++block) {
        if (bits) {
            const auto bitCounts = kernels_.bits(ram.data() + block * 256, nullptr, 256);
            for (unsigned lane = 0; lane < 8; ++lane) output[lane * 256 + block] = binary_[bitCounts.lanes[lane]];
        } else {
            std::array<unsigned, 256> counts{};
            for (unsigned a = block * 256; a < (block + 1) * 256; ++a) ++counts[ram[a]];
            double sum = 0; for (const auto count : counts) sum += countLog_[count];
            output[block] = static_cast<float>(std::clamp(8 - sum / 256, 0.0, 8.0));
        }
    }
    return output;
}
ReducedRow Metrics::reduce(const HistoryRecord& record, const HistoryRecord* previous, const ViewConfig& config, const VoiceMasks* mergedVoices, bool densityMask) const {
    const unsigned lanes = config.bits ? 8 : 1;
    // Validate all dimensions before sizing buffers.
    bucketRange(config.start, config.span, config.columns, 0);
    ReducedRow row;
    row.values.resize(config.columns * lanes);
    row.anyChange.resize(config.columns * lanes);
    row.recordId = record.id;
    const bool xorMode = config.measurement == Measurement::Data && config.changesOnly;
    const bool density = config.measurement == Measurement::Density;
    row.valid = (!(xorMode || density) || previous || densityMask);
    if (!row.valid) return row;
    if (config.measurement == Measurement::Activity && config.underlay) row.background.resize(row.values.size());
    const auto entropies = config.measurement == Measurement::Entropy ? entropy(record.ram, config.bits) : std::vector<float>{};
    std::unique_ptr<VoiceMasks> voices;
    if (config.voiceActivity && !mergedVoices) {
        voices = std::make_unique<VoiceMasks>();
        mergeVoiceTrace(record.voiceTrace, *voices);
        mergedVoices = voices.get();
    }
    for (unsigned x = 0; x < config.columns; ++x) {
        const auto [begin, end] = bucketRange(config.start, config.span, config.columns, x);
        const double count = end - begin;
        if (config.measurement == Measurement::Entropy) {
            for (auto a = begin; a < end;) {
                const auto next = std::min(end, ((a >> 8) + 1) * 256);
                for (unsigned lane = 0; lane < lanes; ++lane) {
                    auto& value = row.values[lane * config.columns + x];
                    value = static_cast<float>(value + entropies[lane * 256 + (a >> 8)] * (next - a) / count);
                }
                a = next;
            }
            continue;
        }
        const unsigned length = end - begin;
        if (config.measurement == Measurement::Activity) {
            unsigned access = bucketAccess(record, begin, end);
            if (mergedVoices) access |= kernels_.voiceOr(mergedVoices->data() + begin, length) << 3;
            for (unsigned lane = 0; lane < lanes; ++lane)
                row.values[lane * config.columns + x] = static_cast<float>(access);
            if (!config.underlay) continue;
        }
        const auto* data = record.ram.data() + begin;
        const auto* old = xorMode || (density && !densityMask) ? previous->ram.data() + begin : nullptr;
        BitCounts sums{};
        if (config.bits && !density) sums = kernels_.bits(data, old, length);
        else sums.lanes[lanes - 1] = kernels_.sum(data, old, length, density);
        for (unsigned lane = 0; lane < lanes; ++lane) {
            const auto index = lane * config.columns + x;
            const auto sum = sums.lanes[lane];
            const auto mean = static_cast<float>(sum / count);
            if (config.measurement == Measurement::Activity) {
                row.background[index] = mean;
            } else {
                row.values[index] = mean;
                row.anyChange[index] = sum != 0;
            }
        }
    }
    return row;
}
const ReducedRow& Metrics::cached(const HistoryRecord& record, const HistoryRecord* previous, const ViewConfig& config) const {
    const RowKey key{record.id, previous ? previous->id : 0, config.start, config.span, config.columns,
        config.measurement, config.bits, config.changesOnly, config.underlay, config.voiceActivity};
    if (const auto found = rowIndex_.find(key); found != rowIndex_.end()) {
        rows_.splice(rows_.begin(), rows_, found->second);
        return found->second->second;
    }
    auto row = reduce(record, previous, config);
    const auto bytes = [](const ReducedRow& r) { return (r.values.size() + r.background.size()) * sizeof(float) + r.anyChange.size(); };
    const auto size = bytes(row);
    while (cacheBytes_ + size > 16 * 1024 * 1024 && !rows_.empty()) {
        cacheBytes_ -= bytes(rows_.back().second); rowIndex_.erase(rows_.back().first); rows_.pop_back();
    }
    rows_.emplace_front(key, std::move(row));
    try { rowIndex_.emplace(key, rows_.begin()); }
    catch (...) { rows_.pop_front(); throw; }
    cacheBytes_ += size;
    return rows_.front().second;
}
ReducedRow Metrics::band(const History& history, const ViewConfig& config, double begin, double end) const {
    bucketRange(config.start, config.span, config.columns, 0);
    ReducedRow result;
    const auto* selected = history.selected();
    if (!selected || !std::isfinite(begin) || !std::isfinite(end) || begin >= end) return result;
    const auto& records = history.records();
    auto first = std::upper_bound(records.begin(), records.end(), begin,
        [](double f, const auto& record) { return f < static_cast<double>(record->nativeFrame); });
    const bool xorMode = (config.measurement == Measurement::Data && config.changesOnly) || config.measurement == Measurement::Density;
    auto masks = xorMode ? std::make_unique<HistoryRecord>() : nullptr;
    const HistoryRecord* last = nullptr;
    for (auto i = first; i != records.end() && (*i)->id <= selected->id; ++i) {
        const auto& record = **i;
        if (record.intervalBegin >= end) break;
        if (!record.continuous) continue;
        if (xorMode) {
            const auto* previous = history.previous(record); if (!previous) continue;
            kernels_.merge(masks->ram.data() + config.start, record.ram.data() + config.start,
                previous->ram.data() + config.start, config.span);
            last = &record; continue;
        }
        if (config.measurement != Measurement::Activity) { last = &record; continue; }
        const auto& row = cached(record, history.previous(record), config);
        if (!row.valid) continue;
        if (result.valid) {
            for (std::size_t x = 0; x < row.values.size(); ++x)
                result.values[x] = static_cast<float>(static_cast<unsigned>(row.values[x]) | static_cast<unsigned>(result.values[x]));
            result.background = row.background; result.recordId = row.recordId;
        } else result = row;
    }
    if (last && xorMode) {
        auto plain = config; plain.changesOnly = false;
        masks->id = last->id; result = reduce(*masks, nullptr, plain, nullptr, plain.measurement == Measurement::Density);
    } else if (last) result = cached(*last, history.previous(*last), config);
    return result;
}
}

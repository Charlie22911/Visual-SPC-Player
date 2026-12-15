#include "model/PresentationState.h"
#include "model/FrameTiming.h"
#include "test_check.h"
using namespace visual_spc;
int main() {
    FrameTiming timing;
    for (int i = 0; i < 60; ++i) timing.record({1000.0 / 60, 2, 12, 0.5, 3}, 60);
    CHECK(timing.summary.samples == 60 && timing.summary.late == 0);
    CHECK(timing.summary.gpu == 3 && timing.summary.cpu == 2 && timing.summary.wait == 12);
    CHECK(std::abs(timing.summary.p95 - 1000.0 / 60) < 0.01);
    for (int i = 0; i < 25; ++i) {
        timing.record({32, 2, 29, 0.5, -1}, 60);
        timing.record({8, 1, 6, 0.5, -1}, 60);
    }
    CHECK(timing.summary.late == 25 && timing.summary.p95 == 32 && timing.summary.gpu < 0);
    timing.record({33.33, 2, 30, 0.5, 1}, 30);
    CHECK(timing.summary.samples == 0);
    timing.reset();
    for(int i=0;i<30;++i) timing.record({34, 2, 31, 0.5, i == 0 ? 2.0 : -1.0}, 30);
    CHECK(timing.summary.samples == 30 && timing.summary.late == 0 && timing.summary.gpu == 2);
    timing.reset();
    for (int i=0;i<10;++i) timing.record({100, 1, 0, 0.25, -1}, effectiveDrawRate(60,false));
    CHECK(timing.summary.targetHz == 10 && timing.summary.late == 0);
    PlaybackIntent intent;
    intent.request(1, true); intent.complete(1, false);
    CHECK(!intent.playing()); // Failed replacement preserves paused playback.
    intent.setPlaying(true); intent.request(2, true); intent.complete(2, false);
    CHECK(intent.playing());
    intent.request(3, true); intent.setPlaying(false); intent.complete(3, true);
    CHECK(!intent.playing()); // A pause during a load wins over autoplay.
    intent.request(4, true); intent.complete(3, true); CHECK(!intent.playing());
    intent.complete(4, true); CHECK(intent.playing());
    intent.setPlaying(false); intent.request(5, false); intent.complete(5, true); CHECK(!intent.playing());
    PreparedLoadState pending;
    auto* a = reinterpret_cast<spc_native_instance*>(uintptr_t(1));
    auto* b = reinterpret_cast<spc_native_instance*>(uintptr_t(2));
    CHECK(!pending.begin(1));
    LoadResult first; first.id = 1; first.instance = a;
    CHECK(!pending.receive(std::move(first)));
    CHECK(!pending.commit([](auto*) { return false; })); // Audio queue full.
    CHECK(pending.begin(2) == a); // Caller retires stale ownership.
    unsigned enqueued = 0;
    CHECK(!pending.commit([&](auto*) { ++enqueued; return true; }));
    CHECK(enqueued == 0);
    LoadResult second; second.id = 2; second.instance = b;
    CHECK(!pending.receive(std::move(second)));
    spc_native_instance* delivered = nullptr;
    auto accepted = pending.commit([&](auto* pointer) { delivered = pointer; ++enqueued; return true; });
    CHECK(delivered == b);
    CHECK(accepted && accepted->id == 2 && !accepted->instance && enqueued == 1);
    MapActivityUnion activity;
    std::array<uint8_t, 24576> access{};
    access[0] = 1; activity.add(access);
    access.fill(0); access[1] = 2; activity.add(access);
    CHECK(activity.bytes()[0] == 1 && activity.bytes()[1] == 2);
    activity.drawn(); access.fill(0); access[2] = 4; activity.add(access);
    CHECK(activity.bytes()[0] == 0 && activity.bytes()[1] == 0 && activity.bytes()[2] == 4);
    const auto normal = plotSampling(1200, 800, 1, false, 65536);
    const auto high = plotSampling(2400, 1600, 2, false, 65536);
    CHECK(normal.columns == high.columns && normal.rows == high.rows);
    const auto bitNormal = plotSampling(1200, 800, 1, true, 65536);
    const auto bitHigh = plotSampling(2400, 1600, 2, true, 65536);
    CHECK(bitNormal.columns == bitHigh.columns && bitNormal.rows == bitHigh.rows);
    CHECK(plotRowAt(400, 800, normal.rows) == plotRowAt(800, 1600, high.rows));
    CHECK(physicalMapScale(1, 2) == 2);
    ScanSelection scan;
    scan.begin(1); CHECK(scan.accepts(1));
    scan.invalidate(); CHECK(!scan.accepts(1)); // Late batch after Open files.
    scan.begin(2); CHECK(!scan.accepts(1) && scan.accepts(2));
    float zoom = 1;
    for (unsigned i = 0; i < 1000; ++i) zoom = clampMapScale(zoom * 2);
    CHECK(zoom == 256);
    for (unsigned i = 0; i < 1000; ++i) zoom = clampMapScale(zoom * 0.5f);
    CHECK(zoom == 0.01f);
    CHECK(effectiveDrawRate(240, false) == 10);
    CHECK(effectiveDrawRate(240, true) == 240);

    const auto display = framePacing(240000, 1001, 0, 1);
    CHECK(display.syncInterval == 1 && display.numerator == 240000 && display.denominator == 1001);
    for (unsigned divisor : {2u, 3u, 4u}) {
        const auto divided = framePacing(144, 1, 0, divisor);
        CHECK(divided.syncInterval == divisor && divided.rate() == 144.0 / divisor);
    }
    const auto fixed = framePacing(240, 1, 60, 1);
    CHECK(fixed.syncInterval == 4 && fixed.rate() == 60.0);
    const auto fractional = framePacing(60000, 1001, 30, 1);
    CHECK(fractional.syncInterval == 2 && fractional.numerator == 60000 && fractional.denominator == 2002);
    const auto inexact = framePacing(144, 1, 60, 1);
    CHECK(inexact.syncInterval == 0 && inexact.rate() == 60.0);
    CHECK(framePacing(240, 1, 30, 1).syncInterval == 0); // DXGI supports intervals through four.
    CHECK(nextFrameDeadline(1000, 100, 1020) == 1100);
    CHECK(nextFrameDeadline(1000, 100, 1100) == 1200);
    CHECK(nextFrameDeadline(1000, 100, 1450) == 1550);
}

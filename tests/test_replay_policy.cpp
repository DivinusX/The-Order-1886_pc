// Issue #79: which persisted shader stages replay in a new process, and how refusals are reported.
#include <cassert>
#include <cstdio>
#include <string>

#include "video_core/renderer_vulkan/vk_replay_policy.h"

using namespace Vulkan::ReplayPolicy;

int main() {
    // Ordinary stages replay.
    static_assert(Classify(false, false, false) == Refusal::None);
    static_assert(Classify(false, false, true) == Refusal::None);

    // The confirmed failure mode: SRT fallback variants are refused by default, so they are
    // translated again every session (1031 of 1569 keys in a real store).
    static_assert(Classify(true, false, false) == Refusal::SrtFallback);
    // The opt-in switch lets them replay.
    static_assert(Classify(true, false, true) == Refusal::None);

    // Motion-vector vertex shaders embed session-local addresses: never, switch or not.
    static_assert(Classify(false, true, false) == Refusal::MotionVertex);
    static_assert(Classify(true, true, true) == Refusal::MotionVertex);

    Counters counters;
    assert(counters.Take() == "none");
    for (int i = 0; i < 620; ++i) {
        counters.Count(Refusal::SrtFallback);
    }
    counters.Count(Refusal::MotionVertex);
    counters.Count(Refusal::None);  // not a refusal
    counters.Count(Refusal::Count); // out of range, ignored
    assert(counters.Take() == "SRT fallback 620, motion VS 1");
    assert(counters.Take() == "none"); // Take resets

    counters.Count(Refusal::MetaMissing);
    counters.Count(Refusal::SpvMissing);
    counters.Count(Refusal::BinaryVersion);
    assert(counters.Take() == "meta missing 1, binary version 1, SPIR-V missing 1");

    std::puts("replay policy: ok");
    return 0;
}

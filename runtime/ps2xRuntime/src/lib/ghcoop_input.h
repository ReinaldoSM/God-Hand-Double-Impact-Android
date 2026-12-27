// God Hand: Double Impact | Morebs | 2026-12-20 | Added in this modified distribution | GPL-3.0
#pragma once
#include "ps2x/iop/iop_pad.h"
#include <cstdlib>
#include <mutex>
#include <atomic>
#include <string_view>

namespace ghcoop {
using Pad = ps2x::iop::PadInputState;
inline bool enabled() {
    static const bool active = [] {
        auto *value = std::getenv("GHR_LOCAL_COOP");
        return value && std::string_view(value) == "1";
    }();
    return active;
}
inline std::atomic<bool> rescuePartner{false};
inline std::atomic<bool> secondPilot{false};
inline std::atomic<void(*)(Pad&,Pad&)> menuInput{nullptr};
struct Pair {
    std::array<Pad,2> pads{};
    std::array<uint16_t,2> pressed{};
    uint64_t sequence{};
};
class Input {
    std::mutex lock;
    Pair current{};
public:
    void publish(Pad one, Pad two, bool blocked) {
        std::lock_guard guard(lock);
        const Pad next[]{one,two};
        for (size_t i=0; i<2; ++i) {
            auto& prev = current.pads[i];
            if (blocked || !next[i].connected) {
                prev = {};
                current.pressed[i] = 0;
                continue;
            }
            current.pressed[i] |= static_cast<uint16_t>(next[i].buttons & ~prev.buttons);
            prev = next[i];
        }
        ++current.sequence;
    }
    Pair consume() {
        std::lock_guard guard(lock);
        auto result = current;
        current.pressed = {};
        return result;
    }
};
inline Input inputs;
inline std::atomic<bool> physicalPad[2]{};
}

#ifdef __ANDROID__
namespace ghcoop {
inline void sampleAndroid(Pad& one, Pad& two, bool blocked, bool first, bool second) {
    physicalPad[0].store(first);
    physicalPad[1].store(second);
    if (!blocked)
        if (auto poll = menuInput.load()) poll(one, two);
    Pad p1 = one, p2 = two;
    p1.connected = first && one.connected;
    p2.connected = second && two.connected;
    inputs.publish(p1, p2, blocked);
    if (!blocked && secondPilot.load() && p2.connected) one = p2;
}
}
#endif

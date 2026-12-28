// Double Impact Android | Morebs | GPL-3.0
#pragma once
#include <atomic>
#include "ps2x/iop/iop_pad.h"
namespace di_touch {
struct Controller {
    // Keep brief taps between two samples. Bits 16..47 hold the analog axes.
    std::atomic<uint64_t> current{0};
    std::atomic<uint16_t> pending{0};
    void update(uint64_t next) {
        auto old = current.exchange(next);
        if (!next) pending.store(0);
        else pending.fetch_or(static_cast<uint16_t>(next & ~old));
    }
    void merge(ps2x::iop::PadInputState& pad, bool blocked) {
        auto taps = pending.exchange(0);
        auto bits = current.load();
        if (!bits || blocked) return;
        pad.connected = true;
        uint16_t buttons = static_cast<uint16_t>(bits | taps);
        pad.buttons |= buttons;
        constexpr int index[] = {5,7,4,6,12,13,14,15,10,11,8,9};
        for(unsigned i=0;i<12;++i)
            if(buttons & (1u<<index[i])) pad.pressure[i]=255;
        if(bits & (1ull<<48)) {
            pad.leftX=uint8_t(bits>>16); pad.leftY=uint8_t(bits>>24);
        }
        if(bits & (1ull<<49)) {
            pad.rightX=uint8_t(bits>>32); pad.rightY=uint8_t(bits>>40);
        }
    }
};
}

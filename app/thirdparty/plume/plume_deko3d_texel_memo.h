//
// ac1-nx (2026-12-26): the texel step sizes a command list worked out last. Deko3DTexelStepSize tries 17 reciprocals for
// each of two sizes to be certain of the GPU's division; below full resolution every scaled texture of every draw that
// binds one asked it again (0.7 ms of the command stage's 5.4 ms a frame at 576 lines), a few questions over and over.
//
#pragma once

#include <cstdint>

namespace plume {
    struct Deko3DTexelStepMemo {
        // An answer depends on the two sizes, the scale code and, with the codes 4 and 6 only, one half of the heights
        // word: the key is all of that, whole, so an entry stays right for good (another frame, another resolution).
        struct Entry {
            uint64_t key = 0;  // 0: empty (the scale code of a kept one is 1 to 7)
            uint32_t step[2] = {};
        };
        // Four places for each hash (64 bytes): with one, two sizes the draws use in turn could displace each other every time.
        static constexpr uint32_t SetsLog2 = 4, Ways = 4;
        static constexpr uint32_t MaxSize = 1u << 20;  // Deko3DTexelStepSize refuses a larger one
        Entry entries[1u << SetsLog2][Ways];

        // Into 'out' what 'size' (Deko3DTexelStepSize; an argument for the test's sake) leaves there, also where it
        // returns false: the caller takes 'out' either way. One thread at a time, as the command list itself.
        template <typename Size>
        void get(Size &&size, uint32_t width, uint32_t height, uint32_t code, uint32_t heights, uint32_t out[2]) {
            code &= 7u;
            if (code == 0 || width - 1u >= MaxSize || height - 1u >= MaxSize) {  // answered there at once
                size(width, height, code, heights, out);
                return;
            }
            const uint32_t used = code == 4 ? heights & 0xFFFFu : code == 6 ? heights >> 16 : 0u;
            const uint64_t key = uint64_t(height) << 40 | uint64_t(width) << 19 | used << 3 | code;
            Entry *set = entries[(key * 0x9E3779B97F4A7C15ull) >> (64 - SetsLog2)];
            Entry *e = nullptr;
            for (uint32_t way = 0; way < Ways && !e; ++way)
                if (set[way].key == key)
                    e = &set[way];
            if (!e) {
                for (uint32_t way = Ways - 1; way; --way)  // the oldest of the four goes
                    set[way] = set[way - 1];
                e = set;
                size(width, height, code, heights, e->step);
                e->key = key;
            }
            out[0] = e->step[0];
            out[1] = e->step[1];
        }
    };
} // namespace plume

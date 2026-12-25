// ac1-nx (2026-12-26): which vertex and bone data the game still changes after the renderer has read it (ac1_late_writes.cpp;
// PC only, a diagnostic, off).
#pragma once

#include <cstddef>
#include <cstdint>

namespace ac1::late_writes {

void KickWait();  // before a kick's reads: ac1_diag_kick_wait_ms
bool On();        // ac1_diag_late_writes
// The bytes read from guest memory for a draw: kind 's' a vertex stream, 'f' data a vertex shader fetches by address.
void Read(char kind, const uint8_t *guest, size_t bytes, uint64_t vs, uint32_t stride);
void FrameEnd();  // the frame's reads against guest memory now

// ac1_diag_place: which draw stands where another object belongs. Every draw's matrix (c0-c3) and where it comes from.
struct DrawFacts {
  uint32_t buffer = 0, op = 0, ops = 0;  // the recording and the draw's place in it (0: the running device's own draw)
  uint32_t vs = 0, ps = 0, target = 0, depth = 0, index_buffer = 0, stream = 0;  // guest addresses
  uint32_t start = 0, count = 0;
  int32_t base = 0;
  uint64_t set = 0;            // the constant groups the recording set
  uint8_t c[12 * 16];          // c0-c11, the guest's bytes
  uint8_t bones[12 * 16];      // c120-c131: a skinned mesh's first three bones (0x827E1F08), their place in the world in each row's w
};
bool PlaceOn();
void Place(const DrawFacts &facts);
extern uint32_t g_buffer, g_op, g_ops;  // set by the replay around a recorded draw

}  // namespace ac1::late_writes

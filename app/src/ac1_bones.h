// ac1-nx (2026-12-26): bones of one object drawn with another one: two causes (ac1_bones.cpp).
#pragma once

#include <cstdint>

namespace ac1::bones {

// Around the game's function that puts an object's bones into its ring (0x827E1F08). 'record' is what the game keeps for them: the
// place in the ring at + 0, the frame they were put there in at + 4.
int Enter(uint32_t record);
// After it: returns when no other thread writes these bones any more. 'data' and 'bytes': the bones, for the counters.
void Leave(int cell, uint32_t record, const uint8_t *data, uint32_t bytes);
// The bones are put into the game's own notes of the constants it set too (ac1_bones_note).
bool NoteOn();

}  // namespace ac1::bones

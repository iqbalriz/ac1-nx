// ac1-nx (2026-12-26): bones of one object drawn with another one: two causes (ac1_bones.cpp). And the function that writes them, by hand
// (ac1_bones_native.cpp).
#pragma once

#include <cstdint>

struct PPCContext;

namespace ac1::bones {

constexpr uint32_t kRing = 0x82CC2E38;  // the game's ring of bones: its memory at + 0, the next free place at + 8, the frame's number at + 12

// Around the game's function that puts an object's bones into its ring (0x827E1F08). 'record' is what the game keeps for them: the
// place in the ring at + 0, the frame they were put there in at + 4. Returns the thread's mark, -1: none needed.
int Enter(uint32_t record);
// That function by hand, with the same arguments in ctx (ac1_bones_native). false: not done and nothing written, the game's own has to run.
bool Native(PPCContext& ctx, uint8_t* base, int mark = -1);
// After it: returns when these bones can be read. 'data' and 'bytes': the bones, for the counters. With ctx as the function left it and
// the object it was called for, a thread that wrote them itself does not look for others, and one that would have to wait long for them
// works them out too. Without: it waits.
void Leave(int mark, uint32_t record, const uint8_t* data, uint32_t bytes, PPCContext* ctx = nullptr, uint8_t* base = nullptr,
           uint32_t object = 0);
// The bones are put into the game's own notes of the constants it set too (ac1_bones_note).
bool NoteOn();

// Between the two files. The thread with this mark has got the place in the ring: it writes the bones of 'object' now.
void Place(int mark, uint32_t record, uint32_t object);
// Writes the bones of a mesh section (the record is at its + 4) to 'place'. The ring's bytes only ever change to what they will be: other
// threads may be reading or writing the same ones. Leaves the float mode as the game's function does.
void Write(PPCContext& ctx, uint8_t* base, uint32_t section, uint32_t object, uint32_t place);

}  // namespace ac1::bones

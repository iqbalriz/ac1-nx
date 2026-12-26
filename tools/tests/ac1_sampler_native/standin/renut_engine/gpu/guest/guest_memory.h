// The test's stand-in for app/src/renut_engine/gpu/guest/guest_memory.h (first on the include path): the same addresses, from the
// test's memory and not the kernel's.
#pragma once

#include <rex/types.h>

inline uint8_t* g_test_base = nullptr;

namespace renut::gpu {

template <typename T>
[[gnu::always_inline]] inline T* GuestPtr(u32 guest_address) {
  if (!guest_address)
    return nullptr;
#if REX_PLATFORM_WIN32
  return reinterpret_cast<T*>(g_test_base + guest_address + (guest_address >= 0xE0000000u ? 0x1000u : 0u));
#else
  return reinterpret_cast<T*>(g_test_base + guest_address);
#endif
}
template <typename T>
[[gnu::always_inline]] inline T* GuestPhysicalPtr(u32 physical_address) {
  return reinterpret_cast<T*>(g_test_base + 0xA0000000u + (physical_address & 0x1FFFFFFF));
}

}  // namespace renut::gpu

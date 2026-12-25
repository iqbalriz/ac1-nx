// ac1-nx (2026-12-23): what the test needs around it when the console's own compiler (devkitA64, bare newlib) builds it and
// qemu-aarch64 runs it on Linux: the entry point and newlib's system calls as Linux ones, and the thread pointer.
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/types.h>
#include <time.h>

#include <cerrno>
#include <cstdint>
#include <cstdlib>

namespace {
long Call(long n, long a = 0, long b = 0, long c = 0, long d = 0, long e = 0, long f = 0) {
  register long x8 asm("x8") = n;
  register long x0 asm("x0") = a;
  register long x1 asm("x1") = b;
  register long x2 asm("x2") = c;
  register long x3 asm("x3") = d;
  register long x4 asm("x4") = e;
  register long x5 asm("x5") = f;
  asm volatile("svc 0" : "+r"(x0) : "r"(x8), "r"(x1), "r"(x2), "r"(x3), "r"(x4), "r"(x5) : "memory", "cc");
  return x0;
}
void* Map(size_t size) { return (void*)Call(222, 0, long(size), 3, 0x4022, -1, 0); }  // private, anonymous, no reserve
alignas(64) uint8_t g_tls[65536];
}  // namespace

extern "C" uint8_t* g_host_base;
uint8_t* g_host_base = nullptr;
uint8_t* ReserveGuest() { return g_host_base = (uint8_t*)Map(0x100010000ull); }

int main(int argc, char** argv);
extern "C" {
// The SDK's: the store cards' groups, and the idle rings a context made outside a guest thread points at.
alignas(64) unsigned char rex_card_groups[0x4000] = {};
alignas(1 << 20) static uint8_t g_idle[2][1 << 20];  // half a megabyte used, on a megabyte
uint32_t* rex_trail_idle_ring() noexcept { return (uint32_t*)g_idle[0]; }
uint64_t* rex_runahead_idle_box() noexcept { return (uint64_t*)g_idle[1]; }

void* __aarch64_read_tp() { return g_tls; }
extern void (*__init_array_start[])();
extern void (*__init_array_end[])();
[[noreturn]] void HostStart(long* sp) {
  asm volatile("msr tpidr_el0, %0" : : "r"(g_tls));
  for (auto f = __init_array_start; f != __init_array_end; ++f) (*f)();
  exit(main(int(sp[0]), (char**)(sp + 1)));
}
[[gnu::naked]] void _start() { asm("mov x0, sp\n b HostStart"); }

// devkitPro's newlib calls the forms with the reentrancy structure first.
struct _reent;
void* _sbrk_r(_reent*, ptrdiff_t n) {
  static uint8_t* at = (uint8_t*)Map(1u << 28);
  void* r = at;
  at += n;
  return r;
}
ssize_t _write_r(_reent*, int fd, const void* p, size_t n) { return Call(64, fd, long(p), long(n)); }
ssize_t _read_r(_reent*, int fd, void* p, size_t n) { return Call(63, fd, long(p), long(n)); }
int _open_r(_reent*, const char* path, int, int) { return int(Call(56, -100, long(path), 0, 0)); }
int _close_r(_reent*, int fd) { return int(Call(57, fd)); }
off_t _lseek_r(_reent*, int fd, off_t at, int whence) { return Call(62, fd, at, whence); }
int _fstat_r(_reent*, int, struct stat* st) { st->st_mode = S_IFREG; st->st_blksize = 4096; return 0; }
int _isatty_r(_reent*, int) { return 0; }
int _gettimeofday_r(_reent*, struct timeval* tv, void*) {
  long t[2];
  Call(113, 1, long(t));
  tv->tv_sec = t[0];
  tv->tv_usec = t[1] / 1000;
  return 0;
}
int __syscall_clock_gettime(int, struct timespec* ts) { return int(Call(113, 1, long(ts))); }
[[noreturn]] void _exit(int code) { Call(94, code); for (;;) {} }
void _init() {}
void _fini() {}
}

// The generated stores' card marks (the SDK's quiet_calls_switch.cpp: one entry a register, the return address in x17, only x16
// and x17 changed): the page's card zeroed.
asm(".text\n.irp n,0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,19,20,21,22,23,24,25,26,27,28,29,30\n"
    ".global RexQuietCardMark_w\\n\nRexQuietCardMark_w\\n:\n  ubfx x16, x\\n, #12, #20\n  b RexQuietCardMarkHost\n.endr\n"
    "RexQuietCardMarkHost:\n  stp x0, x1, [sp, #-16]!\n  adrp x0, g_host_base\n  ldr x0, [x0, #:lo12:g_host_base]\n"
    "  strb wzr, [x0, x16]\n  ldp x0, x1, [sp], #16\n  br x17\n");

// One thread: the function-local statics need no locks (libstdc++'s wait for a condition variable of the console's).
extern "C" {
int __cxa_guard_acquire(long long* g) { return !*(uint8_t*)g; }
void __cxa_guard_release(long long* g) { *(uint8_t*)g = 1; }
void __cxa_guard_abort(long long*) {}
}

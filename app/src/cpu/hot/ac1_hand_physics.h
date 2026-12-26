// ac1-nx (2026-12-26): the physics of people against the town's triangle meshes, around the test of one triangle (sub_82A0E8E8,
// ac1_hand_capsule.h). Included inside `namespace banjo::hand` at the end of banjo_hand_natives.h; no #include lines.
//
//   sub_82A01780  the triangles of a mesh whose cells a box meets: Havok's MOPP tree, a byte code (with sub_82AB4658, sub_82AB3930).
//   sub_82A2ED48  a convex shape moves along a path towards another one, step by step to where they touch.
//   sub_82A1E5A8  a capsule moves along a path past a mesh: its box in the mesh's space, sub_82A01780, and for each triangle that the
//                 collision filter lets through (sub_821AC998) the triangle made ready (sub_82A00180) and sub_82A2ED48.
//   sub_82A1E820  the same without a path: the nearest points to each triangle.
//
// The game's code walks the tree by recursion with the box in memory, writes every vector to the stack number by number and reads it
// back whole (the A57 waits for each of those), asks five functions a triangle through pointers that are always the same, and goes to
// and fro between the vector unit's mode, where a number under 1.2e-38 is a zero, and the scalar one, where it is not (44 ns a write
// of the mode word on the console). Here: the same operations on the same numbers in the same order, the state of the tree in
// registers, what a call needs once read once, and one mode. The scalar steps are the forms that round alike in both modes
// (REX_FADDS_KNOWN and the like); the box's cells do not depend on the mode (Cells). At every call and at the end ctx.fpscr is as the
// game's code has it, but for sub_82A0E8E8, which sets its mode before anything else.
// Not written: the frames (dead at the return, `inexact` in hand.txt), but for what the functions called from here are given, which
// lies where the game puts it. Declined before anything is written: another class of shape, mesh, filter or agent than the town's, a
// thread whose timers are on, a tree that is broken or deeper than any, and more triangles than the game's array on the stack takes.
// Checked: tools/tests/ac1_physics_native.
#ifndef AC1_PHYSICS_WAY  // the test counts which ways were taken
#define AC1_PHYSICS_WAY(k) ((void)0)
#endif
namespace physics {

using V = simde__m128;
using u8 = uint8_t;
using u32 = uint32_t;

// A guest vector, its first word in lane 0 (the generated code has it in lane 3).
[[gnu::always_inline]] inline V Get(const u8* p) {
#if defined(__aarch64__)
  return simde__m128_from_neon_f32(vreinterpretq_f32_u8(vrev32q_u8(vld1q_u8(p))));
#else
  return simde_mm_castsi128_ps(simde_mm_shuffle_epi8(simde_mm_loadu_si128(reinterpret_cast<const simde__m128i*>(p)),
                                                     simde_mm_setr_epi8(3, 2, 1, 0, 7, 6, 5, 4, 11, 10, 9, 8, 15, 14, 13, 12)));
#endif
}
[[gnu::always_inline]] inline void Put(u8* p, V v) {
#if defined(__aarch64__)
  vst1q_u8(p, vrev32q_u8(vreinterpretq_u8_f32(simde__m128_to_neon_f32(v))));
#else
  simde_mm_storeu_si128(reinterpret_cast<simde__m128i*>(p),
                        simde_mm_shuffle_epi8(simde_mm_castps_si128(v),
                                              simde_mm_setr_epi8(3, 2, 1, 0, 7, 6, 5, 4, 11, 10, 9, 8, 15, 14, 13, 12)));
#endif
}
[[gnu::always_inline]] inline u32 Word(const u8* p) {
  u32 w;
  std::memcpy(&w, p, 4);
  return __builtin_bswap32(w);
}
[[gnu::always_inline]] inline u32 Half(const u8* p) {
  uint16_t h;
  std::memcpy(&h, p, 2);
  return __builtin_bswap16(h);
}
[[gnu::always_inline]] inline void SetWord(u8* p, u32 w) {
  w = __builtin_bswap32(w);
  std::memcpy(p, &w, 4);
}
[[gnu::always_inline]] inline float Single(const u8* p) { return std::bit_cast<float>(Word(p)); }
[[gnu::always_inline]] inline void Copy(u8* to, const u8* from) {  // 16 bytes, through one register
  simde_mm_storeu_si128(reinterpret_cast<simde__m128i*>(to), simde_mm_loadu_si128(reinterpret_cast<const simde__m128i*>(from)));
}

template <int L>
[[gnu::always_inline]] inline float Lane(V v) {
#if defined(__aarch64__)
  return vgetq_lane_f32(simde__m128_to_neon_f32(v), L);
#else
  return simde_mm_cvtss_f32(simde_mm_shuffle_ps(v, v, SIMDE_MM_SHUFFLE(L, L, L, L)));
#endif
}
template <int L>
[[gnu::always_inline]] inline V SetLane(V v, float x) {
#if defined(__aarch64__)
  return simde__m128_from_neon_f32(vsetq_lane_f32(x, simde__m128_to_neon_f32(v), L));
#else
  return simde_mm_insert_ps(v, simde_mm_set_ss(x), L << 4);
#endif
}
[[gnu::always_inline]] inline V All(float x) { return simde_mm_set1_ps(x); }
[[gnu::always_inline]] inline V Mul(V a, V b) { return simde_mm_mul_ps(a, b); }
[[gnu::always_inline]] inline V Add(V a, V b) { return simde_mm_add_ps(a, b); }
[[gnu::always_inline]] inline V Sub(V a, V b) { return simde_mm_sub_ps(a, b); }
// a * b[L], and a * b[L] + c as the generated vmaddfp rounds it.
template <int L>
[[gnu::always_inline]] inline V Mul(V a, V b) {
#if defined(__aarch64__)
  return simde__m128_from_neon_f32(vmulq_laneq_f32(simde__m128_to_neon_f32(a), simde__m128_to_neon_f32(b), L));
#else
  return simde_mm_mul_ps(a, simde_mm_shuffle_ps(b, b, SIMDE_MM_SHUFFLE(L, L, L, L)));
#endif
}
template <int L>
[[gnu::always_inline]] inline V MulAdd(V a, V b, V c) {
#if defined(__aarch64__) && defined(REX_VMX_FUSED_MADD)
  return simde__m128_from_neon_f32(vfmaq_laneq_f32(simde__m128_to_neon_f32(c), simde__m128_to_neon_f32(a), simde__m128_to_neon_f32(b), L));
#else
  return REX_VMADDFP(a, simde_mm_shuffle_ps(b, b, SIMDE_MM_SHUFFLE(L, L, L, L)), c);
#endif
}
// vmsum3fp: (x + y) + (z + 0).
[[gnu::always_inline]] inline float Dot(V a, V b) {
#if defined(__aarch64__)
  return vaddvq_f32(vsetq_lane_f32(0.0f, vmulq_f32(simde__m128_to_neon_f32(a), simde__m128_to_neon_f32(b)), 3));
#else
  return simde_mm_cvtss_f32(simde_mm_dp_ps(a, b, 0x71));
#endif
}
// The lower and the higher of two (which of two zeros comes out is no matter here). A NaN on either side comes through, unlike in the
// game's: Cells declines those.
[[gnu::always_inline]] inline V Lower(V a, V b) {
#if defined(__aarch64__)
  return simde__m128_from_neon_f32(vminq_f32(simde__m128_to_neon_f32(a), simde__m128_to_neon_f32(b)));
#else
  return simde_mm_or_ps(simde_mm_min_ps(a, b), simde_mm_cmpunord_ps(a, b));
#endif
}
[[gnu::always_inline]] inline V Higher(V a, V b) {
#if defined(__aarch64__)
  return simde__m128_from_neon_f32(vmaxq_f32(simde__m128_to_neon_f32(a), simde__m128_to_neon_f32(b)));
#else
  return simde_mm_or_ps(simde_mm_max_ps(a, b), simde_mm_cmpunord_ps(a, b));
#endif
}
// x, y and z of all three are numbers: no infinity, no NaN.
[[gnu::always_inline]] inline bool Finite(V a, V b, V c) {
#if defined(__aarch64__)
  const auto size = [](V v) { return vreinterpretq_u32_f32(vabsq_f32(simde__m128_to_neon_f32(v))); };
  return vmaxvq_u32(vsetq_lane_u32(0, vmaxq_u32(vmaxq_u32(size(a), size(b)), size(c)), 3)) < 0x7F800000u;
#else
  const simde__m128 zero = simde_mm_setzero_ps();  // a number times 0 is 0, anything else a NaN
  const simde__m128 all = simde_mm_add_ps(simde_mm_add_ps(simde_mm_mul_ps(a, zero), simde_mm_mul_ps(b, zero)), simde_mm_mul_ps(c, zero));
  return (simde_mm_movemask_ps(simde_mm_cmpunord_ps(all, all)) & 7) == 0;
#endif
}

// A body's three axes with the numbers of each axis in one lane, for the game's vmsum3fp of a vector with each of them.
struct Turned {
  V x, y, z;
};
[[gnu::always_inline]] inline Turned Turn(V a, V b, V c) {
  const V zero = simde_mm_setzero_ps();
  const V ac = simde_mm_unpacklo_ps(a, c), b0 = simde_mm_unpacklo_ps(b, zero);
  return {simde_mm_unpacklo_ps(ac, b0), simde_mm_unpackhi_ps(ac, b0),
          simde_mm_unpacklo_ps(simde_mm_unpackhi_ps(a, c), simde_mm_unpackhi_ps(b, zero))};
}
// (a.v, b.v, c.v, 0): each (x + y) + (z + 0).
[[gnu::always_inline]] inline V Into(const Turned& t, V v) {
  return Add(Add(Mul<0>(t.x, v), Mul<1>(t.y, v)), Add(Mul<2>(t.z, v), simde_mm_setzero_ps()));
}

// ---- the tree of cells -------------------------------------------------------------------------------------------------------------

// A box in the tree's own whole numbers, 24 bits an axis.
struct Box {
  int32_t lo[3], hi[3];
};

// The cells of a box in the mesh's space (sub_82A01780's sums and sub_82AB4658's): info = the tree's, +16 its corner, +28 cells a metre.
//
// The mode. The game takes the higher of corner and box in the vector unit's and subtracts and multiplies in the scalar one; the same
// whole numbers come out in either: a number under 2^-126 that is a zero in one of them moves a difference only where the difference
// itself is under 2^-100 (to a larger one it adds less than half its last place), and that times less than 2^100 cells is no cell.
[[gnu::always_inline]] inline bool Cells(const u8* info, V low, V high, Box& box) {
  const V corner = Get(info + 16);
  const float cells = Lane<3>(corner);
  if ((std::bit_cast<u32>(cells) & 0x7FFFFFFFu) - 0x00800000u >= 0x71800000u - 0x00800000u) [[unlikely]] return false;
  if (!Finite(corner, low, high)) [[unlikely]] return false;
  const V a = Higher(corner, low), b = Lower(Add(corner, All(16777216.0f / cells)), high);
#if defined(__aarch64__)
  const auto whole = [&](V v) {
    return vcvtq_s32_f32(vmulq_n_f32(vsubq_f32(simde__m128_to_neon_f32(v), simde__m128_to_neon_f32(corner)), cells));
  };
  const int32x4_t lo = vsubq_s32(whole(a), vdupq_n_s32(1)), hi = vaddq_s32(whole(b), vdupq_n_s32(1));
  box = {{vgetq_lane_s32(lo, 0), vgetq_lane_s32(lo, 1), vgetq_lane_s32(lo, 2)},
         {vgetq_lane_s32(hi, 0), vgetq_lane_s32(hi, 1), vgetq_lane_s32(hi, 2)}};
#else
  const auto whole = [&](V v, int32_t (&out)[3], u32 more) {
    float x[4];
    simde_mm_storeu_ps(x, Mul(Sub(v, corner), All(cells)));
    for (int k = 0; k < 3; ++k) out[k] = int32_t(u32(rex::ppc::fctiwz(double(x[k]))) + more);
  };
  whole(a, box.lo, ~0u);
  whole(b, box.hi, 1);
#endif
  return true;
}

// sub_82AB3930: the triangles of the cells that the box meets, in the game's order, found(number) for each (false: no more room).
// A node sees eight bits an axis: the box shifted down, less the node's own corner. The game walks into the first of two branches by a
// call of itself; here the second one waits in a list, its code asked for from the memory meanwhile (a branch in another 512 bytes of
// code starts with the jump there: 12, and which).
// False: a code that the tree has no meaning for, more branches waiting or more steps down than a tree has, or found said so.
struct Node {
  int32_t lo[3], hi[3];
  u32 corner[3], shift;
};
template <class Found>
[[gnu::always_inline]] inline bool Walk(const u8* tree, const Box& box, Found&& found) {
  constexpr int kWaiting = 64, kSteps = 20;
  struct Later {
    const u8* code;
    Node* node;
    u32 first, chunk;
  } later[kWaiting];
  Node nodes[kSteps];
  Node* at = nodes;
  for (int k = 0; k < 3; ++k) at->lo[k] = box.lo[k] >> 16, at->hi[k] = (box.hi[k] >> 16) + 1, at->corner[k] = 0;
  at->shift = 0;
  const u8* p = tree;
  const u32 chunked = *tree == 13 ? ~0u : 0u;  // a tree in chunks has its chunk's number in the triangles' numbers
  u32 first = 0, chunk = 0;
  int waiting = 0;
  for (;;) {
    // The box lies in the first branch, in the second one, in both or in none.
    const auto split = [&](bool in_one, bool in_two, const u8* one, const u8* two) {
      if (in_one & in_two) {
        if (waiting == kWaiting) [[unlikely]] return false;
        __builtin_prefetch(*two == 12 ? tree + (Half(two + 1) << 9) : two);
        later[waiting++] = {two, at, first, chunk};
        p = one;
        return true;
      }
      p = in_two ? two : in_one ? one : nullptr;
      return true;
    };
    const u32 op = *p;
    if (op - 38 < 3) {  // two planes: nothing outside of them
      const Node& n = *at;
      if (n.hi[op - 38] < int32_t(p[1]) || n.lo[op - 38] >= int32_t(p[2])) {
        p = nullptr;
      } else {
        p += 3;
        continue;
      }
    } else if (op - 16 < 3) {  // one plane for each branch
      if (!split(at->lo[op - 16] < int32_t(p[1]), at->hi[op - 16] > int32_t(p[2]), p + 4, p + 4 + p[3])) [[unlikely]] return false;
    } else {
      switch (op) {
        case 0:
          p = nullptr;
          break;
        case 1: case 2: case 3: case 4: {  // the next bits
          if (at == nodes + kSteps - 1) [[unlikely]] return false;
          const Node& n = *at++;
          const u32 shift = n.shift + op, down = std::min<u32>((16 - shift) & 63, 31);
          const u32 x = (n.corner[0] + p[1]) << op, y = (n.corner[1] + p[2]) << op, z = (n.corner[2] + p[3]) << op;
          at->lo[0] = int32_t(u32(box.lo[0] >> down) - x), at->hi[0] = int32_t(u32(box.hi[0] >> down) - x + 1);
          at->lo[1] = int32_t(u32(box.lo[1] >> down) - y), at->hi[1] = int32_t(u32(box.hi[1] >> down) - y + 1);
          at->lo[2] = int32_t(u32(box.lo[2] >> down) - z), at->hi[2] = int32_t(u32(box.hi[2] >> down) - z + 1);
          at->corner[0] = x, at->corner[1] = y, at->corner[2] = z, at->shift = shift;
          p += 4;
          break;
        }
        case 5:
          p += 2 + p[1];
          break;
        case 6:
          p += 3 + Half(p + 1);
          break;
        case 7:
          p += 4 + (Half(p + 1) << 8 | p[3]);
          break;
        case 9:
          first += p[1], p += 2;
          break;
        case 10:
          first += Half(p + 1), p += 3;
          break;
        case 11:
          first = Word(p + 1), p += 5;
          break;
        case 12:
          chunk = Half(p + 1), p = tree + (chunk << 9);
          break;
        case 13:
          p += 5;
          break;
        case 19: case 20: case 21: case 22: case 23: case 24: case 25: case 26: case 27: case 28: {  // planes across two or three axes
          const Node& n = *at;
          const u32 lx = u32(n.lo[0]), ly = u32(n.lo[1]), lz = u32(n.lo[2]), hx = u32(n.hi[0]), hy = u32(n.hi[1]), hz = u32(n.hi[2]);
          u32 lo, hi, times = 2, less = 0;
          switch (op) {
            case 19: lo = lz + ly, hi = hz + hy; break;
            case 20: lo = ly - hz, hi = hy - lz, less = 255; break;
            case 21: lo = lz + lx, hi = hz + hx; break;
            case 22: lo = lx - hz, hi = hx - lz, less = 255; break;
            case 23: lo = ly + lx, hi = hy + hx; break;
            case 24: lo = lx - hy, hi = hx - ly, less = 255; break;
            case 25: lo = lz + ly + lx, hi = hz + hy + hx, times = 3; break;
            case 26: lo = ly - hz + lx, hi = hy - lz + hx, times = 3, less = 255; break;
            case 27: lo = lz - hy + lx, hi = hz - ly + hx, times = 3, less = 255; break;
            default: lo = lx - hz - hy, hi = hx - lz - ly, times = 3, less = 510; break;
          }
          if (!split(int32_t(lo) < int32_t(p[1] * times - less), int32_t(hi) > int32_t(p[2] * times - less), p + 4, p + 4 + p[3])) [[unlikely]]
            return false;
          break;
        }
        case 32: case 33: case 34: {  // one plane for both branches
          const bool over = at->hi[op - 32] > int32_t(p[1]);
          if (!split(!over || at->lo[op - 32] <= int32_t(p[1]), over, p + 3, p + 3 + p[2])) [[unlikely]] return false;
          break;
        }
        case 35: case 36: case 37:  // as 16 to 18, for branches further away
          if (!split(at->lo[op - 35] < int32_t(p[1]), at->hi[op - 35] > int32_t(p[2]), p + 7 + Half(p + 3), p + 7 + Half(p + 5))) [[unlikely]]
            return false;
          break;
        case 41: case 42: case 43:  // as 38 to 40, with all of the bits
          if (box.hi[op - 41] < int32_t(Half(p + 1) << 8 | p[3]) || box.lo[op - 41] > int32_t(Half(p + 4) << 8 | p[6])) p = nullptr;
          else p += 7;
          break;
        case 96: case 97: case 98: case 99:  // a property of the triangles to come: nobody asks for it here
          p += 2;
          break;
        case 100: case 101: case 102: case 103:
          p += 3;
          break;
        case 104: case 105: case 106: case 107:
          p += 5;
          break;
        default: {
          u32 number;
          if (op - 48 < 32) number = op - 48;
          else if (op == 80) number = p[1];
          else if (op == 81) number = Half(p + 1);
          else if (op == 82) number = Half(p + 1) << 8 | p[3];
          else if (op == 83) number = Word(p + 1);
          else return false;
          if (!found((first + number) | (chunk << 8 & chunked))) [[unlikely]] return false;
          p = nullptr;
        }
      }
    }
    if (p) continue;
    if (!waiting) return true;
    const Later& next = later[--waiting];
    p = next.code, at = next.node, first = next.first, chunk = next.chunk;
  }
}

// ---- the triangles -----------------------------------------------------------------------------------------------------------------

// The mesh behind a tree (the class 8204B0B8; its part that answers for triangles, 8204B098, is at +16): +20.. what the triangles
// have in common, +24 how many of a number's high bits say which part, +112 the part when there is one (+84), else a list at +80, 64
// bytes each. A part: +0 the collision filter's numbers (+1 one byte each or two, +2 their size, +4 which one by triangle, +8 step,
// +12 where), +20 the corners (+24 step), +32 a vector for the triangle, +48 the corners' numbers (+52 step, +56 two bytes each or
// four, +57 every other triangle turned), +60 the first triangle's number.
struct Mesh {
  uint8_t* base;
  u32 mesh, which, part_shift;  // which: the bits of a number that say which triangle of its part
  const u8* Raw(u32 ea) const { return ::banjo::hot::Raw(base, ea); }

  // False: not a mesh of the town's class.
  [[gnu::always_inline]] bool Open(uint8_t* b, u32 ea) {
    base = b, mesh = ea;
    if (ea & 15 || Word(Raw(ea)) != 0x8204B0B8u || Word(Raw(ea + 16)) != 0x8204B098u) [[unlikely]] return false;
    const u32 bits = Word(Raw(ea + 24));
    which = u32(uint64_t(0xFFFFFFFFu) >> (bits & 63)), part_shift = (32 - bits) & 63;
    return true;
  }
  [[gnu::always_inline]] u32 Part(u32 number) const {
    if (Word(Raw(mesh + 84)) == 1) [[likely]] return mesh + 112;
    return Word(Raw(mesh + 80)) + (u32(uint64_t(number & 0x7FFFFFFFu) >> part_shift) << 6);
  }
  // Where it says which of the filter's numbers a triangle has, 0: it has none.
  [[gnu::always_inline]] u32 Kind(u32 part, u32 number) const {
    const u8* const p = Raw(part);
    const u32 kinds = Word(p + 4);
    return kinds ? kinds + Half(p + 8) * (number & which) : 0;
  }
  // A triangle's number for the filter (sub_829FEC50, sub_829FED90).
  [[gnu::always_inline]] u32 Filter(u32 part, u32 number) const {
    const u8* const p = Raw(part);
    if (!Word(p + 4)) return 0;
    const u8* const kind = Raw(Kind(part, number));
    const u32 at = Word(p + 12) + u32(int32_t(int16_t(Half(p + 2)))) * (p[1] == 1 ? *kind : Half(kind));
    return at ? Word(Raw(at)) : 0;
  }
  [[gnu::always_inline]] u32 Indices(u32 part, u32 number) const {
    const u8* const p = Raw(part);
    return Word(p + 48) + Word(p + 52) * (number & which);
  }
  // Where a triangle's corners are.
  [[gnu::always_inline]] void Corners(u32 part, u32 number, u32 (&corner)[3]) const {
    const u8* const p = Raw(part);
    const u32 step = Word(p + 52);
    const u32 numbers = Indices(part, number);
    const u8* const n = Raw(numbers);
    u32 a, b, c;
    if ((step & (step - 1)) != 0 && p[56] == 1) [[likely]] {
      a = Half(n), b = Half(n + 2), c = Half(n + 4);
    } else {
      const int turned = int16_t(int8_t(p[57]) & (number & which));
      const u32 second = u32(int32_t(int16_t(turned + 1))), third = u32(int32_t(int16_t((turned ^ 1) + 1)));
      if (p[56] == 1) a = Half(n), b = Half(Raw(numbers + second * 2)), c = Half(Raw(numbers + third * 2));
      else a = Word(n), b = Word(Raw(numbers + second * 4)), c = Word(Raw(numbers + third * 4));
    }
    const u32 corners = Word(p + 20), apart = Word(p + 24);
    corner[0] = (corners + apart * a) & ~15u, corner[1] = (corners + apart * b) & ~15u, corner[2] = (corners + apart * c) & ~15u;
  }
  // sub_82A00180: the triangle as a shape of its own, in 96 bytes at `to` (its +4, a halfword, and +24 to +31 are left as they are).
  [[gnu::always_inline]] void Triangle(u32 part, u32 number, u8* to) const {
    const u8 *const p = Raw(part), *const m = Raw(mesh);
    u32 corner[3];
    Corners(part, number, corner);
    u32 material = 0;
    if (Word(m + 100) != 0) [[unlikely]] material = Half(Raw(Word(m + 96) + ((Word(p + 60) + (number & which)) << 1)));
    const V size = Get(m + 32), extrusion = Get(p + 32);
    Put(to + 32, Mul(Get(Raw(corner[0])), size));
    Put(to + 48, Mul(Get(Raw(corner[1])), size));
    Put(to + 64, Mul(Get(Raw(corner[2])), size));
    Put(to + 80, extrusion);
    SetWord(to, 0x8204B014u);
    to[6] = 0, to[7] = 1;
    SetWord(to + 8, 0);
    SetWord(to + 12, 5);
    const u32 radius = Word(m + 176);
    SetWord(to + 16, rex::ppc::QuietSingleBits(radius));
    SetWord(to + 20, material << 16 | u32(m[108]) << 8 | (Dot(extrusion, extrusion) > 0.0f ? 1 : 0));
  }
};

// sub_821AC708: may a body with the filter number `one` touch one with `two`? filter: +436 the table of kinds, +492 that of the parts
// of one body.
[[gnu::always_inline]] inline bool Meets(uint8_t* base, const u8* filter, u32 one, u32 two) {
  if (!one || !two) return true;
  if (one >> 16 == two >> 16) {
    if (!(Word(::banjo::hot::Raw(base, Word(filter + 492) + (one >> 4 & 0x3C))) >> (two >> 6 & 15) & 1)) return false;
  } else if (const u32 group = one >> 10 & 63; group && group == (two >> 10 & 63)) {
    return false;
  }
  const u8* const row = ::banjo::hot::Raw(base, Word(filter + 436) + (one << 3 & 0x1F8));
  return Word(two & 32 ? row : row + 4) >> (two & 31) & 1;
}

// The timers of the game's own profiler, which this thread writes marks for when it has room for them: never seen on.
[[gnu::always_inline]] inline bool TimersOn(PPCContext& __restrict ctx, uint8_t* base) {
  const u8* const t = ::banjo::hot::Raw(base, Word(::banjo::hot::Raw(base, Word(::banjo::hot::Raw(base, ctx.r13.u32)) + 12)));
  return Word(t + 4) < Word(t + 12);
}

// ---- the cast ----------------------------------------------------------------------------------------------------------------------

// Zero, or from 2^-60 to 2^64, either sign. Scalar steps on such numbers come out alike in both modes: none is read as a zero, and a
// sum or a difference of two of them is a zero only when it is one (each is a multiple of 2^-84).
[[gnu::always_inline]] inline bool Plain(u32 bits) {
  const u32 size = bits & 0x7FFFFFFFu;
  return size - 0x21800000u < 0x5F800000u - 0x21800000u || size == 0;
}
[[gnu::always_inline]] inline bool Plain(float x) { return Plain(std::bit_cast<u32>(x)); }
// Not a number that one mode reads as a zero (all that a comparison with a plain one asks for).
[[gnu::always_inline]] inline bool Seen(u32 bits) { return (bits << 1) - 1 >= 0x00FFFFFFu; }

// The scalar steps of a cast, in single precision: kNo: no contact on this path, kLook: look again from `at` (how far along the path
// it is, 0 to 1), kTell: the contact is at `at`. One product may be too small for a normal number (Further's n.at * fall): then it is
// under half the last place of n.left, or n.left is 0 and it is not over `fall` either way.
enum Way : int { kNo, kLook, kTell };
struct Scalars {
  float apart, along, at;       // the distance, the path along the contact's normal, where on the path
  float steep, enough, best;    // the input's: how steep a path has to be, how near is near enough; the best contact's place so far
};
[[gnu::always_inline]] inline Way First(const Scalars& n, float& at) {
  const float after = n.apart + n.along;
  if (after > 0.0f) return kNo;  // the whole path does not reach the surface's plane
  if (!(n.steep + n.along < 0.0f)) return kNo;
  const bool close = !(n.apart > n.enough);
  if (close && !(n.apart > 0.0f)) {
    at = 0.0f;
    return kTell;
  }
  at = n.apart / (n.apart - after);
  if (!close) return kLook;
  return at > n.best ? kNo : kTell;
}
[[gnu::always_inline]] inline Way Further(const Scalars& n, float& at) {
  if (!(n.along < 0.0f)) return kNo;  // along the surface, or away from it
  const float fall = -n.along;
  if (n.apart + n.at * fall > fall) return kNo;  // not on this path
  const float next = n.apart / fall + n.at;
  if (next > n.best) return kNo;  // another one is nearer
  at = next;
  return n.apart > n.enough ? kLook : kTell;
}
// The same in the scalar unit's mode, for numbers that are not plain. Everything goes through memory: the compiler does not know that
// the mode matters to what it moves about.
template <bool kFirst>
[[gnu::noinline, gnu::cold]] inline Way Odd(PPCContext& __restrict ctx, const Scalars& n, float& at) {
  AC1_PHYSICS_WAY(kFirst ? 1 : 2);
  volatile int way;
  ctx.fpscr.disableFlushMode();
  __asm__ volatile("" : : : "memory");
  way = kFirst ? First(n, at) : Further(n, at);
  __asm__ volatile("" : : : "memory");
  ctx.fpscr.enableFlushMode();
  __asm__ volatile("" : : : "memory");
  return Way(way);
}

// The input of a cast: +0 the table of the functions for each two kinds of shape, +4 how near is near, +32 the path, +48 how steeply it
// has to go towards the surface, +52 its length, +56 its limits (+0 near enough, +4 how many steps).
[[gnu::always_inline]] inline bool Castable(uint8_t* base, const u8* input) {
  return Plain(Word(input + 4)) && Plain(Word(input + 48)) && Plain(Word(input + 52)) &&
         Plain(Word(::banjo::hot::Raw(base, Word(input + 56))));
}

// sub_82A2ED48, from its caller's stack pointer r1: body a goes along the input's path towards body b. keeper gets the contact with
// how far along the path it is, early (or 0) one that is there at the start. The input is Castable.
template <class C, class S>
inline void Cast(PPCContext& __restrict ctx, uint8_t* base, [[maybe_unused]] S& s, uint64_t r1, u32 a, u32 b, u32 in, u32 keeper,
                 u32 early) {
  const auto raw = [base](u32 ea) { return ::banjo::hot::Raw(base, ea); };
  constexpr u32 kFar = 0x7F7FFFEEu;  // the game's distance before there is one
  const u32 f = u32(r1) - 576;
  u8* const frame = raw(f);
  const u8* const input = raw(in);
  const u32 table = Word(input), limits = Word(input + 56);
  const u32 kinds = ((Word(raw(Word(raw(a)) + 12)) + 13) << 5) + Word(raw(Word(raw(b)) + 12));
  const u32 nearest = Word(raw(table + *raw(table + kinds) * 20u + 2472));  // the function for the nearest points of the two
  const auto clear = [&](u32 at) {  // who keeps the nearest contact of one question
    SetWord(frame + at, 0x8204E20Cu);
    SetWord(frame + at + 4, kFar);
    frame[at + 8] = 0;
    SetWord(frame + at + 44, kFar);
  };
  const auto ask = [&](u32 body, u32 at) {
    ctx.r3.u64 = body, ctx.r4.u64 = b, ctx.r5.u64 = f + 256, ctx.r6.u64 = f + at;
    if (nearest == 0x82A0E8E8u) [[likely]] {
      C::sub_82A0E8E8(ctx, base, s);
    } else {
      REX_CALL_INDIRECT_FUNC(nearest);
    }
  };
  const auto tell = [&](u32 whom) {
    ctx.r3.u64 = whom, ctx.r4.u64 = f + 96;
    const u32 add = Word(raw(Word(raw(whom)) + 4));
    if (add == 0x8226F8E0u) [[likely]] {
      C::sub_8226F8E0(ctx, base, s);
    } else {
      REX_CALL_INDIRECT_FUNC(add);
    }
  };

  ctx.r1.u64 = r1 - 576;
  clear(160);
  std::memcpy(frame + 256, input, 20);
  SetWord(frame + 260, std::bit_cast<u32>(Single(input + 52) + Single(input + 4)));
  if (nearest != 0x82A0E8E8u) [[unlikely]] ctx.fpscr.disableFlushMode();  // as the game calls it (the capsule's sets its own first)
  ask(a, 160);
  while (frame[168]) {  // something within the path's length (left by `break`, never run twice)
    Put(frame + 96, Get(frame + 176));
    Put(frame + 112, Get(frame + 192));
    SetWord(frame + 128, a);
    SetWord(frame + 132, b);
    if (early && rex::ppc::SingleToDoubleAnyMode(Word(frame + 164)) < double(Single(input + 4))) tell(early);  // +4: as at +44
    ctx.fpscr.enableFlushMode();
    __asm__ volatile("" : : : "memory");
    const V path = Get(raw((in + 32) & ~15u)), normal = Get(frame + 192);
    u32 best = Word(raw(keeper + 4));
    Scalars n{Lane<3>(normal), Dot(normal, path), 0.0f, Single(input + 48), Single(raw(limits)), std::bit_cast<float>(best)};
    Way way = Plain(n.apart) && Plain(n.along) && Seen(best) ? First(n, n.at) : Odd<true>(ctx, n, n.at);
    if (way == kNo) break;
    SetWord(frame + 124, std::bit_cast<u32>(n.at));
    if (way == kLook) {
      // The body on its way: the same shape at a place of its own (of which the capsule's function reads the first 64 bytes).
      const u8* const place = raw(Word(raw(a + 8)));
      for (u32 k = 0; k < (nearest == 0x82A0E8E8u ? 64u : 192u); k += 16) Copy(frame + 288 + k, place + k);
      SetWord(frame + 208, 0x8204E20Cu);
      std::memcpy(frame + 144, raw(a), 8);
      SetWord(frame + 152, f + 288);
      SetWord(frame + 156, a);
      int32_t steps = int32_t(Word(raw(limits + 4)));
      if (steps < 1) [[unlikely]] ctx.fpscr.disableFlushMode();
      for (; way == kLook && steps > 0; --steps) {
        Put(frame + 336, MulAdd<0>(path, All(n.at), Get(raw((Word(raw(a + 8)) + 48) & ~15u))));
        frame[216] = 0;
        SetWord(frame + 212, kFar);
        SetWord(frame + 252, kFar);
        ask(f + 144, 208);
        if (!frame[216]) {
          way = kNo;
          break;
        }
        ctx.fpscr.enableFlushMode();
        __asm__ volatile("" : : : "memory");
        const V turned = Get(frame + 240);
        best = Word(raw(keeper + 4));
        n.apart = Lane<3>(turned), n.along = Dot(turned, path), n.best = std::bit_cast<float>(best);
        way = Plain(n.apart) && Plain(n.along) && Plain(n.at) && Seen(best) ? Further(n, n.at) : Odd<false>(ctx, n, n.at);
        if (way == kNo) break;
        Put(frame + 112, SetLane<3>(turned, n.at));
        Put(frame + 96, Get(frame + 224));
      }
      if (way == kNo) break;
    }
    tell(keeper);
    break;
  }
  ctx.r1.u64 = r1;
}

// ---- a mesh ------------------------------------------------------------------------------------------------------------------------

constexpr u32 kWalkerReady = 0x82CABFE9u;  // a byte that the tree walker's first call sets: until then it is the game's

// sub_82A01780: a mesh's shape, a box (+0 its low corner, +16 the high one), and the array for the triangles' numbers (+0 where, +4
// how many, +8 room for how many).
[[gnu::always_inline]] inline bool Numbers(PPCContext& __restrict ctx, uint8_t* base) {
  const auto raw = [base](u32 ea) { return ::banjo::hot::Raw(base, ea); };
  const u32 low = ctx.r4.u32 & ~15u, array = ctx.r5.u32;
  const u8* const info = raw(Word(raw(ctx.r3.u32 + 24)));
  Box box;
  if (!*raw(kWalkerReady) || !Cells(info, Get(raw(low)), Get(raw(low + 16)), box)) [[unlikely]] return false;
  const u32 had = Word(raw(array + 4)), room = Word(raw(array + 8)) & 0x3FFFFFFFu;
  if (had > room) [[unlikely]] return false;
  const u32 to = Word(raw(array)) + had * 4;
  u8* const numbers = raw(to);
  u32 count = 0;
  const bool done = Walk(raw(Word(info + 32)), box, [&](u32 number) {
    if (count == room - had) [[unlikely]] return false;
    SetWord(numbers + 4 * count++, number);  // where the game's code puts the same number if this is declined later
    return true;
  });
  if (!done) [[unlikely]] return false;
  if (count) {
    SetWord(raw(array + 4), had + count);
    ::banjo::hot::Card(base, to, count * 4);
    ::banjo::hot::Card(base, array + 4, 4);
  }
  ctx.fpscr.disableFlushMode();
  return true;
}

// sub_82A1E5A8 (kPath) and sub_82A1E820: body a against the mesh of body b. A body: +0 its shape, +4 its number in the shape around
// it (or -1), +8 its place (four columns of 16 bytes), +12 the body around it (or 0), +28 of the outermost one its filter number. A
// capsule: +16 its radius, +32 and +48 its ends.
template <bool kPath, class C, class S>
inline bool Against(PPCContext& __restrict ctx, uint8_t* base, [[maybe_unused]] S& s) {
  constexpr u32 kFrame = kPath ? 1280 : 1344, kTriangle = kPath ? 672 : 736;
  const auto raw = [base](u32 ea) { return ::banjo::hot::Raw(base, ea); };
  const uint64_t r1 = ctx.r1.u64;
  const u32 f = u32(r1) - kFrame;
  const u32 a = ctx.r3.u32, b = ctx.r4.u32, in = ctx.r5.u32, keeper = ctx.r6.u32, early = ctx.r7.u32;
  const u32 mesh_shape = Word(raw(b)), place_b = Word(raw(b + 8));
  if (Word(raw(mesh_shape)) != 0x8204B140u) [[unlikely]] return false;
  const u8* const info = raw(Word(raw(mesh_shape + 24)));
  const u8* const tree = raw(Word(info + 32));
  __builtin_prefetch(tree);
  const u32 shape = Word(raw(a)), place_a = Word(raw(a + 8));
  const u8 *const input = raw(in), *const own = raw(shape);
  if (((u32(r1) | place_a | place_b) & 15) || !*raw(kWalkerReady) || TimersOn(ctx, base)) [[unlikely]] return false;
  if constexpr (kPath)
    if ((shape & 15) || Word(own) != 0x8204B204u || !Plain(Word(own + 16)) || !Castable(base, input)) [[unlikely]] return false;

  ctx.fpscr.enableFlushMode();
  __asm__ volatile("" : : : "memory");  // nothing below is worked out before the mode is set
  const u8 *const pa = raw(place_a), *const pb = raw(place_b);
  const Turned turned = Turn(Get(pb), Get(pb + 16), Get(pb + 32));
  const V x = Into(turned, Get(pa)), y = Into(turned, Get(pa + 16)), z = Into(turned, Get(pa + 32));
  const V at = Into(turned, Sub(Get(pa + 48), Get(pb + 48)));
  V low, high;
  if constexpr (kPath) {
    const auto placed = [&](V p) { return Add(MulAdd<2>(z, p, MulAdd<1>(y, p, Mul<0>(x, p))), at); };
    const V one = placed(Get(own + 32)), two = placed(Get(own + 48)), zero = simde_mm_setzero_ps();
    const V path = Into(turned, Get(raw((in + 32) & ~15u))), radius = All(Single(own + 16) + Single(input + 4));
    low = Add(Sub(Lower(one, two), radius), Lower(path, zero));
    high = Add(Add(Higher(one, two), radius), Higher(path, zero));
  } else {
    if (!Finite(x, y, z) || !Finite(at, at, at)) [[unlikely]] return false;
    u8* const frame = raw(f);
    Put(frame + 144, x), Put(frame + 160, y), Put(frame + 176, z), Put(frame + 192, at);
    const auto r3 = ctx.r3, r4 = ctx.r4, r5 = ctx.r5, r6 = ctx.r6;
    ctx.r1.u64 = r1 - kFrame;
    ctx.r3.u64 = shape, ctx.r4.u64 = f + 144, ctx.r6.u64 = f + 112;
    ctx.f1.f64 = rex::ppc::SingleToDoubleAnyMode(Word(input + 4));
    const u32 around = Word(raw(Word(own) + 24));  // the shape's own box: writes the frame and nothing else
    REX_CALL_INDIRECT_FUNC(around);
    ctx.r1.u64 = r1, ctx.r3 = r3, ctx.r4 = r4, ctx.r5 = r5, ctx.r6 = r6;  // as they came, should this be declined below
    low = Get(frame + 112), high = Get(frame + 128);
  }
  Box box;
  u32 numbers[128], count = 0, all = 0;  // as many as the game's array takes before it asks for memory
  const auto keep = [&](u32 number) {
    if (count == 128) [[unlikely]] return false;
    all |= number;
    numbers[count++] = number;
    return true;
  };
  if (!Cells(info, low, high, box) || !Walk(tree, box, keep)) [[unlikely]] return false;
  if (!count) {
    ctx.fpscr.disableFlushMode();
    return true;
  }

  Mesh mesh;
  const u8* const filter = raw(Word(input + 8));
  if (!mesh.Open(base, Word(raw(mesh_shape + 20))) || all >> 31 || Word(filter) != 0x82087F30u || Word(raw(a + 4)) != ~0u) [[unlikely]]
    return false;
  // The function for a and a triangle (kind 5): the same for all of them.
  const u32 table = Word(input);
  const u32 function = Word(raw(table + *raw(table + ((Word(own + 12) + 13) << 5) + 5) * 20u + (kPath ? 2476 : 2472)));
  if (kPath && function != 0x82A2ED48u) [[unlikely]] return false;
  u32 outermost = a;
  while (const u32 around = Word(raw(outermost + 12))) outermost = around;

  // The triangles lie anywhere in the mesh's lists: asked for together.
  for (u32 k = 0; k < count; ++k) {
    const u32 part = mesh.Part(numbers[k]);
    __builtin_prefetch(raw(mesh.Indices(part, numbers[k])));
    __builtin_prefetch(raw(mesh.Kind(part, numbers[k])));
  }
  if (count > 1) {
    for (u32 k = 0; k < count; ++k) {
      u32 corner[3];
      mesh.Corners(mesh.Part(numbers[k]), numbers[k], corner);
      for (const u32 c : corner) __builtin_prefetch(raw(c));
    }
  }
  u8* const child = raw(f + 96);
  SetWord(child + 8, place_b);
  SetWord(child + 12, b);
  bool any = false;
  for (u32 k = 0; k < count; ++k) {
    const u32 number = numbers[k], part = mesh.Part(number);
    if (!Meets(base, filter, Word(raw(outermost + 28)), mesh.Filter(part, number))) continue;
    any = true;
    ctx.fpscr.enableFlushMode();
    __asm__ volatile("" : : : "memory");
    mesh.Triangle(part, number, raw(f + kTriangle));
    SetWord(child, f + kTriangle);
    SetWord(child + 4, number);
    if constexpr (kPath) {
      Cast<C>(ctx, base, s, r1 - kFrame, a, f + 96, in, keeper, early);
    } else {
      ctx.r1.u64 = r1 - kFrame;
      ctx.r3.u64 = a, ctx.r4.u64 = f + 96, ctx.r5.u64 = in, ctx.r6.u64 = keeper;
      REX_CALL_INDIRECT_FUNC(function);
    }
  }
  if (!any) ctx.fpscr.disableFlushMode();
  ctx.r1.u64 = r1;
  return true;
}

}  // namespace physics

namespace n_82A01780 {

template <class S>
[[gnu::always_inline]] inline bool Native(PPCContext& __restrict ctx, uint8_t* base, [[maybe_unused]] S& s) {
  if constexpr (std::is_same_v<std::remove_cv_t<S>, ::banjo::hot::Logged>) return false;  // inexact: the frames are not written
  if (!On(kPhysics)) [[unlikely]] return false;
  return physics::Numbers(ctx, base);
}

}  // namespace n_82A01780

namespace n_82A2ED48 {

template <class C, class S>
[[gnu::always_inline]] inline bool Native(PPCContext& __restrict ctx, uint8_t* base, [[maybe_unused]] S& s) {
  if constexpr (std::is_same_v<std::remove_cv_t<S>, ::banjo::hot::Logged>) return false;
  if (!On(kPhysics)) [[unlikely]] return false;
  if ((ctx.r1.u32 & 15) || !physics::Castable(base, ::banjo::hot::Raw(base, ctx.r5.u32))) [[unlikely]] return false;
  physics::Cast<C>(ctx, base, s, ctx.r1.u64, ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r6.u32, ctx.r7.u32);
  return true;
}

}  // namespace n_82A2ED48

namespace n_82A1E5A8 {

template <class C, class S>
[[gnu::always_inline]] inline bool Native(PPCContext& __restrict ctx, uint8_t* base, [[maybe_unused]] S& s) {
  if constexpr (std::is_same_v<std::remove_cv_t<S>, ::banjo::hot::Logged>) return false;
  if (!On(kPhysics)) [[unlikely]] return false;
  return physics::Against<true, C>(ctx, base, s);
}

}  // namespace n_82A1E5A8

namespace n_82A1E820 {

template <class S>
[[gnu::always_inline]] inline bool Native(PPCContext& __restrict ctx, uint8_t* base, [[maybe_unused]] S& s) {
  if constexpr (std::is_same_v<std::remove_cv_t<S>, ::banjo::hot::Logged>) return false;
  if (!On(kPhysics)) [[unlikely]] return false;
  return physics::Against<false, void>(ctx, base, s);
}

}  // namespace n_82A1E820
#undef AC1_PHYSICS_WAY

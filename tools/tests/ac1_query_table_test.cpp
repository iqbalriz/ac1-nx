// ac1-nx (2026-12-26): app/src/renut_engine/gpu/d3d/ac1_query_table.h against the map it stands in for: the same pairs wherever a pair
// is young enough to answer; and readers on other threads never get words of two different pairs.
// Build: clang++ -std=c++20 -O2 -I app/src tools/tests/ac1_query_table_test.cpp -o qtt && ./qtt  (exit 0: all pass)
#include <cstdio>
#include <memory>
#include <random>
#include <thread>
#include <unordered_map>
#include <vector>

#include "renut_engine/gpu/d3d/ac1_query_table.h"

using namespace renut::gpu::native;
constexpr uint32_t kAge = 4;
using Table = QueryTable<13, kAge>;

int main() {
  int bad = 0;
  std::mt19937 rng(7);
  {
    auto table = std::make_unique<Table>();
    std::unordered_map<uint32_t, QueryPairs> map;
    std::vector<uint32_t> objects(40000);  // of a whole session; some 1,500 at a time
    for (uint32_t &o : objects) o = 0x40000000u + (rng() % 0x07000000u & ~15u);
    uint32_t serial = 0xFFFF0000u, lost = 0, asked = 0, known = 0;  // (the serials' low word goes round on the way)
    for (uint32_t frame = 1; frame < 3000; ++frame) {
      const uint32_t from = frame * 13 % (objects.size() - 1500);
      std::unordered_map<uint32_t, bool> none;
      for (uint32_t k = 0; k < 1500; ++k) {
        const uint32_t o = objects[from + k];
        if (rng() % 8 == 0) continue;
        const uint32_t begin = serial, end = serial += rng() % 3;
        QueryPairs &q = map[o];
        q.pairs[2] = q.pairs[1], q.pairs[1] = q.pairs[0], q.pairs[0] = {begin, end, frame}, q.count = std::min(q.count + 1, 3u);
        if (!table->Add(o, begin, end, frame)) ++lost, none[o] = true, map.erase(o);
      }
      for (uint32_t k = 0; k < 1500; ++k) {
        const uint32_t o = objects[(from + k * 2) % objects.size()];
        const QueryPairs got = table->Find(o), want = map.count(o) ? map[o] : QueryPairs{};
        ++asked;
        // As the answer reads them: the newest first, up to the first that is too old.
        for (uint32_t i = 0; i < 3; ++i) {
          const bool a = i < got.count && frame - got.pairs[i].frame <= kAge, b = i < want.count && frame - want.pairs[i].frame <= kAge;
          if (a != b || (a && (got.pairs[i].begin != want.pairs[i].begin || got.pairs[i].end != want.pairs[i].end ||
                               got.pairs[i].frame != want.pairs[i].frame))) {
            if (bad++ < 5) std::printf("  frame %u object %08X pair %u: %d, wanted %d\n", frame, o, i, a, b);
            break;
          }
          if (!a) break;
          ++known;
        }
      }
    }
    std::printf("%s as the map: %u questions, %u pairs young enough, %u objects without a place\n", bad ? "FAIL" : "ok  ", asked, known, lost);
    if (lost > 3000 * 1500 / 100000) std::printf("FAIL too many without a place\n"), ++bad;
  }
  {
    auto table = std::make_unique<Table>();
    std::atomic<bool> stop{false};
    std::atomic<uint64_t> torn{0}, read{0};
    std::vector<std::thread> readers;
    for (uint32_t t = 0; t < 4; ++t)
      readers.emplace_back([&, t] {
        std::mt19937 r(t);
        while (!stop.load(std::memory_order_relaxed)) {
          const uint32_t o = 0x40000010u + (r() % 64) * 16;
          const QueryPairs q = table->Find(o);
          for (uint32_t i = 0; i < q.count; ++i)  // each pair is made from one number and the object
            torn += q.pairs[i].end != q.pairs[i].begin * 3 + o || q.pairs[i].frame != q.pairs[i].begin / 64 ||
                    (i && q.pairs[i].begin >= q.pairs[i - 1].begin);
          ++read;
        }
      });
    for (uint32_t n = 1; n < 20000000; ++n) {
      const uint32_t o = 0x40000010u + (rng() % 64) * 16;
      table->Add(o, n, n * 3 + o, n / 64);
    }
    stop = true;
    for (auto &r : readers) r.join();
    std::printf("%s four readers, 20 M pairs written, %llu read, %llu of mixed words\n", torn ? "FAIL" : "ok  ",
                (unsigned long long)read, (unsigned long long)torn);
    bad += torn != 0;
  }
  std::puts(bad ? "ac1_query_table_test: FAILED" : "ac1_query_table_test: OK");
  return bad != 0;
}

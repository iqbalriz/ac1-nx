/* ac1-nx (2026-12-22): reads Assassin's Creed's .forge archives (Ubisoft's "scimitar", version 0x19) without their file
 * table: it finds every compressed block run and unpacks it. A host tool, not shipped; what it writes is game data and
 * stays out of the repository.
 *
 *   ac1_forge scan IN.forge OUT.bin     the unpacked block runs that hold a Xenos shader container (102A11xx), joined
 *                                       and OUT.bin.idx: per run its offset and end in the archive, its start and size in OUT
 *   ac1_forge unpack IN.forge OUT.bin   every unpacked block run, joined
 *   ac1_forge stats IN.forge            the counts only
 *
 * A run, big-endian: the magic 1004FA9957FBAA33, u16 version (1), u8 compression (3: LZX), u16 largest unpacked, u16
 * largest packed (0x8000 each), u16 count, count x {u16 unpacked, u16 packed}, then count x {u32 checksum, data}. A chunk
 * whose two sizes are equal is stored. Else it is one XMemCompress frame: FF, u16 unpacked, u16 packed (a frame shorter
 * than 32 KB) or u16 packed, then the LZX data; each chunk starts a new LZX stream.
 *
 * The game's encoder writes no padding byte after an uncompressed LZX block of odd length, which libmspack's lzxd skips
 * (118 of some 236,000 chunks failed with "bad block type"): build it with a copy of lzxd.c without that skip.
 *
 * Build: M=sdk/thirdparty/libmspack/cabextract/mspack
 *        sed 's/(lzx->block_length & 1))/0)/' $M/lzxd.c > out/tools/lzxd_xmem.c
 *        gcc -O2 -I$M tools/ac1_forge.c out/tools/lzxd_xmem.c -o out/tools/ac1_forge.exe */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "system.h"
#include "lzx.h"

typedef unsigned char u8;
struct mem_file { const u8 *in; size_t in_left; u8 *out; size_t out_left; };
static int m_read(struct mspack_file *h, void *b, int n) {
  struct mem_file *f = (struct mem_file *)h;
  if ((size_t)n > f->in_left) n = (int)f->in_left;
  memcpy(b, f->in, n); f->in += n; f->in_left -= n; return n;
}
static int m_write(struct mspack_file *h, void *b, int n) {
  struct mem_file *f = (struct mem_file *)h;
  if ((size_t)n > f->out_left) return -1;
  memcpy(f->out, b, n); f->out += n; f->out_left -= n; return n;
}
static void m_msg(struct mspack_file *f, const char *s, ...) { (void)f; (void)s; }
static void *m_alloc(struct mspack_system *s, size_t n) { (void)s; return malloc(n); }
static void m_copy(void *s, void *d, size_t n) { memcpy(d, s, n); }
static struct mspack_system g_sys;
static int g_bits = 17;

static unsigned r16(const u8 *p) { return p[0] << 8 | p[1]; }
static int unlzx(const u8 *p, size_t n, u8 *out, size_t raw) {
  size_t head = 2, z;
  if (n < 5) return 1;
  if (p[0] == 0xFF) { if (r16(p + 1) != raw) return 1; z = r16(p + 3); head = 5; } else z = r16(p);
  if (head + z > n) return 1;
  struct mem_file in = {p + head, z, 0, 0}, o = {0, 0, out, raw};
  struct lzxd_stream *s = lzxd_init(&g_sys, (struct mspack_file *)&in, (struct mspack_file *)&o, g_bits, 0, 0x8000, (off_t)raw, 0);
  if (!s) return 1;
  int e = lzxd_decompress(s, (off_t)raw);
  lzxd_free(s);
  return e || o.out_left;
}

int main(int c, char **v) {
  static const u8 magic[8] = {0x10, 0x04, 0xFA, 0x99, 0x57, 0xFB, 0xAA, 0x33};
  if (c < 3) return fprintf(stderr, "usage: ac1_forge scan|unpack|stats IN [OUT] [window bits]\n"), 2;
  if (c > 4) g_bits = atoi(v[4]);
  g_sys.read = m_read; g_sys.write = m_write; g_sys.message = m_msg; g_sys.alloc = m_alloc; g_sys.free = free; g_sys.copy = m_copy;
  FILE *f = fopen(v[2], "rb"), *o = 0;
  if (!f) return perror(v[2]), 1;
  _fseeki64(f, 0, SEEK_END); size_t n = (size_t)_ftelli64(f); rewind(f);
  u8 *b = malloc(n + 16); if (!b || fread(b, 1, n, f) != n) return fprintf(stderr, "read\n"), 1;
  fclose(f);
  const int scan = !strcmp(v[1], "scan"), unpack = !strcmp(v[1], "unpack");
  if (scan || unpack) { if (c < 4 || !(o = fopen(v[3], "wb"))) return fprintf(stderr, "output\n"), 1; }
  FILE *x = 0;
  if (o) { char name[1024]; snprintf(name, sizeof name, "%s.idx", v[3]); x = fopen(name, "w"); }
  size_t written = 0;
  u8 *out = malloc((size_t)65536 * 32768);
  size_t runs = 0, chunks = 0, bad = 0, raw = 0, hits = 0, i = 0;
  while (i + 17 < n) {
    const u8 *q = memchr(b + i, 0x10, n - 17 - i);
    if (!q) break;
    i = (size_t)(q - b);
    if (memcmp(q, magic, 8) || r16(q + 8) != 1 || q[10] != 3) { ++i; continue; }
    unsigned k, cnt = r16(q + 15); size_t p = i + 17 + 4 * (size_t)cnt, w = 0; int ok = p <= n;
    for (k = 0; ok && k < cnt; ++k) {
      unsigned u = r16(q + 17 + 4 * k), z = r16(q + 19 + 4 * k);
      if (p + 4 + z > n) { ok = 0; break; }
      if (u == z) memcpy(out + w, b + p + 4, u);
      else if (unlzx(b + p + 4, z, out + w, u)) { ++bad; memset(out + w, 0, u); fprintf(stderr, "bad chunk at %zx: %u of %u in the run, %u <- %u: %02x %02x %02x %02x %02x %02x\n", p + 4, k, cnt, u, z, b[p+4], b[p+5], b[p+6], b[p+7], b[p+8], b[p+9]); }
      w += u; p += 4 + z; ++chunks;
    }
    if (!ok) { ++bad; ++i; continue; }
    size_t start = i;
    ++runs; raw += w; i = p;
    int hit = 0;
    for (size_t j = 0; !hit && j + 4 <= w; ++j) hit = out[j] == 0x10 && out[j + 1] == 0x2A && out[j + 2] == 0x11 && out[j + 3] < 2;
    hits += hit;
    if (o && (unpack || hit)) { fwrite(out, 1, w, o); if (x) fprintf(x, "%zu %zu %zu %zu\n", start, p, written, w); written += w; }
  }
  if (o) fclose(o);
  if (x) fclose(x);
  printf("%s: %zu runs, %zu chunks, %zu bad, %zu bytes unpacked, %zu runs with 102A11xx\n", v[2], runs, chunks, bad, raw, hits);
  return bad != 0;
}

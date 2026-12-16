/* xmemdec: decompress Xbox XMemCompress (LZX) streams, as in the game's zip entries (method 21).
 * Usage: xmemdec <in> <out> <uncompressed size>   (built from the SDK's libmspack lzxd.c)
 * Stream: per frame [0xFF, u16 BE frame size, u16 BE compressed size] or [u16 BE compressed size]
 * (frame size 0x8000), compressed size 0 ends it. Window 128 KB. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "mspack.h"
#include "lzx.h"

struct memfile { unsigned char *buf; size_t size, pos; };

static struct mspack_file *m_open(struct mspack_system *s, const char *f, int mode) { return NULL; }
static void m_close(struct mspack_file *f) {}
static int m_read(struct mspack_file *f, void *b, int n) {
  struct memfile *m = (struct memfile *)f; size_t left = m->size - m->pos;
  if ((size_t)n > left) n = (int)left; memcpy(b, m->buf + m->pos, n); m->pos += n; return n; }
static int m_write(struct mspack_file *f, void *b, int n) {
  struct memfile *m = (struct memfile *)f; size_t left = m->size - m->pos;
  if ((size_t)n > left) n = (int)left; memcpy(m->buf + m->pos, b, n); m->pos += n; return n; }
static int m_seek(struct mspack_file *f, off_t o, int mode) { return -1; }
static off_t m_tell(struct mspack_file *f) { return (off_t)((struct memfile *)f)->pos; }
static void m_msg(struct mspack_file *f, const char *fmt, ...) {}
static void *m_alloc(struct mspack_system *s, size_t n) { return malloc(n); }
static void m_free(void *p) { free(p); }
static void m_copy(void *s, void *d, size_t n) { memmove(d, s, n); }
static struct mspack_system sys = {m_open, m_close, m_read, m_write, m_seek, m_tell, m_msg, m_alloc, m_free, m_copy, NULL};

int main(int argc, char **argv) {
  if (argc < 4) { fprintf(stderr, "usage: xmemdec in out size\n"); return 2; }
  FILE *fi = fopen(argv[1], "rb"); if (!fi) return 3;
  fseek(fi, 0, SEEK_END); long n = ftell(fi); fseek(fi, 0, SEEK_SET);
  unsigned char *in = malloc(n + 1); fread(in, 1, n, fi); fclose(fi);
  size_t out_size = strtoul(argv[3], NULL, 10);
  unsigned char *joined = malloc(n + 1); size_t j = 0, p = 0;
  while (p + 2 <= (size_t)n) {
    size_t c;
    if (in[p] == 0xFF) { if (p + 5 > (size_t)n) break; c = (in[p + 3] << 8) | in[p + 4]; p += 5; }
    else { c = (in[p] << 8) | in[p + 1]; p += 2; }
    if (!c || p + c > (size_t)n) break;
    memcpy(joined + j, in + p, c); j += c; p += c;
  }
  unsigned char *out = calloc(out_size + 1, 1);
  struct memfile src = {joined, j, 0}, dst = {out, out_size, 0};
  struct lzxd_stream *z = lzxd_init(&sys, (struct mspack_file *)&src, (struct mspack_file *)&dst, 17, 0, 0x8000, (off_t)out_size, 0);
  if (!z) return 4;
  int r = lzxd_decompress(z, (off_t)out_size); lzxd_free(z);
  if (r) { fprintf(stderr, "lzx error %d\n", r); return 5; }
  FILE *fo = fopen(argv[2], "wb"); fwrite(out, 1, out_size, fo); fclose(fo); return 0;
}

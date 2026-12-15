/* Decode a raw LZX stream (Xbox XMemCompress payloads concatenated) with libmspack's lzxd.
   unlzx in.lzx out.bin out_len window_bits */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "mspack.h"
#include "lzx.h"
typedef struct { struct mspack_file base; unsigned char* buf; long size, off; } memfile;
static int mread(struct mspack_file* f, void* b, int n) { memfile* m = (memfile*)f; long r = m->size - m->off; if (r > n) r = n; memcpy(b, m->buf + m->off, r); m->off += r; return (int)r; }
static int mwrite(struct mspack_file* f, void* b, int n) { memfile* m = (memfile*)f; long r = m->size - m->off; if (r > n) r = n; memcpy(m->buf + m->off, b, r); m->off += r; return (int)r; }
static void* malc(struct mspack_system* s, size_t n) { return calloc(n, 1); }
static void mfree(void* p) { free(p); }
static void mcopy(void* s, void* d, size_t n) { memcpy(d, s, n); }
int main(int argc, char** argv) {
  FILE* f = fopen(argv[1], "rb"); fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
  memfile in = {{0}, malloc(n), n, 0}; fread(in.buf, 1, n, f); fclose(f);
  long outlen = atol(argv[3]); int wb = atoi(argv[4]);
  memfile out = {{0}, calloc(outlen, 1), outlen, 0};
  struct mspack_system sys = {0}; sys.read = mread; sys.write = mwrite; sys.alloc = malc; sys.free = mfree; sys.copy = mcopy;
  struct lzxd_stream* s = lzxd_init(&sys, (struct mspack_file*)&in, (struct mspack_file*)&out, wb, 0, 0x8000, outlen, 0);
  if (!s) { printf("init failed\n"); return 1; }
  int r = lzxd_decompress(s, outlen);
  printf("result %d written %ld\n", r, out.off);
  f = fopen(argv[2], "wb"); fwrite(out.buf, 1, out.off, f); fclose(f);
  return r;
}

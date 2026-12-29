#include "pool.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static uint32_t seed = 539;
static uint32_t step(void) {
  seed = seed * 1664525u + 1013904223u;
  return seed;
}
static void check_data(unsigned char *ptr, size_t len, unsigned char pattern) {
  for (size_t i = 0; i < len; i++)
    assert(ptr[i] == pattern);
}
int main(void) {
  Pool *p = pool_create(8193);
  PoolStats initial, current;
  assert(pool_check(p, &initial));
  assert(!pool_alloc(p, 0) && !pool_alloc(p, SIZE_MAX) && !pool_create(1));
  void *a = pool_alloc(p, 200), *b = pool_alloc(p, 256),
       *c = pool_alloc(p, 192);
  assert(a && b && c);
  memset(a, 19, 200);
  pool_free(p, b);
  assert(pool_resize(p, a, 400) == a);
  check_data(a, 200, 19);
  assert(pool_resize(p, a, 0) == NULL);
  pool_free(p, c);
  assert(pool_check(p, &current) && current.largest == initial.largest);
  unsigned char *blocks[44] = {0};
  size_t size[44] = {0};
  for (int n = 0; n < 25000; n++) {
    size_t i = (step() >> 8) % 44;
    size_t amount = (step() >> 9) % 601;
    if (blocks[i] && step() % 3 == 0)
      amount = 0;
    unsigned char *v = pool_resize(p, blocks[i], amount);
    if (!amount) {
      blocks[i] = NULL;
      size[i] = 0;
    } else if (v) {
      assert((uintptr_t)v % _Alignof(max_align_t) == 0);
      check_data(v, size[i] < amount ? size[i] : amount,
                 (unsigned char)(i + 1));
      memset(v, (int)i + 1, amount);
      blocks[i] = v;
      size[i] = amount;
    }
    assert(pool_check(p, NULL));
    for (int j = 0; j < 44; ++j)
      check_data(blocks[j], size[j], (unsigned char)(j + 1));
  }
  for (int j = 0; j < 44; j++)
    pool_free(p, blocks[j]);
  assert(pool_check(p, &current) && current.blocks == 1 &&
         current.largest == initial.largest);
  pool_destroy(p);
  puts("25,000 operations passed. All bytes and heap invariants checked.");
}

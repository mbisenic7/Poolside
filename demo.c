#include "pool.h"
#include <stdio.h>
#include <stdlib.h>
static void show(const char *stage, Pool *pool) {
  PoolStats r;
  if (!pool_check(pool, &r))
    exit(EXIT_FAILURE);
  printf("%-16s %6zu %9zu %9zu %9zu\n", stage, r.blocks, r.used_bytes,
         r.free_bytes, r.largest);
}
int main(void) {
  Pool *p = pool_create(64 * 1024);
  if (!p)
    return EXIT_FAILURE;
  puts("phase            blocks      used      free   largest");
  show("empty", p);
  void *slots[80];
  for (int i = 0; i < 80; ++i) {
    slots[i] = pool_alloc(p, 512);
    if (!slots[i])
      return EXIT_FAILURE;
  }
  show("allocated", p);
  for (int i = 0; i < 80; i += 2)
    pool_free(p, slots[i]);
  show("alternating", p);
  for (int i = 1; i < 80; i += 2)
    pool_free(p, slots[i]);
  show("released", p);
  pool_destroy(p);
}

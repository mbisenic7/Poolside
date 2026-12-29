#ifndef POOLSIDE_H
#define POOLSIDE_H
#include <stdbool.h>
#include <stddef.h>
typedef struct Pool Pool;
typedef struct {
  size_t blocks, free_blocks, free_bytes, largest, used_bytes;
} PoolStats;
// Construction reserves one region. The returned pool is single-threaded.
Pool *pool_create(size_t bytes);
void pool_destroy(Pool *pool);
void *pool_alloc(Pool *pool, size_t bytes);
void pool_free(Pool *pool, void *ptr);
void *pool_resize(Pool *pool, void *ptr, size_t bytes);
bool pool_check(const Pool *pool, PoolStats *out);
#endif

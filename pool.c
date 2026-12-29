#include "pool.h"
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define ALIGN _Alignof(max_align_t)
#define BINS (8 * sizeof(size_t))
typedef union Header Header;
union Header {
  max_align_t alignment;
  struct {
    size_t size, prev_size; // Include the header in both byte counts.
    Header *next, *prev;
    bool available;
  } b;
};
#define MIN_BLOCK (sizeof(Header) + ALIGN)
struct Pool {
  unsigned char *arena;
  size_t bytes;
  Header *heads[BINS];
};

static unsigned bucket(size_t size) {
  unsigned i = 0;
  while (size > 1) {
    size >>= 1;
    i++;
  }
  return i;
}
static size_t needed(size_t n) {
  if (n == 0 || n > SIZE_MAX - sizeof(Header) - (ALIGN - 1))
    return 0;
  return sizeof(Header) + ((n + ALIGN - 1) / ALIGN) * ALIGN;
}
static Header *right(const Pool *p, Header *h) {
  unsigned char *pos = (unsigned char *)h + h->b.size;
  return pos == p->arena + p->bytes ? NULL : (Header *)pos;
}
static void relink(const Pool *p, Header *h) {
  Header *next = right(p, h);
  if (next)
    next->b.prev_size = h->b.size;
}
static void insert(Pool *p, Header *h) {
  unsigned bin = bucket(h->b.size);
  h->b.available = true;
  h->b.prev = NULL;
  h->b.next = p->heads[bin];
  if (h->b.next)
    h->b.next->b.prev = h;
  p->heads[bin] = h;
}
static void detach(Pool *p, Header *h) {
  if (h->b.prev)
    h->b.prev->b.next = h->b.next;
  else
    p->heads[bucket(h->b.size)] = h->b.next;
  if (h->b.next)
    h->b.next->b.prev = h->b.prev;
  h->b.next = h->b.prev = NULL;
  h->b.available = false;
}
static void merge_after(Pool *p, Header *h) {
  Header *next = right(p, h);
  if (next && next->b.available) {
    detach(p, next);
    h->b.size += next->b.size;
    relink(p, h);
  }
}
// Trim an unlisted block. A shrink can create a tail adjacent to a free block.
static void trim(Pool *p, Header *h, size_t size) {
  if (h->b.size - size < MIN_BLOCK)
    return;
  Header *tail = (Header *)((unsigned char *)h + size);
  tail->b.size = h->b.size - size;
  tail->b.prev_size = size;
  h->b.size = size;
  relink(p, tail);
  merge_after(p, tail);
  insert(p, tail);
}
Pool *pool_create(size_t bytes) {
  bytes -= bytes % ALIGN;
  if (bytes < MIN_BLOCK)
    return NULL;
  Pool *p = calloc(1, sizeof *p);
  if (!p)
    return NULL;
  p->arena = malloc(bytes);
  if (!p->arena) {
    free(p);
    return NULL;
  }
  p->bytes = bytes;
  Header *first = (Header *)p->arena;
  first->b.size = bytes;
  first->b.prev_size = 0;
  insert(p, first);
  return p;
}
void pool_destroy(Pool *p) {
  if (p) {
    free(p->arena);
    free(p);
  }
}
void *pool_alloc(Pool *p, size_t bytes) {
  size_t n = needed(bytes);
  if (!n || !p || n > p->bytes)
    return NULL;
  for (size_t i = bucket(n); i < BINS; ++i) {
    for (Header *h = p->heads[i]; h; h = h->b.next) {
      if (h->b.size < n)
        continue;
      detach(p, h);
      trim(p, h, n);
      return (unsigned char *)h + sizeof(Header);
    }
  }
  return NULL;
}
static Header *owner(void *ptr) {
  return (Header *)((unsigned char *)ptr - sizeof(Header));
}
void pool_free(Pool *p, void *ptr) {
  if (!ptr)
    return;
  Header *h = owner(ptr);
  merge_after(p, h);
  if (h->b.prev_size) {
    Header *left = (Header *)((unsigned char *)h - h->b.prev_size);
    if (left->b.available) {
      detach(p, left);
      left->b.size += h->b.size;
      h = left;
      relink(p, h);
    }
  }
  insert(p, h);
}
void *pool_resize(Pool *p, void *ptr, size_t bytes) {
  if (!ptr)
    return pool_alloc(p, bytes);
  if (!bytes) {
    pool_free(p, ptr);
    return NULL;
  }
  size_t n = needed(bytes);
  if (!n || n > p->bytes)
    return NULL;
  Header *h = owner(ptr);
  if (n > h->b.size) {
    Header *next = right(p, h);
    if (!next || !next->b.available || next->b.size < n - h->b.size) {
      void *v = pool_alloc(p, bytes);
      if (!v)
        return NULL;
      memcpy(v, ptr, h->b.size - sizeof(Header));
      pool_free(p, ptr);
      return v;
    }
    merge_after(p, h);
  }
  trim(p, h, n);
  return ptr;
}

// Debug path: verify the physical chain first, then cross-check every bin.
bool pool_check(const Pool *p, PoolStats *out) {
  if (!p)
    return false;
  PoolStats state = {0};
  size_t prev = 0;
  bool was_free = false;
  for (size_t off = 0; off < p->bytes;) {
    if (p->bytes - off < MIN_BLOCK)
      return false;
    const Header *h = (const Header *)(p->arena + off);
    size_t n = h->b.size;
    if (n < MIN_BLOCK || n > p->bytes - off || n % ALIGN ||
        prev != h->b.prev_size)
      return false;
    if (h->b.available) {
      if (was_free)
        return false;
      state.free_blocks++;
      state.free_bytes += n - sizeof(Header);
      if (n - sizeof(Header) > state.largest)
        state.largest = n - sizeof(Header);
    } else
      state.used_bytes += n - sizeof(Header);
    was_free = h->b.available;
    state.blocks++;
    prev = n;
    off += n;
  }
  size_t listed = 0;
  for (size_t i = 0; i < BINS; i++) {
    const Header *last = NULL;
    for (const Header *h = p->heads[i]; h; h = h->b.next) {
      if (++listed > state.free_blocks)
        return false;
      // Compare addresses to real boundaries before following free-list links.
      size_t pos = 0;
      while (pos < p->bytes && p->arena + pos != (const unsigned char *)h)
        pos += ((const Header *)(p->arena + pos))->b.size;
      if (pos == p->bytes || !h->b.available || h->b.prev != last ||
          bucket(h->b.size) != i)
        return false;
      last = h;
    }
  }
  if (listed != state.free_blocks)
    return false;
  if (out)
    *out = state;
  return true;
}

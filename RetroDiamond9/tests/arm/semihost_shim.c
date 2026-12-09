/* RETRO DIAMOND 9 - allocator shim for running the test suite as a bare-metal
 * ARM926EJ-S program under qemu-arm (make test-arm).
 *
 * The Ndless SDK's newlib is built without malloc because on the calculator
 * Ndless routes malloc/free to the TI-Nspire OS. For the emulator run we give
 * newlib a simple first-fit allocator over a static arena instead. Only used
 * by the test-arm target; never linked into the .tns. */
#include <stddef.h>
#include <string.h>
#include <stdint.h>

struct _reent;

#define ARENA_SIZE (24u * 1024u * 1024u)
static unsigned char s_arena[ARENA_SIZE] __attribute__((aligned(8)));
static size_t s_top = 0;

typedef struct Block {
    size_t size;      /* payload size */
    size_t free;
} Block;

static Block *s_freeList[64];
static int s_freeCount = 0;

static void *alloc_raw(size_t n) {
    n = (n + 7u) & ~(size_t)7u;
    for (int i = 0; i < s_freeCount; i++) {
        Block *b = s_freeList[i];
        if (b->size >= n) {
            s_freeList[i] = s_freeList[--s_freeCount];
            b->free = 0;
            return b + 1;
        }
    }
    if (s_top + sizeof(Block) + n > ARENA_SIZE) return 0;
    Block *b = (Block *)(s_arena + s_top);
    s_top += sizeof(Block) + n;
    b->size = n;
    b->free = 0;
    return b + 1;
}

static void free_raw(void *p) {
    if (!p) return;
    Block *b = (Block *)p - 1;
    b->free = 1;
    if (s_freeCount < 64) s_freeList[s_freeCount++] = b;
}

void *_malloc_r(struct _reent *r, size_t n) { (void)r; return alloc_raw(n); }
void _free_r(struct _reent *r, void *p) { (void)r; free_raw(p); }
void *_calloc_r(struct _reent *r, size_t a, size_t b) {
    (void)r;
    void *p = alloc_raw(a * b);
    if (p) memset(p, 0, a * b);
    return p;
}
void *_realloc_r(struct _reent *r, void *p, size_t n) {
    (void)r;
    if (!p) return alloc_raw(n);
    Block *b = (Block *)p - 1;
    if (b->size >= n) return p;
    void *q = alloc_raw(n);
    if (q) {
        memcpy(q, p, b->size);
        free_raw(p);
    }
    return q;
}
void *malloc(size_t n) { return alloc_raw(n); }
void free(void *p) { free_raw(p); }
void *calloc(size_t a, size_t b) { return _calloc_r(0, a, b); }
void *realloc(void *p, size_t n) { return _realloc_r(0, p, n); }

extern void _exit(int);
void abort(void) { _exit(134); }

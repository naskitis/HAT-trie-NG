/*
 * Project: HAT-trie NG
 * Version: 1.0
 * File:    art_inmem.c
 *
 * Copyright (C) 2026 Dr. Nikolas Askitis
 *
 * E-mail:  askitisn@gmail.com
 * GitHub:  https://github.com/naskitis/HAT-trie-NG
 * Website: www.naskitis.com
 *
 * This file is part of HAT-trie NG.
 *
 * HAT-trie NG is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published
 * by the Free Software Foundation, version 3 of the License only.
 *
 * HAT-trie NG is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with HAT-trie NG. If not, see <https://www.gnu.org/licenses/>.
 *
 * Commercial licensing is available for organisations requiring
 * alternative licensing arrangements, including proprietary
 * integration, closed-source modifications and commercial distribution
 * without the obligations of the GPL.
 *
 * Custom development, specialised data-structure variants,
 * performance optimisation and technical consulting may also
 * be available.
 *
 * For commercial licensing and consulting enquiries, please contact:
 * askitisn@gmail.com
 */

/*
 * Adaptive Radix Tree for NULL-terminated byte strings + CLI benchmark
 * (streaming variant: input files are read in chunks, never loaded whole).
 *
 * Build:  gcc -O3 -march=native -std=gnu11 -Wall -Wextra -o art_inmem art_inmem.c
 *          add -DART_USE_MALLOC to use calloc/malloc/free instead of the arena
 * Run:    ./art_inmem words.txt                (insert + search the same file)
 *         ./art_inmem insert.txt search.txt    (insert one file, search another)
 *
 * Design
 *  - Keys are the string bytes plus the terminating NULL, so no key is ever a
 *    prefix of another key. Strings must not contain embedded NULLs.
 *  - Node4 / Node16 / Node48 / Node256, sorted children in Node4/16
 *    (SSE2 lookup in Node16 when available).
 *  - Path compression with 8 inline prefix bytes per node. Longer prefixes are
 *    handled "optimistically": lookups skip the bytes beyond the inline part and
 *    the full key is verified at the leaf; inserts verify against any leaf below.
 *  - Lazy expansion: leaves store the whole key inline (tagged pointers, bit 0).
 *  - Bump-pointer arena (mmap chunks) for nodes and leaves, free lists for nodes
 *    that were outgrown. No per-allocation malloc overhead.
 *  - Benchmark: same harness as hat_trie_ng_main_streaming.c. Each phase streams the file in
 *    1 MiB chunks of complete lines ('\n' becomes NULL, untimed); the timer covers only the
 *    walk over the words of each chunk (strlen + art_insert / art_get) and is read twice per
 *    chunk. The read buffer is freed before memory is reported. Every line is a string,
 *    including empty ones. No '\r' handling, no key-length check (a line must be shorter than
 *    STREAM_CHUNK_BYTES), and a NULL byte inside a line splits it into two words.
 */

#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>
#if defined(__SSE2__)
#include <emmintrin.h>
#endif

#if defined(__GLIBC__)
  #include <malloc.h>
  #define release_free_memory() malloc_trim(0)
#elif defined(__APPLE__)
  #include <malloc/malloc.h>
  #define release_free_memory() ((void)malloc_zone_pressure_relief(NULL, 0))
#else
  #define release_free_memory() ((void)0)
#endif

/* ========================================================================= */
/* ART                                                                       */
/* ========================================================================= */

#define ART_INLINE_PREFIX 8
#define ART_CHUNK_SIZE    (64UL << 20)

#define MIN(a, b) ((a) < (b) ? (a) : (b))

enum { ART_N4, ART_N16, ART_N48, ART_N256, ART_NTYPES };

typedef struct {
    uint8_t  type;
    uint8_t  pad;
    uint16_t num_children;
    uint32_t prefix_len;                 /* full compressed-path length */
    uint8_t  prefix[ART_INLINE_PREFIX];  /* first min(prefix_len, 8) bytes */
} art_node;                              /* 16 bytes */

typedef struct { art_node n; uint8_t keys[4];   uintptr_t children[4];   } art_node4;
typedef struct { art_node n; uint8_t keys[16];  uintptr_t children[16];  } art_node16;
typedef struct { art_node n; uint8_t index[256]; uintptr_t children[48]; } art_node48; /* index: slot+1, 0 = empty */
typedef struct { art_node n; uintptr_t children[256]; } art_node256;

typedef struct {
    void    *value;
    uint32_t len;
    char     key[];                      /* len bytes + NUL */
} art_leaf;

typedef struct art_chunk { struct art_chunk *next; size_t size; } art_chunk;

typedef struct {
    uintptr_t  root;
    char      *cur, *end;
    art_chunk *chunks;
    void      *freelist[ART_NTYPES];
    size_t     mapped;                   /* bytes mmap'd for the arena */
    size_t     used;                     /* bytes handed out by the arena */
    uint64_t   size;                     /* number of keys */
    uint64_t   nodes[ART_NTYPES];        /* live inner nodes by type */
} art_tree;

#define IS_LEAF(p)  ((uintptr_t)(p) & 1)
#define LEAF(p)     ((art_leaf *)((uintptr_t)(p) & ~(uintptr_t)1))

static const size_t node_size[ART_NTYPES] = {
    sizeof(art_node4), sizeof(art_node16), sizeof(art_node48), sizeof(art_node256)
};

static void art_init(art_tree *t) { memset(t, 0, sizeof *t); }

static void art_oom(void)
{
    fprintf(stderr, "out of memory\n");
    exit(1);
}

/*
 * Allocator, selected at compile time (node and leaf layouts are identical in both modes):
 *   default           bump-pointer mmap arena, free lists for outgrown nodes
 *   -DART_USE_MALLOC  calloc() per inner node, malloc() per leaf, free() when a node is outgrown
 */
#ifdef ART_USE_MALLOC
#define ART_ALLOCATOR "malloc/calloc"

/* Frees every node and leaf (iterative: tree depth can reach the key length). */
__attribute__((unused)) static void art_destroy(art_tree *t)
{
    size_t cap = 1024, sp = 0;
    uintptr_t *stack = malloc(cap * sizeof *stack);
    if (!stack) { memset(t, 0, sizeof *t); return; }       /* leak rather than recurse */
    if (t->root) stack[sp++] = t->root;
    while (sp) {
        uintptr_t n = stack[--sp];
        if (IS_LEAF(n)) { free(LEAF(n)); continue; }
        if (sp + 256 > cap) {
            uintptr_t *ns = realloc(stack, cap * 2 * sizeof *stack);
            if (!ns) break;
            stack = ns;
            cap *= 2;
        }
        art_node *h = (art_node *)n;
        switch (h->type) {
        case ART_N4:   for (unsigned i = 0; i < h->num_children; i++) stack[sp++] = ((art_node4 *)h)->children[i];  break;
        case ART_N16:  for (unsigned i = 0; i < h->num_children; i++) stack[sp++] = ((art_node16 *)h)->children[i]; break;
        case ART_N48:  for (unsigned i = 0; i < h->num_children; i++) stack[sp++] = ((art_node48 *)h)->children[i]; break;
        default:
            for (unsigned i = 0; i < 256; i++)
                if (((art_node256 *)h)->children[i]) stack[sp++] = ((art_node256 *)h)->children[i];
        }
        free(h);
    }
    free(stack);
    memset(t, 0, sizeof *t);
}

static void *alloc_node(art_tree *t, int type)
{
    void *p = calloc(1, node_size[type]);
    if (!p) art_oom();
    ((art_node *)p)->type = (uint8_t)type;
    t->used += node_size[type];                  /* requested bytes, excludes malloc overhead */
    t->nodes[type]++;
    return p;
}

static void free_node(art_tree *t, void *p, int type)
{
    free(p);
    t->used -= node_size[type];
    t->nodes[type]--;
}

static uintptr_t make_leaf(art_tree *t, const char *key, size_t len, void *value)
{
    size_t sz = offsetof(art_leaf, key) + len + 1;
    art_leaf *l = malloc(sz);
    if (!l) art_oom();
    t->used += sz;
    l->value = value;
    l->len = (uint32_t)len;
    memcpy(l->key, key, len);
    l->key[len] = 0;
    return (uintptr_t)l | 1;
}

#else  /* arena (default) */
#define ART_ALLOCATOR "arena"

__attribute__((unused)) static void art_destroy(art_tree *t)
{
    art_chunk *c = t->chunks;
    while (c) {
        art_chunk *next = c->next;
        munmap(c, c->size);
        c = next;
    }
    memset(t, 0, sizeof *t);
}

static void *arena_alloc(art_tree *t, size_t sz)
{
    sz = (sz + 7) & ~(size_t)7;
    if ((uintptr_t)t->end - (uintptr_t)t->cur < sz) {
        size_t csz = sz + sizeof(art_chunk);
        if (csz < ART_CHUNK_SIZE) csz = ART_CHUNK_SIZE;
        csz = (csz + 4095) & ~(size_t)4095;
        void *p = mmap(NULL, csz, PROT_READ | PROT_WRITE,
                       MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        if (p == MAP_FAILED) art_oom();
#ifdef MADV_HUGEPAGE
        madvise(p, csz, MADV_HUGEPAGE);  /* best effort, lowers TLB misses */
#endif
        art_chunk *c = p;
        c->next = t->chunks;
        c->size = csz;
        t->chunks = c;
        t->cur = (char *)p + sizeof(art_chunk);
        t->end = (char *)p + csz;
        t->mapped += csz;
    }
    void *r = t->cur;
    t->cur += sz;
    t->used += sz;
    return r;
}

static void *alloc_node(art_tree *t, int type)
{
    void *p = t->freelist[type];
    if (p) t->freelist[type] = *(void **)p;
    else if (!(p = arena_alloc(t, node_size[type]))) return NULL;
    memset(p, 0, node_size[type]);
    ((art_node *)p)->type = (uint8_t)type;
    t->nodes[type]++;
    return p;
}

static void free_node(art_tree *t, void *p, int type)
{
    *(void **)p = t->freelist[type];
    t->freelist[type] = p;
    t->nodes[type]--;
}

static uintptr_t make_leaf(art_tree *t, const char *key, size_t len, void *value)
{
    art_leaf *l = arena_alloc(t, offsetof(art_leaf, key) + len + 1);
    if (!l) return 0;
    l->value = value;
    l->len = (uint32_t)len;
    memcpy(l->key, key, len);
    l->key[len] = 0;
    return (uintptr_t)l | 1;
}

#endif /* ART_USE_MALLOC */

/* Any leaf below n (all of them share the path bytes of every ancestor). */
static art_leaf *any_leaf(uintptr_t n)
{
    while (!IS_LEAF(n)) {
        art_node *h = (art_node *)n;
        switch (h->type) {
        case ART_N4:  n = ((art_node4 *)h)->children[0];  break;
        case ART_N16: n = ((art_node16 *)h)->children[0]; break;
        case ART_N48: n = ((art_node48 *)h)->children[0]; break; /* filled sequentially */
        default: {
            art_node256 *x = (art_node256 *)h;
            unsigned i = 0;
            while (!x->children[i]) i++;
            n = x->children[i];
        }
        }
    }
    return LEAF(n);
}

static inline uintptr_t *find_child(art_node *h, uint8_t c)
{
    switch (h->type) {
    case ART_N4: {
        art_node4 *n = (art_node4 *)h;
        for (unsigned i = 0; i < n->n.num_children; i++)
            if (n->keys[i] == c) return &n->children[i];
        return NULL;
    }
    case ART_N16: {
        art_node16 *n = (art_node16 *)h;
#if defined(__SSE2__)
        unsigned mask = (unsigned)_mm_movemask_epi8(
            _mm_cmpeq_epi8(_mm_set1_epi8((char)c),
                           _mm_loadu_si128((const __m128i *)n->keys)))
            & ((1u << n->n.num_children) - 1);
        return mask ? &n->children[__builtin_ctz(mask)] : NULL;
#else
        for (unsigned i = 0; i < n->n.num_children; i++)
            if (n->keys[i] == c) return &n->children[i];
        return NULL;
#endif
    }
    case ART_N48: {
        art_node48 *n = (art_node48 *)h;
        unsigned i = n->index[c];
        return i ? &n->children[i - 1] : NULL;
    }
    default: {
        art_node256 *n = (art_node256 *)h;
        return n->children[c] ? &n->children[c] : NULL;
    }
    }
}

static void copy_meta(art_node *dst, const art_node *src)
{
    dst->num_children = src->num_children;
    dst->prefix_len = src->prefix_len;
    memcpy(dst->prefix, src->prefix, ART_INLINE_PREFIX);
}

/* Add child c to the node at *ref, growing it if full. 0 = ok, -1 = out of memory. */
static int add_child(art_tree *t, uintptr_t *ref, uint8_t c, uintptr_t child)
{
    art_node *h = (art_node *)*ref;
    switch (h->type) {
    case ART_N4: {
        art_node4 *n = (art_node4 *)h;
        unsigned cnt = n->n.num_children;
        if (cnt < 4) {
            unsigned i = 0;
            while (i < cnt && n->keys[i] < c) i++;
            memmove(n->keys + i + 1, n->keys + i, cnt - i);
            memmove(n->children + i + 1, n->children + i, (cnt - i) * sizeof(uintptr_t));
            n->keys[i] = c;
            n->children[i] = child;
            n->n.num_children++;
            return 0;
        }
        art_node16 *g = alloc_node(t, ART_N16);
        if (!g) return -1;
        copy_meta(&g->n, &n->n);
        memcpy(g->keys, n->keys, 4);
        memcpy(g->children, n->children, 4 * sizeof(uintptr_t));
        free_node(t, n, ART_N4);
        *ref = (uintptr_t)g;
        return add_child(t, ref, c, child);
    }
    case ART_N16: {
        art_node16 *n = (art_node16 *)h;
        unsigned cnt = n->n.num_children;
        if (cnt < 16) {
            unsigned i = 0;
            while (i < cnt && n->keys[i] < c) i++;
            memmove(n->keys + i + 1, n->keys + i, cnt - i);
            memmove(n->children + i + 1, n->children + i, (cnt - i) * sizeof(uintptr_t));
            n->keys[i] = c;
            n->children[i] = child;
            n->n.num_children++;
            return 0;
        }
        art_node48 *g = alloc_node(t, ART_N48);
        if (!g) return -1;
        copy_meta(&g->n, &n->n);
        for (unsigned i = 0; i < 16; i++) {
            g->children[i] = n->children[i];
            g->index[n->keys[i]] = (uint8_t)(i + 1);
        }
        free_node(t, n, ART_N16);
        *ref = (uintptr_t)g;
        return add_child(t, ref, c, child);
    }
    case ART_N48: {
        art_node48 *n = (art_node48 *)h;
        unsigned cnt = n->n.num_children;
        if (cnt < 48) {
            n->children[cnt] = child;
            n->index[c] = (uint8_t)(cnt + 1);
            n->n.num_children++;
            return 0;
        }
        art_node256 *g = alloc_node(t, ART_N256);
        if (!g) return -1;
        copy_meta(&g->n, &n->n);
        for (unsigned i = 0; i < 256; i++)
            if (n->index[i]) g->children[i] = n->children[n->index[i] - 1];
        free_node(t, n, ART_N48);
        *ref = (uintptr_t)g;
        return add_child(t, ref, c, child);
    }
    default: {
        art_node256 *n = (art_node256 *)h;
        n->children[c] = child;
        n->n.num_children++;
        return 0;
    }
    }
}

/* Number of leading prefix bytes of h that match key+depth. Never reads past key's NUL
 * because prefix bytes are never NUL. *mp receives a leaf if one had to be consulted. */
static uint32_t prefix_mismatch(art_node *h, const char *key, size_t depth, art_leaf **mp)
{
    uint32_t pl = h->prefix_len, m = MIN(pl, ART_INLINE_PREFIX), i = 0;
    for (; i < m; i++)
        if (h->prefix[i] != (uint8_t)key[depth + i]) return i;
    if (pl > ART_INLINE_PREFIX) {
        art_leaf *l = any_leaf((uintptr_t)h);
        *mp = l;
        for (; i < pl; i++)
            if (l->key[depth + i] != key[depth + i]) return i;
    }
    return i;
}

/*
 * Insert key (len bytes, key[len] must be NUL, no embedded NULs).
 * Returns 1 if the key is new, 0 if it already existed (value replaced). No key-length limit is
 * checked (lengths are stored as 32-bit values). Allocation failure is fatal (message + exit).
 */
int art_insert(art_tree *t, const char *key, size_t len, void *value)
{
    uintptr_t *ref = &t->root;
    size_t depth = 0;

    for (;;) {
        uintptr_t n = *ref;

        if (!n) {
            uintptr_t l = make_leaf(t, key, len, value);
            if (!l) return -1;
            *ref = l;
            t->size++;
            return 1;
        }

        if (IS_LEAF(n)) {
            art_leaf *old = LEAF(n);
            if (old->len == len && memcmp(old->key, key, len + 1) == 0) {
                old->value = value;
                return 0;
            }
            size_t lcp = 0;
            while (old->key[depth + lcp] == key[depth + lcp]) lcp++;

            art_node4 *nn = alloc_node(t, ART_N4);
            if (!nn) return -1;
            uintptr_t nl = make_leaf(t, key, len, value);
            if (!nl) { free_node(t, nn, ART_N4); return -1; }

            nn->n.prefix_len = (uint32_t)lcp;
            memcpy(nn->n.prefix, key + depth, MIN(lcp, ART_INLINE_PREFIX));
            uint8_t a = (uint8_t)old->key[depth + lcp], b = (uint8_t)key[depth + lcp];
            if (a < b) { nn->keys[0] = a; nn->children[0] = n;  nn->keys[1] = b; nn->children[1] = nl; }
            else       { nn->keys[0] = b; nn->children[0] = nl; nn->keys[1] = a; nn->children[1] = n;  }
            nn->n.num_children = 2;
            *ref = (uintptr_t)nn;
            t->size++;
            return 1;
        }

        art_node *h = (art_node *)n;
        if (h->prefix_len) {
            art_leaf *m = NULL;
            uint32_t p = prefix_mismatch(h, key, depth, &m);
            if (p < h->prefix_len) {
                /* split the compressed path at p */
                art_node4 *nn = alloc_node(t, ART_N4);
                if (!nn) return -1;
                uintptr_t nl = make_leaf(t, key, len, value);
                if (!nl) { free_node(t, nn, ART_N4); return -1; }

                uint32_t pl = h->prefix_len, newpl = pl - p - 1;
                uint8_t c_old;
                if (pl <= ART_INLINE_PREFIX) {
                    c_old = h->prefix[p];
                    memmove(h->prefix, h->prefix + p + 1, newpl);
                } else {
                    if (!m) m = any_leaf(n);
                    c_old = (uint8_t)m->key[depth + p];
                    memcpy(h->prefix, m->key + depth + p + 1, MIN(newpl, ART_INLINE_PREFIX));
                }
                h->prefix_len = newpl;

                nn->n.prefix_len = p;
                memcpy(nn->n.prefix, key + depth, MIN(p, ART_INLINE_PREFIX));
                uint8_t c_new = (uint8_t)key[depth + p];
                if (c_old < c_new) { nn->keys[0] = c_old; nn->children[0] = n;  nn->keys[1] = c_new; nn->children[1] = nl; }
                else               { nn->keys[0] = c_new; nn->children[0] = nl; nn->keys[1] = c_old; nn->children[1] = n;  }
                nn->n.num_children = 2;
                *ref = (uintptr_t)nn;
                t->size++;
                return 1;
            }
            depth += h->prefix_len;
        }

        uintptr_t *slot = find_child(h, (uint8_t)key[depth]);
        if (slot) {
            ref = slot;
            depth++;
            continue;
        }
        uintptr_t nl = make_leaf(t, key, len, value);
        if (!nl) return -1;
        if (add_child(t, ref, (uint8_t)key[depth], nl) < 0) return -1;
        t->size++;
        return 1;
    }
}

/* Returns 1 if found (payload stored to *out if out != NULL), else 0. */
int art_get(art_tree *t, const char *key, size_t len, void **out)
{
    uintptr_t n = t->root;
    size_t depth = 0;

    while (n) {
        if (IS_LEAF(n)) {
            art_leaf *l = LEAF(n);
            if (l->len == len && memcmp(l->key, key, len + 1) == 0) {
                if (out) *out = l->value;
                return 1;
            }
            return 0;
        }
        art_node *h = (art_node *)n;
        uint32_t pl = h->prefix_len;
        if (pl) {
            if (depth + pl > len) return 0;
            uint32_t m = MIN(pl, ART_INLINE_PREFIX);
            for (uint32_t i = 0; i < m; i++)
                if (h->prefix[i] != (uint8_t)key[depth + i]) return 0;
            depth += pl;     /* bytes beyond the inline part are verified at the leaf */
        }
        if (depth > len) return 0;
        uintptr_t *slot = find_child(h, (uint8_t)key[depth]);
        if (!slot) return 0;
        n = *slot;
        depth++;
    }
    return 0;
}

typedef struct {
    uintptr_t *ref;
    art_node  *node;
    uint8_t    byte;
} art_stack_frame;

/* Frames kept on the C stack by art_remove (24 bytes each); deeper trees fall back to the heap. */
#define ART_REMOVE_LOCAL_FRAMES 256

/* Removes a key from the ART data structure entirely, including its payload pointer.
 * Works just like search does, returning 1 if found and removed, else 0. */
int art_remove(art_tree *t, const char *key, size_t len)
{
    if (!t->root) return 0;

    /* The frame stack lives on the C stack; it only moves to the heap for very deep trees.
     * (A malloc/free pair per call was measurably slow when deleting many long keys.) */
    art_stack_frame local_stack[ART_REMOVE_LOCAL_FRAMES];
    art_stack_frame *stack = local_stack;
    size_t stack_cap = ART_REMOVE_LOCAL_FRAMES;
    int sp = 0;

    uintptr_t *ref = &t->root;
    size_t depth = 0;
    uintptr_t n = t->root;
    int found = 0;
    art_leaf *found_leaf = NULL;

    while (n) {
        if (IS_LEAF(n)) {
            art_leaf *l = LEAF(n);
            if (l->len == len && memcmp(l->key, key, len + 1) == 0) {
                found_leaf = l;
                found = 1;
            }
            break;
        }

        art_node *h = (art_node *)n;
        uint32_t pl = h->prefix_len;
        if (pl) {
            if (depth + pl > len) break;
            uint32_t m = MIN(pl, ART_INLINE_PREFIX);
            for (uint32_t i = 0; i < m; i++)
                if (h->prefix[i] != (uint8_t)key[depth + i]) {
                    if (stack != local_stack) free(stack);
                    return 0;
                }
            depth += pl;
        }
        if (depth > len) break;
        uint8_t c = (uint8_t)key[depth];
        uintptr_t *slot = find_child(h, c);
        if (!slot) break;

        if (sp >= (int)stack_cap) {
            stack_cap *= 2;
            art_stack_frame *new_stack;
            if (stack == local_stack) {
                new_stack = malloc(stack_cap * sizeof(*stack));
                if (new_stack) memcpy(new_stack, local_stack, sp * sizeof(*stack));
            } else {
                new_stack = realloc(stack, stack_cap * sizeof(*stack));
            }
            if (!new_stack) {
                if (stack != local_stack) free(stack);
                return -1;
            }
            stack = new_stack;
        }

        stack[sp].ref = ref;
        stack[sp].node = h;
        stack[sp].byte = c;
        sp++;

        ref = slot;
        n = *slot;
        depth++;
    }

    if (!found) {
        if (stack != local_stack) free(stack);
        return 0;
    }

#ifdef ART_USE_MALLOC
    free(found_leaf);
#else
    (void)found_leaf;
#endif
    *ref = 0;
    t->size--;

    while (sp > 0) {
        sp--;
        art_node *h = stack[sp].node;
        uint8_t c = stack[sp].byte;
        uintptr_t *p_ref = stack[sp].ref;

        int removed = 0;
        switch (h->type) {
        case ART_N4: {
            art_node4 *n4 = (art_node4 *)h;
            for (unsigned i = 0; i < n4->n.num_children; i++) {
                if (n4->keys[i] == c) {
                    memmove(n4->keys + i, n4->keys + i + 1, n4->n.num_children - i - 1);
                    memmove(n4->children + i, n4->children + i + 1, (n4->n.num_children - i - 1) * sizeof(uintptr_t));
                    n4->n.num_children--;
                    removed = 1;
                    break;
                }
            }
            break;
        }
        case ART_N16: {
            art_node16 *n16 = (art_node16 *)h;
            for (unsigned i = 0; i < n16->n.num_children; i++) {
                if (n16->keys[i] == c) {
                    memmove(n16->keys + i, n16->keys + i + 1, n16->n.num_children - i - 1);
                    memmove(n16->children + i, n16->children + i + 1, (n16->n.num_children - i - 1) * sizeof(uintptr_t));
                    n16->n.num_children--;
                    removed = 1;
                    break;
                }
            }
            if (removed && n16->n.num_children == 3) {
                art_node4 *g = alloc_node(t, ART_N4);
                if (g) {
                    copy_meta(&g->n, &n16->n);
                    memcpy(g->keys, n16->keys, 3);
                    memcpy(g->children, n16->children, 3 * sizeof(uintptr_t));
                    free_node(t, n16, ART_N16);
                    *p_ref = (uintptr_t)g;
                    h = (art_node *)g;
                    stack[sp].node = h;
                }
            }
            break;
        }
        case ART_N48: {
            art_node48 *n48 = (art_node48 *)h;
            unsigned idx = n48->index[c];
            if (idx) {
                unsigned cp = idx - 1;
                n48->index[c] = 0;
                n48->n.num_children--;
                if (cp < n48->n.num_children) {
                    n48->children[cp] = n48->children[n48->n.num_children];
                    for (unsigned k = 0; k < 256; k++) {
                        if (n48->index[k] == n48->n.num_children + 1) {
                            n48->index[k] = cp + 1;
                            break;
                        }
                    }
                }
                removed = 1;
            }
            if (removed && n48->n.num_children == 12) {
                art_node16 *g = alloc_node(t, ART_N16);
                if (g) {
                    copy_meta(&g->n, &n48->n);
                    unsigned count = 0;
                    for (unsigned k = 0; k < 256; k++) {
                        if (n48->index[k]) {
                            g->keys[count] = (uint8_t)k;
                            g->children[count] = n48->children[n48->index[k] - 1];
                            count++;
                        }
                    }
                    free_node(t, n48, ART_N48);
                    *p_ref = (uintptr_t)g;
                    h = (art_node *)g;
                    stack[sp].node = h;
                }
            }
            break;
        }
        default: {
            art_node256 *n256 = (art_node256 *)h;
            if (n256->children[c]) {
                n256->children[c] = 0;
                n256->n.num_children--;
                removed = 1;
            }
            if (removed && n256->n.num_children == 48) {
                art_node48 *g = alloc_node(t, ART_N48);
                if (g) {
                    copy_meta(&g->n, &n256->n);
                    unsigned count = 0;
                    for (unsigned k = 0; k < 256; k++) {
                        if (n256->children[k]) {
                            g->children[count] = n256->children[k];
                            g->index[k] = (uint8_t)(count + 1);
                            count++;
                        }
                    }
                    free_node(t, n256, ART_N256);
                    *p_ref = (uintptr_t)g;
                    h = (art_node *)g;
                    stack[sp].node = h;
                }
            }
            break;
        }
        }

        if (h->num_children == 0) {
            free_node(t, h, h->type);
            *p_ref = 0;
        } else {
            break;
        }
    }

    if (stack != local_stack) free(stack);
    return 1;
}

/* Convenience wrappers for plain C strings. */
static inline int   art_insert_str(art_tree *t, const char *s, void *v) { return art_insert(t, s, strlen(s), v); }
static inline int   art_has_str(art_tree *t, const char *s)             { return art_get(t, s, strlen(s), NULL); }

#ifndef ART_NO_MAIN
/* ========================================================================= */
/* Benchmark (same structure as the HAT-trie harness)                        */
/* ========================================================================= */

#define BAD_INPUT "Unable to open input file"
#define INDENT    "         "

static art_tree tree;
static uint64_t _inserted = 0, total_inserted = 0, _found = 0, total_searched = 0;

static double print_mem(void)
{
  char buf[1024], line[256], name[32];
  unsigned long vsize, kb;
  long rss;
  double page = (double)sysconf(_SC_PAGESIZE), vsz;
  FILE *f = fopen("/proc/self/stat", "r");

  if (!f) return -1.0;
  if (!fgets(buf, sizeof buf, f)) { fclose(f); return -1.0; }
  fclose(f);

  char *p = strrchr(buf, ')');
  if (!p || sscanf(p + 2, "%*c %*d %*d %*d %*d %*d %*u %*u %*u %*u %*u %*u %*u %*d %*d %*d %*d %*d %*d %*u %lu %ld", &vsize, &rss) != 2)
    return -1.0;

  vsz = vsize / 1048576.0;
  printf("%-16s %10.3f MiB\n", "VSZ", vsz);
  printf("%-16s %10.3f MiB\n", "RSS(stat)", rss * page / 1048576.0);

  f = fopen("/proc/self/status", "r");
  if (f)
  {
    while (fgets(line, sizeof line, f))
      if (sscanf(line, "%31[^:]: %lu kB", name, &kb) == 2 &&
          (!strcmp(name, "VmPeak") || !strcmp(name, "VmSize") ||
           !strcmp(name, "VmSwap") || !strcmp(name, "VmHWM")))
        printf("%-17s %9.3f MiB\n", name, kb / 1024.0);
    fclose(f);
  }

  f = fopen("/proc/self/smaps_rollup", "r");
  if (f)
  {
    while (fgets(line, sizeof line, f))
      if (sscanf(line, "%31[^:]: %lu kB", name, &kb) == 2 &&
          (!strcmp(name, "Rss") || !strcmp(name, "Pss") || !strcmp(name, "Pss_Anon") || !strcmp(name, "Pss_File") ||
           !strcmp(name, "Pss_Shmem") || !strcmp(name, "Private_Clean") || !strcmp(name, "Private_Dirty") || !strcmp(name, "Shared_Clean") ||
           !strcmp(name, "Shared_Dirty") || !strcmp(name, "Swap") || !strcmp(name, "SwapPss") || !strcmp(name, "AnonHugePages")))
        printf("%-16s %10.3f MiB\n", name, kb / 1024.0);
    fclose(f);
  }
  return vsz;
}

/*
 * Streaming input (identical to hat_trie_ng_main_streaming.c).
 *
 * The dataset is read in fixed-size chunks. Each chunk holds only *complete* lines: a partial line at the
 * end of a chunk is carried over to the front of the next one. Newlines are converted to '\0' (untimed),
 * then the timer wraps the loop over every string in the chunk, exactly like the old in-memory loop.
 * The clock is therefore read twice per chunk instead of twice per string, and the elapsed time is
 * accumulated in integer nanoseconds so no precision is lost across chunks.
 *
 * STREAM_CHUNK_BYTES must be comfortably larger than the longest line (~32 KB).
 */
#ifndef STREAM_CHUNK_BYTES
#define STREAM_CHUNK_BYTES (1u << 20)   /* 1 MiB */
#endif
#if STREAM_CHUNK_BYTES < (64u * 1024u)
#error "STREAM_CHUNK_BYTES must be at least 64 KiB"
#endif

static inline void advise_sequential(int fd) {
#if defined(__APPLE__)
    fcntl(fd, F_RDAHEAD, 1);
#elif defined(__linux__)
    posix_fadvise(fd, 0, 0, POSIX_FADV_SEQUENTIAL);
#else
    (void)fd;
#endif
}

#if defined(__linux__) && !defined(__cplusplus)
/* a wrapper may include <string.h> before _GNU_SOURCE is defined; make sure memrchr is declared anyway */
extern void *memrchr(const void *s, int c, size_t n);
#elif !defined(__linux__)
static inline void *memrchr(const void *s, int c, size_t n) {
    const unsigned char *p = (const unsigned char *)s + n;
    while (n--) {
        if (*--p == (unsigned char)c) {
            return (void *)p;
        }
    }
    return NULL;
}
#endif

static void set_terminator(unsigned char *buffer, uint64_t length)
{
  for (register uint64_t i = 0; i < length; ++i)
    if (*(buffer + i) == '\n') *(buffer + i) = '\0';
}

typedef struct {
  int fd;
  int eof;
  unsigned char *buf;     /* STREAM_CHUNK_BYTES + 1 bytes */
  size_t carry_off;       /* partial line left over from the previous chunk ... */
  size_t carry_len;       /* ... moved to the front of buf on the next call */
} line_stream;

static void stream_open(line_stream *s, const char *path)
{
  s->fd = open(path, O_RDONLY);
  if (s->fd < 0) { puts(BAD_INPUT); exit(1); }
  advise_sequential(s->fd);

  s->buf = (unsigned char *)malloc((size_t)STREAM_CHUNK_BYTES + 1);
  if (!s->buf) { fprintf(stderr, "cannot allocate %u bytes for the read buffer\n", (unsigned)STREAM_CHUNK_BYTES + 1); exit(1); }
  s->eof = 0;
  s->carry_off = 0;
  s->carry_len = 0;
}

static void stream_close(line_stream *s)
{
  close(s->fd);
  free(s->buf);
  s->buf = NULL;
}

/*
 * Refill the buffer and return the number of bytes at s->buf that hold complete, '\0'-terminated strings.
 * Returns 0 at end of input. Every string, including empty ones, is terminated by a '\0'.
 */
static size_t stream_next(line_stream *s)
{
  size_t have = s->carry_len;
  size_t ready;

  if (have) memmove(s->buf, s->buf + s->carry_off, have);

  while (!s->eof && have < STREAM_CHUNK_BYTES)
  {
    ssize_t n = read(s->fd, s->buf + have, STREAM_CHUNK_BYTES - have);
    if (n < 0) { if (errno == EINTR) continue; perror("read"); exit(1); }
    if (n == 0) { s->eof = 1; break; }
    have += (size_t)n;
  }

  if (s->eof)
  {
    if (have == 0) return 0;
    if (s->buf[have - 1] != '\n') s->buf[have++] = '\n';   /* last line had no newline; the +1 byte makes room */
    ready = have;
    s->carry_len = 0;
  }
  else
  {
    unsigned char *last_nl = (unsigned char *)memrchr(s->buf, '\n', have);
    if (!last_nl) { fprintf(stderr, "line longer than %u bytes: increase STREAM_CHUNK_BYTES\n", (unsigned)STREAM_CHUNK_BYTES); exit(1); }
    ready = (size_t)(last_nl - s->buf) + 1;
    s->carry_off = ready;
    s->carry_len = have - ready;
  }

  set_terminator(s->buf, ready);
  return ready;
}

static inline uint64_t elapsed_ns(const struct timespec *start, const struct timespec *stop)
{
  return (uint64_t)((int64_t)(stop->tv_sec - start->tv_sec) * 1000000000LL + (int64_t)(stop->tv_nsec - start->tv_nsec));
}

static double perform_insert(char *to_insert)
{
  line_stream s;
  struct timespec start, stop;
  uint64_t insert_ns = 0;
  void *payload = NULL;
  size_t ready;
  
  stream_open(&s, to_insert);

  while ((ready = stream_next(&s)) != 0)
  {
    char *buffer = (char *)s.buf;
    const char *end = (const char *)s.buf + ready;
    register uint32_t word_length = 0;

    clock_gettime(CLOCK_MONOTONIC, &start);
    do {
      word_length = strlen(buffer);
      if (art_insert(&tree, buffer, word_length, payload)) ++_inserted;
      ++total_inserted;
      buffer += word_length + 1;
    } while (buffer < end);
    clock_gettime(CLOCK_MONOTONIC, &stop);

    insert_ns += elapsed_ns(&start, &stop);
  }

  stream_close(&s);
  release_free_memory();
  return (double)insert_ns * 1e-9;
}

static double perform_search(char *to_insert)
{
  line_stream s;
  struct timespec start, stop;
  uint64_t search_ns = 0;
  void *payload = NULL;
  size_t ready;
  
  stream_open(&s, to_insert);

  while ((ready = stream_next(&s)) != 0)
  {
    char *buffer = (char *)s.buf;
    const char *end = (const char *)s.buf + ready;
    register uint32_t word_length = 0;

    clock_gettime(CLOCK_MONOTONIC, &start);
    do {
      word_length = strlen(buffer);
      if (art_get(&tree, buffer, word_length, &payload)) {
        ++_found;
      }
      ++total_searched;
      buffer += word_length + 1;
    } while (buffer < end);
    clock_gettime(CLOCK_MONOTONIC, &stop);

    search_ns += elapsed_ns(&start, &stop);
  }

  stream_close(&s);
  release_free_memory();
  return (double)search_ns * 1e-9;
}

int main(int argc, char **argv)
{
  if (argc != 2 && argc != 3)
  {
    fprintf(stderr, "usage: %s insert_file [search_file]\n"
                    "  with one file, the same file is used for both phases\n", argv[0]);
    return 2;
  }
  art_init(&tree);

  double insert_time = perform_insert(argv[1]);
  double search_time = perform_search(argc == 3 ? argv[2] : argv[1]);

  printf("\n-------------------------------------------------------\n");
  printf("Detailed memory usage reported by the operating system:\n");
  double vsz = print_mem();
#ifdef ART_USE_MALLOC
  printf("\nARTm: %.3f %.3f %.3f %" PRIu64 " %" PRIu64 "\n", vsz, insert_time, search_time, _inserted, _found);
#else
  printf("\nART: %.3f %.3f %.3f %" PRIu64 " %" PRIu64 "\n", vsz, insert_time, search_time, _inserted, _found);
#endif
  printf(INDENT "output format: <vsize (MiB)> <insert (sec)> <search time (sec)> <num_inserted> <num_found>\n");
  printf(INDENT "Type of ART = Adaptive Radix Tree (Leis et al. 2013): Node4/16/48/256, path compression, lazy expansion\n");
  printf(INDENT "Supports binary keys without NUL bytes, 64-bit pointer payload - only pointer to payload is stored\n");
  printf(INDENT "allocator = %s\n", ART_ALLOCATOR);
  printf(INDENT "inline prefix = %d bytes\n", ART_INLINE_PREFIX);
  printf(INDENT "payload size = 8 bytes\n");
  printf(INDENT "total strings processed for insertion = %" PRIu64 "\n", total_inserted);
  printf(INDENT "total strings searched = %" PRIu64 "\n", total_searched);
  printf(INDENT "num leaves = %" PRIu64 "\n", tree.size);
  printf(INDENT "num n4 nodes = %" PRIu64 "\n", tree.nodes[ART_N4]);
  printf(INDENT "num n16 nodes = %" PRIu64 "\n", tree.nodes[ART_N16]);
  printf(INDENT "num n48 nodes = %" PRIu64 "\n", tree.nodes[ART_N48]);
  printf(INDENT "num n256 nodes = %" PRIu64 "\n", tree.nodes[ART_N256]);
  printf(INDENT "n4 node size = %zu bytes\n", sizeof(art_node4));
  printf(INDENT "n16 node size = %zu bytes\n", sizeof(art_node16));
  printf(INDENT "n48 node size = %zu bytes\n", sizeof(art_node48));
  printf(INDENT "n256 node size = %zu bytes\n", sizeof(art_node256));
  printf(INDENT "leaf header size = %zu bytes (+ key + NUL, rounded up to 8)\n", offsetof(art_leaf, key));
#ifdef ART_USE_MALLOC
  printf(INDENT "requested from malloc = %.3f MiB (excludes malloc overhead)\n", tree.used / 1048576.0);
#else
  printf(INDENT "arena mapped = %.3f MiB\n", tree.mapped / 1048576.0);
  printf(INDENT "arena used = %.3f MiB\n", tree.used / 1048576.0);
#endif
  puts("");
  return 0;
}
#endif /* ART_NO_MAIN */
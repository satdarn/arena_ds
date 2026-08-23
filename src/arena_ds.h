/*
 * arena_ds.h -- v0.1 -- single-header arena allocator, dynamic array,
 * and hash map for C, loosely modeled on stb_ds.h's API.
 *
 * To use this library, do this in *one* C file:
 *     #define ARENA_DS_IMPLEMENTATION
 *     #include "arena_ds.h"
 *
 * Include normally (without the #define) everywhere else.
 *
 * TABLE OF CONTENTS
 *
 *   Compile-time options
 *   Documentation - Arena
 *   Documentation - Dynamic arrays
 *   Documentation - Hash maps & string maps
 *   Notes
 *   Notes - differences from stb_ds
 *
 * COMPILE-TIME OPTIONS
 *
 *   #define ARENA_DEFAULT_BLOCK_SIZE <n>
 *
 *     Size in bytes of each underlying ArenaBlock when the arena needs
 *     to grow and no existing block is large enough. Default is 4096.
 *     A single allocation larger than this will get its own
 *     oversized block. Redefine before including this header with
 *     ARENA_DS_IMPLEMENTATION defined.
 *
 * DOCUMENTATION - ARENA
 *
 *   Non-function interface:
 *
 *     Declare an arena:
 *       Arena arena = {0};
 *
 *   Function interface:
 *
 *     arena_alloc:
 *       void *arena_alloc(Arena *arena, size_t size);
 *         Returns `size` bytes of zero-initialized-on-first-use memory,
 *         aligned to alignof(max_align_t). Reuses space in existing
 *         blocks (checking the current block first, then later blocks)
 *         before creating a new block. Returns NULL on allocation
 *         failure or if size == 0.
 *
 *     arena_realloc:
 *       void *arena_realloc(Arena *arena, void *ptr,
 *                            size_t old_size, size_t new_size);
 *         Grows or shrinks an existing allocation. `old_size` must be
 *         the exact size originally requested for `ptr` (not a
 *         rounded/aligned size -- the arena does not track this for
 *         you). If `ptr` is the most recent allocation in the current
 *         block, this resizes in place with no copy. Otherwise it
 *         calls arena_alloc() for new_size and memcpy's
 *         min(old_size, new_size) bytes across. Passing ptr == NULL is
 *         equivalent to arena_alloc(arena, new_size). Passing
 *         new_size == 0 returns NULL and does not free anything (the
 *         arena has no way to free an individual allocation).
 *
 *     arena_reset:
 *       void arena_reset(Arena *arena);
 *         Invalidates every allocation made from this arena, but keeps
 *         all underlying blocks allocated for reuse. Use this between
 *         phases of a program (e.g. per-function compiler passes)
 *         instead of destroying and recreating the arena.
 *
 *     arena_destroy:
 *       void arena_destroy(Arena *arena);
 *         Frees every block and returns the arena to its zeroed,
 *         freshly-initialized state. Safe to reuse after this call.
 *
 * DOCUMENTATION - DYNAMIC ARRAYS
 *
 *   Arena-backed equivalent of stb_ds's arrput/arrlen/etc. Every
 *   dynamic array must be grown through the *same* Arena pointer for
 *   its entire lifetime -- mixing arenas on one array pointer will
 *   corrupt the arena's bookkeeping.
 *
 *   Non-function interface:
 *
 *     Declare an empty dynamic array of type T:
 *       T *foo = NULL;
 *
 *     Access the i'th item of array T *foo:
 *       foo[i]
 *
 *   Function interface (actually macros):
 *
 *     arrlen:
 *       ptrdiff_t arrlen(T *a);
 *         Number of elements currently in the array. 0 for NULL.
 *
 *     arrlenu:
 *       size_t arrlenu(T *a);
 *         Same as arrlen but unsigned.
 *
 *     arrcap:
 *       size_t arrcap(T *a);
 *         Number of elements the array can hold before it must grow.
 *
 *     arrreserve:
 *       T *arrreserve(Arena *arena, T *a, size_t n);
 *         Ensures capacity for at least n total elements without
 *         changing len. Useful to avoid repeated regrowth when the
 *         final size is known ahead of time.
 *
 *     arrpush:
 *       T arrpush(Arena *arena, T *a, T value);
 *         Appends value to the end of the array, growing (amortized
 *         doubling) if necessary. Returns value.
 *
 *     arrpop:
 *       T arrpop(T *a);
 *         Removes and returns the last element. Undefined behavior on
 *         an empty array -- this is an unchecked fast path, same as
 *         stb_ds's arrpop.
 *
 *     arrclear:
 *       void arrclear(T *a);
 *         Sets len to 0 without releasing any capacity. No-op on NULL.
 *
 * DOCUMENTATION - HASH MAPS & STRING MAPS
 *
 *   Given T is a structure type: struct { TK key; TV value; }, where
 *   `key` MUST be the first member. For string maps, TK must be
 *   `char *`. Modeled on stb_ds's hm/sh macros, with two differences:
 *   there is no hmfree/shfree (see Notes below), and growth is always
 *   a full rehash rather than a realloc, since changing slot count
 *   changes every key's target slot.
 *
 *   Non-function interface:
 *
 *     Declare an empty hash map of type T:
 *       T *foo = NULL;
 *
 *   Function interface (actually macros):
 *
 *     hmlen, shlen:
 *       ptrdiff_t hmlen(T *m);
 *         Number of live entries. 0 for NULL.
 *
 *     hmlenu, shlenu:
 *       size_t hmlenu(T *m);
 *         Same as hmlen but unsigned.
 *
 *     hmcap, shcap:
 *       size_t hmcap(T *m);
 *         Current slot count (not the same as live entry count --
 *         this is capacity before a rehash is triggered).
 *
 *     hmput:
 *       TV hmput(Arena *arena, T *m, TK key, TV value);
 *         Inserts or updates the <key, value> pair. Triggers a rehash
 *         (grow, or just to clear tombstone pressure) if the map is
 *         over ~70% loaded. NOTE: unlike stb_ds, `key` is evaluated
 *         twice in this macro -- don't pass an expression with side
 *         effects.
 *
 *     shput:
 *       TV shput(Arena *arena, T *m, char *key, TV value);
 *         Like hmput, but for string keys. The key string is
 *         duplicated into the arena on insert, so the caller's string
 *         does not need to outlive the map. `key` is evaluated once.
 *
 *     hmgeti, shgeti:
 *       ptrdiff_t hmgeti(T *m, TK key);
 *       ptrdiff_t shgeti(T *m, char *key);
 *         Returns the index of `key` in the map's storage, or -1 if
 *         not present. -1 for a NULL map.
 *
 *     hmgetp_null, shgetp_null:
 *       T *hmgetp_null(T *m, TK key);
 *       T *shgetp_null(T *m, char *key);
 *         Pointer to the <key,value> entry, or NULL if not present.
 *
 *     hmget, shget:
 *       TV hmget(T *m, TK key);
 *       TV shget(T *m, char *key);
 *         Value for `key`. Dereferences hmgetp_null/shgetp_null --
 *         calling this when the key is absent is undefined behavior
 *         (NULL pointer dereference). Check hmgeti/shgeti >= 0 first,
 *         or use hmget_or/shget_or below.
 *
 *     hmget_or, shget_or:
 *       TV hmget_or(T *m, TK key, TV dflt);
 *       TV shget_or(T *m, char *key, TV dflt);
 *         Like hmget/shget, but returns `dflt` instead of dereferencing
 *         a NULL pointer when the key is absent. There is no
 *         hmdefault/shdefault mechanism here -- use this instead.
 *
 *     hmdel, shdel:
 *       int hmdel(T *m, TK key);
 *       int shdel(T *m, char *key);
 *         Tombstones the entry for `key` if present, returns 1.
 *         Returns 0 if the key was not found. Does not shrink the
 *         table or reclaim the arena memory backing the entry.
 *
 * NOTES
 *
 *   * arrpush/hmput/shput are macros that write back through the
 *     pointer argument (a = ...). The pointer is not stable across
 *     calls that grow the structure -- always use the same variable
 *     you pass in, the same way you would with a value returned from
 *     realloc().
 *
 *   * Everything in this file is single-threaded. No thread-safe
 *     variants (hmget_ts etc. from stb_ds) are provided.
 *
 *   * ArrayHeader is two size_t fields (16 bytes on a 64-bit target),
 *     so the element region immediately following it is only
 *     guaranteed 8-byte aligned, not max_align_t-aligned. Fine for
 *     arrays of pointers, ints, or ordinary structs; a concern only if
 *     you store something that specifically needs 16-byte alignment.
 *
 * NOTES - DIFFERENCES FROM STB_DS
 *
 *   * No arrfree/hmfree/shfree. Nothing in this library frees a
 *     single allocation -- the arena owns everything. Reclaim memory
 *     with arena_reset() (invalidates all allocations from that
 *     arena) or arena_destroy() (frees everything). Design your
 *     arena lifetimes (e.g. one per compiler pass, one per scope)
 *     around this instead of per-structure frees.
 *
 *   * No hmdefault/shdefault/hmdefaults/shdefaults. Use
 *     hmget_or/shget_or at each call site instead of setting a
 *     standing default on the map.
 *
 *   * Hash map growth is always a rehash into fresh arena memory
 *     (old slot table becomes unreachable garbage until the arena is
 *     reset), not a realloc. This is inherent to open addressing --
 *     changing the slot count changes every key's probe sequence.
 *     Dynamic arrays, by contrast, do grow via arena_realloc() and
 *     will resize in place when possible.
 *
 *   * String map keys are always arena-duplicated on insert (stb_ds's
 *     STBDS_SH_ARENA behavior is effectively the only mode -- there
 *     is no STBDS_SH_DEFAULT/STBDS_SH_STRDUP equivalent).
 *
 *   * hmput/shput do not return the inserted value the way stb_ds's
 *     macros do (stb_ds: `hmput(t,k,v)` evaluates to v via the final
 *     comma expression). Here they evaluate to the assignment result;
 *     don't rely on the macro's expression value, just use it as a
 *     statement.
 */
#ifndef ARENA_DS_H
#define ARENA_DS_H
#include <stdalign.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

#define ARENA_DEFAULT_BLOCK_SIZE 4096

typedef struct ArenaBlock {
	struct ArenaBlock *next;
	size_t cap;
	size_t pos;
	max_align_t data[];
} ArenaBlock;

typedef struct Arena {
	ArenaBlock *head;
	ArenaBlock *current;
} Arena;

void *arena_alloc(Arena *arena, size_t size);
void *arena_realloc(Arena *arena, void *ptr, size_t old_size, size_t new_size);
void arena_reset(Arena *arena);
void arena_destroy(Arena *arena);

typedef struct ArrayHeader {
	size_t len;
	size_t cap;
} ArrayHeader;

#define arr_header(a) ((ArrayHeader *)(a) - 1)
#define arrlen(a) ((a) ? (ptrdiff_t)arr_header(a)->len : 0)
#define arrlenu(a) ((a) ? arr_header(a)->len : 0)
#define arrcap(a) ((a) ? arr_header(a)->cap : 0)

void *arr_grow_arena(Arena *arena, void *arr, size_t elemsize, size_t add_len, size_t min_cap);

#define arrmaybegrow(arena, a, n)                                                                                      \
	((!(a) || arr_header(a)->len + (n) > arr_header(a)->cap)                                                           \
		 ? ((a) = arr_grow_arena((arena), (a), sizeof *(a), (n), 0), 0)                                                \
		 : 0)
#define arrreserve(arena, a, n) ((a) = arr_grow_arena((arena), (a), sizeof *(a), 0, (n)))
#define arrpush(arena, a, v) (arrmaybegrow((arena), (a), 1), (a)[arr_header(a)->len++] = (v))
#define arrpop(a) (arr_header(a)->len--, (a)[arr_header(a)->len])
#define arrclear(a) ((a) ? (arr_header(a)->len = 0) : (size_t)0)

typedef struct HashHeader {
	size_t len; /* live entries              */
	size_t cap; /* slot count, power of two   */
	size_t tombstones;
	unsigned char *ctrl; /* HM_EMPTY/HM_USED/HM_TOMBSTONE, length cap */
	ptrdiff_t temp;		 /* scratch: last found/inserted slot index */
} HashHeader;

#define HM_EMPTY 0
#define HM_USED 1
#define HM_TOMBSTONE 2

#define HM_MODE_BINARY 0
#define HM_MODE_STRING 1

#define hm_header(m) ((HashHeader *)(m) - 1)

#define hmlen(m) ((m) ? (ptrdiff_t)hm_header(m)->len : 0)
#define hmlenu(m) ((m) ? hm_header(m)->len : 0)
#define hmcap(m) ((m) ? hm_header(m)->cap : 0)
#define shlen(m) hmlen(m)
#define shlenu(m) hmlenu(m)
#define shcap(m) hmcap(m)

void *hm_put_arena(Arena *arena, void *map, size_t elemsize, size_t keysize, const void *key, int mode);
ptrdiff_t hmgeti_arena(void *map, size_t elemsize, size_t keysize, const void *key, int mode);
int hmdel_arena(void *map, size_t elemsize, size_t keysize, const void *key, int mode);

#if defined(__GNUC__) || defined(__clang__)
#define HM_ADDR(typevar, value) ((__typeof__(typevar)[1]){(value)})
#else
#define HM_ADDR(typevar, value) (&(value))
#endif

/* generic (memcmp) key maps */

#define hmput(arena, m, k, v)                                                                                          \
	((m) = hm_put_arena((arena), (m), sizeof *(m), sizeof(m)->key, HM_ADDR((m)->key, (k)), HM_MODE_BINARY),            \
	 (m)[hm_header(m)->temp].key = (k), (m)[hm_header(m)->temp].value = (v))

#define hmgeti(m, k) ((m) ? hmgeti_arena((m), sizeof *(m), sizeof(m)->key, HM_ADDR((m)->key, (k)), HM_MODE_BINARY) : -1)

#define hmgetp_null(m, k) (hmgeti((m), (k)) >= 0 ? &(m)[hm_header(m)->temp] : NULL)

#define hmget(m, k) (hmgetp_null((m), (k))->value)
#define hmget_or(m, k, dflt) (hmgeti((m), (k)) >= 0 ? (m)[hm_header(m)->temp].value : (dflt))

#define hmdel(m, k) ((m) ? hmdel_arena((m), sizeof *(m), sizeof(m)->key, HM_ADDR((m)->key, (k)), HM_MODE_BINARY) : 0)

/* string key maps -- key field must be `char *` */

#define shput(arena, m, k, v)                                                                                          \
	((m) = hm_put_arena((arena), (m), sizeof *(m), sizeof(m)->key, HM_ADDR((m)->key, (k)), HM_MODE_STRING),            \
	 (m)[hm_header(m)->temp].value = (v))

#define shgeti(m, k) ((m) ? hmgeti_arena((m), sizeof *(m), sizeof(m)->key, HM_ADDR((m)->key, (k)), HM_MODE_STRING) : -1)

#define shgetp_null(m, k) (shgeti((m), (k)) >= 0 ? &(m)[hm_header(m)->temp] : NULL)

#define shget(m, k) (shgetp_null((m), (k))->value)
#define shget_or(m, k, dflt) (shgeti((m), (k)) >= 0 ? (m)[hm_header(m)->temp].value : (dflt))

#define shdel(m, k) ((m) ? hmdel_arena((m), sizeof *(m), sizeof(m)->key, HM_ADDR((m)->key, (k)), HM_MODE_STRING) : 0)
#endif

#ifdef ARENA_DS_IMPLEMENTATION

static size_t arena_align_forward(size_t value, size_t alignment) { return (value + alignment - 1) & ~(alignment - 1); }
static ArenaBlock *arena_create_block(size_t capacity) {
	ArenaBlock *block = malloc(sizeof(ArenaBlock) + capacity);
	if (!block)
		return NULL;
	block->next = NULL;
	block->cap = capacity;
	block->pos = 0;
	return block;
}

void *arena_alloc(Arena *arena, size_t size) {
	if (!arena || size == 0)
		return NULL;
	const size_t alignment = alignof(max_align_t);
	if (!arena->current) {
		size_t capacity = size > ARENA_DEFAULT_BLOCK_SIZE ? size : ARENA_DEFAULT_BLOCK_SIZE;
		ArenaBlock *block = arena_create_block(capacity);
		if (!block)
			return NULL;
		arena->head = block;
		arena->current = block;
	}
	ArenaBlock *block = arena->current;
	size_t pos = arena_align_forward(block->pos, alignment);
	if (pos + size <= block->cap) {
		void *ptr = (unsigned char *)block->data + pos;
		block->pos = pos + size;
		return ptr;
	}
	for (block = block->next; block; block = block->next) {
		pos = arena_align_forward(block->pos, alignment);
		if (pos + size <= block->cap) {
			void *ptr = (unsigned char *)block->data + pos;
			block->pos = pos + size;
			arena->current = block;
			return ptr;
		}
	}
	size_t capacity = size > ARENA_DEFAULT_BLOCK_SIZE ? size : ARENA_DEFAULT_BLOCK_SIZE;
	ArenaBlock *new_block = arena_create_block(capacity);
	if (!new_block)
		return NULL;
	arena->current->next = new_block;
	arena->current = new_block;
	new_block->pos = size;
	return new_block->data;
}

void arena_reset(Arena *arena) {
	if (!arena)
		return;
	for (ArenaBlock *block = arena->head; block; block = block->next) {
		block->pos = 0;
	}
	arena->current = arena->head;
}

void arena_destroy(Arena *arena) {
	if (!arena)
		return;
	ArenaBlock *block = arena->head;
	while (block) {
		ArenaBlock *next = block->next;
		free(block);
		block = next;
	}
	arena->head = NULL;
	arena->current = NULL;
}

void *arena_realloc(Arena *arena, void *ptr, size_t old_size, size_t new_size) {
	if (!arena)
		return NULL;
	if (!ptr)
		return arena_alloc(arena, new_size);
	if (new_size == 0)
		return NULL;
	ArenaBlock *block = arena->current;
	if (block && (unsigned char *)ptr + old_size == (unsigned char *)block->data + block->pos) {
		if (new_size <= old_size) {
			block->pos -= old_size - new_size;
			return ptr;
		}
		size_t extra = new_size - old_size;
		if (block->pos + extra <= block->cap) {
			block->pos += extra;
			return ptr;
		}
	}
	void *new_ptr = arena_alloc(arena, new_size);
	if (!new_ptr)
		return NULL;
	size_t copy_size = old_size < new_size ? old_size : new_size;
	memcpy(new_ptr, ptr, copy_size);
	return new_ptr;
}

void *arr_grow_arena(Arena *arena, void *arr, size_t elemsize, size_t add_len, size_t min_cap) {
	ArrayHeader *old_header = arr ? arr_header(arr) : NULL;
	size_t old_len = old_header ? old_header->len : 0;
	size_t old_cap = old_header ? old_header->cap : 0;
	size_t min_len = old_len + add_len;
	if (min_len > min_cap)
		min_cap = min_len;
	if (min_cap <= old_cap)
		return arr;
	if (min_cap < 2 * old_cap)
		min_cap = 2 * old_cap;
	else if (min_cap < 4)
		min_cap = 4;
	size_t old_total = old_header ? sizeof(ArrayHeader) + old_cap * elemsize : 0;
	size_t new_total = sizeof(ArrayHeader) + min_cap * elemsize;
	ArrayHeader *new_header = arena_realloc(arena, old_header, old_total, new_total);
	if (!new_header)
		return NULL;
	if (!old_header)
		new_header->len = 0;
	new_header->cap = min_cap;
	return (void *)(new_header + 1);
}
/* ------------------------------------------------------------- */
/* Hash map impl                                                   */
/* ------------------------------------------------------------- */

static uint64_t hm_hash_bytes(const void *p, size_t len) {
	const unsigned char *d = p;
	uint64_t h = 1469598103934665603ULL; /* FNV offset basis */
	for (size_t i = 0; i < len; i++) {
		h ^= d[i];
		h *= 1099511628211ULL; /* FNV prime */
	}
	return h;
}

static uint64_t hm_hash_string(const char *s) { return hm_hash_bytes(s, strlen(s)); }

static size_t hm_next_pow2(size_t n) {
	size_t p = 8;
	while (p < n)
		p <<= 1;
	return p;
}

static ptrdiff_t hm_probe(void *map, size_t elemsize, size_t keysize, const void *key, int mode, uint64_t hash,
						  int *out_found) {
	HashHeader *h = hm_header(map);
	size_t mask = h->cap - 1;
	size_t idx = (size_t)hash & mask;
	ptrdiff_t first_tomb = -1;
	size_t probes = 0;

	for (;;) {
		unsigned char state = h->ctrl[idx];

		if (state == HM_EMPTY) {
			*out_found = 0;
			return first_tomb >= 0 ? first_tomb : (ptrdiff_t)idx;
		}

		if (state == HM_TOMBSTONE) {
			if (first_tomb < 0)
				first_tomb = (ptrdiff_t)idx;
		} else {
			unsigned char *slot = (unsigned char *)map + idx * elemsize;
			int match = mode == HM_MODE_STRING ? strcmp(*(char **)slot, *(const char *const *)key) == 0
											   : memcmp(slot, key, keysize) == 0;

			if (match) {
				*out_found = 1;
				return (ptrdiff_t)idx;
			}
		}

		idx = (idx + 1) & mask;
		if (++probes > h->cap) { /* shouldn't happen given load factor; guard anyway */
			*out_found = 0;
			return first_tomb >= 0 ? first_tomb : -1;
		}
	}
}

static void *hm_rehash(Arena *arena, void *map, size_t elemsize, size_t keysize, int mode, size_t new_cap) {
	HashHeader *old_h = map ? hm_header(map) : NULL;
	size_t old_cap = old_h ? old_h->cap : 0;

	void *block = arena_alloc(arena, sizeof(HashHeader) + new_cap * elemsize);
	if (!block)
		return NULL;
	void *new_map = (unsigned char *)block + sizeof(HashHeader);

	unsigned char *new_ctrl = arena_alloc(arena, new_cap);
	if (!new_ctrl)
		return NULL;
	memset(new_ctrl, HM_EMPTY, new_cap);

	HashHeader *new_h = hm_header(new_map);
	new_h->len = 0;
	new_h->cap = new_cap;
	new_h->tombstones = 0;
	new_h->ctrl = new_ctrl;
	new_h->temp = -1;

	for (size_t i = 0; i < old_cap; i++) {
		if (old_h->ctrl[i] != HM_USED)
			continue;

		unsigned char *slot = (unsigned char *)map + i * elemsize;
		uint64_t hash = mode == HM_MODE_STRING ? hm_hash_string(*(char **)slot) : hm_hash_bytes(slot, keysize);

		size_t mask = new_cap - 1;
		size_t idx = (size_t)hash & mask;
		while (new_ctrl[idx] != HM_EMPTY)
			idx = (idx + 1) & mask;

		memcpy((unsigned char *)new_map + idx * elemsize, slot, elemsize);
		new_ctrl[idx] = HM_USED;
		new_h->len++;
	}

	return new_map;
}

void *hm_put_arena(Arena *arena, void *map, size_t elemsize, size_t keysize, const void *key, int mode) {
	HashHeader *h = map ? hm_header(map) : NULL;
	size_t len = h ? h->len : 0;
	size_t cap = h ? h->cap : 0;
	size_t tomb = h ? h->tombstones : 0;

	/* rehash (grow, or just clear tombstone pressure) at 70% load */
	if (cap == 0 || (len + tomb + 1) * 10 > cap * 7) {
		size_t needed = hm_next_pow2((len + 1) * 10 / 7 + 1);
		map = hm_rehash(arena, map, elemsize, keysize, mode, needed);
		if (!map)
			return NULL;
		h = hm_header(map);
	}

	uint64_t hash = mode == HM_MODE_STRING ? hm_hash_string(*(const char *const *)key) : hm_hash_bytes(key, keysize);

	int found = 0;
	ptrdiff_t idx = hm_probe(map, elemsize, keysize, key, mode, hash, &found);

	if (!found) {
		if (h->ctrl[idx] == HM_TOMBSTONE)
			h->tombstones--;
		h->ctrl[idx] = HM_USED;
		h->len++;

		if (mode == HM_MODE_STRING) {
			const char *src = *(const char *const *)key;
			size_t n = strlen(src) + 1;
			char *dup = arena_alloc(arena, n);
			memcpy(dup, src, n);
			*(char **)((unsigned char *)map + idx * elemsize) = dup;
		}
	}

	h->temp = idx;
	return map;
}

ptrdiff_t hmgeti_arena(void *map, size_t elemsize, size_t keysize, const void *key, int mode) {
	if (!map)
		return -1;
	HashHeader *h = hm_header(map);
	if (h->cap == 0) {
		h->temp = -1;
		return -1;
	}

	uint64_t hash = mode == HM_MODE_STRING ? hm_hash_string(*(const char *const *)key) : hm_hash_bytes(key, keysize);

	int found = 0;
	ptrdiff_t idx = hm_probe(map, elemsize, keysize, key, mode, hash, &found);

	h->temp = found ? idx : -1;
	return h->temp;
}

int hmdel_arena(void *map, size_t elemsize, size_t keysize, const void *key, int mode) {
	ptrdiff_t idx = hmgeti_arena(map, elemsize, keysize, key, mode);
	if (idx < 0)
		return 0;

	HashHeader *h = hm_header(map);
	h->ctrl[idx] = HM_TOMBSTONE;
	h->len--;
	h->tombstones++;
	return 1;
}
#endif

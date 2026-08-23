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

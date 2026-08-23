#define ARENA_DS_IMPLEMENTATION
#include "arena_ds.h"
#include <assert.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>

/* ---------------------------------------------------------------------------
   Minimal test harness
   ------------------------------------------------------------------------ */
static int tests_passed = 0;
static int tests_failed = 0;

#define CHECK(cond) do { \
    if (cond) { \
        tests_passed++; \
    } else { \
        tests_failed++; \
        fprintf(stderr, "FAIL: %s:%d: %s\n", __FILE__, __LINE__, #cond); \
    } \
} while (0)

#define CHECK_MSG(cond, msg) do { \
    if (cond) { \
        tests_passed++; \
    } else { \
        tests_failed++; \
        fprintf(stderr, "FAIL: %s:%d: %s\n", __FILE__, __LINE__, msg); \
    } \
} while (0)

/* ---------------------------------------------------------------------------
   Helpers
   ------------------------------------------------------------------------ */
static int is_aligned(void *p, size_t alignment) {
    return ((uintptr_t)p & (alignment - 1)) == 0;
}

/* ---------------------------------------------------------------------------
   Arena tests
   ------------------------------------------------------------------------ */
static void test_arena_basic(void) {
    Arena arena = {0};
    void *p1 = arena_alloc(&arena, 64);
    void *p2 = arena_alloc(&arena, 128);
    void *p3 = arena_alloc(&arena, 32);

    CHECK(p1 != NULL);
    CHECK(p2 != NULL);
    CHECK(p3 != NULL);
    CHECK(p1 != p2);
    CHECK(p2 != p3);
    CHECK(is_aligned(p1, alignof(max_align_t)));
    CHECK(is_aligned(p2, alignof(max_align_t)));
    CHECK(is_aligned(p3, alignof(max_align_t)));
    // No overlap: p1+64 <= p2, p2+128 <= p3 (might be false if block layout is sequential)
    // We can't easily check because alignment padding, but we can check that p3 > p2 and p2 > p1.
    CHECK((char*)p2 > (char*)p1);
    CHECK((char*)p3 > (char*)p2);

    arena_destroy(&arena);
}

static void test_arena_reset(void) {
    Arena arena = {0};
    void *p1 = arena_alloc(&arena, 64);
    void *p2 = arena_alloc(&arena, 128);

    arena_reset(&arena);
    void *p3 = arena_alloc(&arena, 32);
    // After reset, current block pos should be 0, so p3 should point to the start of the first block.
    // Since we reset, p3 may equal p1 (if first block reused) or at least be different from p2.
    CHECK(p3 != NULL);
    // Not guaranteed to equal p1 because of alignment but it should be within the first block.
    // We can just check that we can allocate again.
    void *p4 = arena_alloc(&arena, 64);
    CHECK(p4 != NULL);
    CHECK(p4 != p3);

    arena_destroy(&arena);
}

static void test_arena_destroy(void) {
    Arena arena = {0};
    void *p1 = arena_alloc(&arena, 64);
    CHECK(p1 != NULL);
    arena_destroy(&arena);
    CHECK(arena.head == NULL);
    CHECK(arena.current == NULL);
    // After destroy we can allocate again
    void *p2 = arena_alloc(&arena, 32);
    CHECK(p2 != NULL);
    arena_destroy(&arena);
}

static void test_arena_realloc(void) {
    Arena arena = {0};
    // ptr == NULL -> alloc
    void *p = arena_realloc(&arena, NULL, 0, 64);
    CHECK(p != NULL);
    // realloc in-place (most recent allocation)
    void *p2 = arena_realloc(&arena, p, 64, 128);
    CHECK(p2 == p);  // should be in-place because we're at the end
    // shrink in-place
    void *p3 = arena_realloc(&arena, p2, 128, 32);
    CHECK(p3 == p2);
    // allocate another block to force out-of-place realloc
    void *q = arena_alloc(&arena, 16);
    CHECK(q != NULL);
    // now realloc p3 (which is not the current allocation) -> should copy
    void *p4 = arena_realloc(&arena, p3, 32, 64);
    CHECK(p4 != NULL);
    CHECK(p4 != p3);  // must copy because current block is taken by q
    // new_size == 0 -> returns NULL
    void *p5 = arena_realloc(&arena, p4, 64, 0);
    CHECK(p5 == NULL);
    // old_size doesn't matter for NULL
    void *p6 = arena_realloc(&arena, NULL, 0, 16);
    CHECK(p6 != NULL);
    arena_destroy(&arena);
}

static void test_arena_oversized(void) {
    Arena arena = {0};
    size_t huge = ARENA_DEFAULT_BLOCK_SIZE * 2 + 1;
    void *p = arena_alloc(&arena, huge);
    CHECK(p != NULL);
    // should allocate a dedicated block
    // check that current block has cap at least huge
    CHECK(arena.current->cap >= huge);
    arena_destroy(&arena);
}

/* ---------------------------------------------------------------------------
   Dynamic array tests
   ------------------------------------------------------------------------ */
static void test_dynamic_array(void) {
    Arena arena = {0};
    int *arr = NULL;

    // arrlen on NULL
    CHECK(arrlen(arr) == 0);
    CHECK(arrcap(arr) == 0);

    // push
    for (int i = 0; i < 100; i++) {
        arrpush(&arena, arr, i);
        CHECK(arrlen(arr) == i+1);
    }
    // verify contents
    for (int i = 0; i < 100; i++) {
        CHECK(arr[i] == i);
    }
    // cap should be power-of-two-ish
    CHECK(arrcap(arr) >= 100);

    // pop
    int last = arrpop(arr);
    CHECK(last == 99);
    CHECK(arrlen(arr) == 99);

    // clear
    arrclear(arr);
    CHECK(arrlen(arr) == 0);
    CHECK(arrcap(arr) >= 100);  // capacity retained

    // reserve
    arrreserve(&arena, arr, 200);
    CHECK(arrcap(arr) >= 200);
    CHECK(arrlen(arr) == 0);

    // push after reserve
    arrpush(&arena, arr, 42);
    CHECK(arr[0] == 42);
    CHECK(arrlen(arr) == 1);

    arena_destroy(&arena);
}

/* ---------------------------------------------------------------------------
   Hash map tests (binary keys)
   ------------------------------------------------------------------------ */
static void test_hashmap_binary(void) {
    Arena arena = {0};
    struct { int key; int value; } *map = NULL;

    // empty map
    CHECK(hmlen(map) == 0);
    CHECK(hmgeti(map, 5) == -1);
    CHECK(hmgetp_null(map, 5) == NULL);

    // insert
    hmput(&arena, map, 10, 100);
    CHECK(hmlen(map) == 1);
    CHECK(hmgeti(map, 10) >= 0);
    CHECK(hmget(map, 10) == 100);

    // update
    hmput(&arena, map, 10, 200);
    CHECK(hmlen(map) == 1);
    CHECK(hmget(map, 10) == 200);

    // insert different key
    hmput(&arena, map, 20, 300);
    CHECK(hmlen(map) == 2);
    CHECK(hmget(map, 20) == 300);

    // get_or
    CHECK(hmget_or(map, 30, 999) == 999);
    CHECK(hmget_or(map, 10, 999) == 200);

    // delete
    int deleted = hmdel(map, 10);
    CHECK(deleted == 1);
    CHECK(hmlen(map) == 1);
    CHECK(hmgeti(map, 10) == -1);
    CHECK(hmgetp_null(map, 10) == NULL);

    // delete again
    deleted = hmdel(map, 10);
    CHECK(deleted == 0);

    // delete non-existing
    deleted = hmdel(map, 30);
    CHECK(deleted == 0);

    arena_destroy(&arena);
}

/* ---------------------------------------------------------------------------
   Hash map tests (string keys)
   ------------------------------------------------------------------------ */
static void test_hashmap_string(void) {
    Arena arena = {0};
    struct { char *key; int value; } *map = NULL;

    // insert
    shput(&arena, map, "foo", 10);
    CHECK(shlen(map) == 1);
    CHECK(shgeti(map, "foo") >= 0);
    CHECK(shget(map, "foo") == 10);

    // update
    shput(&arena, map, "foo", 20);
    CHECK(shlen(map) == 1);
    CHECK(shget(map, "foo") == 20);

    // insert another
    shput(&arena, map, "bar", 30);
    CHECK(shlen(map) == 2);
    CHECK(shget(map, "bar") == 30);

    // get_or
    CHECK(shget_or(map, "baz", 99) == 99);

    // delete
    int del = shdel(map, "foo");
    CHECK(del == 1);
    CHECK(shlen(map) == 1);
    CHECK(shgeti(map, "foo") == -1);

    // ensure key duplication (pointer difference)
    char *key = "dup";
    shput(&arena, map, key, 42);
    // The stored key should be a copy, so it is not the same pointer as 'key'
    ptrdiff_t idx = shgeti(map, key);
    CHECK(idx >= 0);
    CHECK(map[idx].key != key);  // duplicated

    // check that copied string content is equal
    CHECK(strcmp(map[idx].key, key) == 0);

    arena_destroy(&arena);
}

/* ---------------------------------------------------------------------------
   Hash map rehash and tombstone tests
   ------------------------------------------------------------------------ */
static void test_hashmap_rehash(void) {
    Arena arena = {0};
    struct { int key; int value; } *map = NULL;

    // Insert many items to trigger rehash
    int N = 1000;
    for (int i = 0; i < N; i++) {
        hmput(&arena, map, i, i*2);
    }
    CHECK(hmlen(map) == N);

    // Verify all
    for (int i = 0; i < N; i++) {
        CHECK(hmget(map, i) == i*2);
    }

    // Delete about half
    for (int i = 0; i < N; i += 2) {
        int deleted = hmdel(map, i);
        CHECK(deleted == 1);
    }
    CHECK(hmlen(map) == N/2);

    // Insert new keys to force tombstone reuse
    for (int i = 0; i < N/2; i++) {
        hmput(&arena, map, i + N, (i+N)*3);
    }
    CHECK(hmlen(map) == N);

    // Verify all (old that weren't deleted and new)
    for (int i = 0; i < N; i++) {
        if (i % 2 == 0) {
            CHECK(hmgeti(map, i) == -1);  // deleted
        } else {
            CHECK(hmget(map, i) == i*2);
        }
    }
    for (int i = 0; i < N/2; i++) {
        CHECK(hmget(map, i + N) == (i+N)*3);
    }

    arena_destroy(&arena);
}

static void test_hashmap_tombstone_reuse(void) {
    Arena arena = {0};
    struct { int key; int value; } *map = NULL;

    // Insert then delete some to create tombstones
    hmput(&arena, map, 1, 10);
    hmput(&arena, map, 2, 20);
    hmput(&arena, map, 3, 30);
    hmdel(map, 2);  // creates tombstone

    // Insert a new key that should occupy the tombstone slot
    hmput(&arena, map, 4, 40);
    // Find index of key 4; it should be the same as where key 2 was.
    ptrdiff_t idx2 = hmgeti(map, 2);
    CHECK(idx2 == -1);
    ptrdiff_t idx4 = hmgeti(map, 4);
    CHECK(idx4 >= 0);
    // We can't guarantee the slot index because of rehash, but we check the value.
    CHECK(hmget(map, 4) == 40);

    // Also check that key 3 is still there
    CHECK(hmget(map, 3) == 30);

    arena_destroy(&arena);
}

/* ---------------------------------------------------------------------------
   Main
   ------------------------------------------------------------------------ */
int main(void) {
    printf("Running arena_ds tests...\n");

    test_arena_basic();
    test_arena_reset();
    test_arena_destroy();
    test_arena_realloc();
    test_arena_oversized();

    test_dynamic_array();

    test_hashmap_binary();
    test_hashmap_string();
    test_hashmap_rehash();
    test_hashmap_tombstone_reuse();

    printf("\nTests passed: %d, failed: %d\n", tests_passed, tests_failed);
    return tests_failed == 0 ? 0 : 1;
}

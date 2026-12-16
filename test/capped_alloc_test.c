/*
 * SPDX-FileCopyrightText: libcbor contributors
 * SPDX-License-Identifier: MIT
 */

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "assertions.h"
#include "cbor.h"

/*
 * Deterministic backing allocator that simulates platform rounding slack
 * (e.g., malloc_usable_size / malloc_size / _msize returning more bytes than
 * requested) on every platform and sanitizer configuration.
 */
#define MOCK_MAX_ALLOCS 256
#define MOCK_DEFAULT_SLACK 16

struct mock_alloc_entry {
  void* ptr;
  size_t usable_size;
};

static struct mock_alloc_entry mock_allocs[MOCK_MAX_ALLOCS];
static size_t mock_alloc_count = 0;
static size_t mock_rounding_slack = MOCK_DEFAULT_SLACK;

static size_t mock_alloc_size(const void* ptr) {
  for (size_t i = 0; i < mock_alloc_count; i++) {
    if (mock_allocs[i].ptr == ptr) return mock_allocs[i].usable_size;
  }
  fail_msg("mock_alloc_size called on untracked pointer");
  return 0;
}

static void* mock_backing_malloc(size_t size) {
  assert_true(mock_alloc_count < MOCK_MAX_ALLOCS);
  void* ptr = malloc(size > 0 ? size : 1);
  if (ptr != NULL) {
    mock_allocs[mock_alloc_count].ptr = ptr;
    mock_allocs[mock_alloc_count].usable_size = size + mock_rounding_slack;
    mock_alloc_count++;
  }
  return ptr;
}

static void* mock_backing_realloc(void* ptr, size_t size) {
  if (ptr == NULL) return mock_backing_malloc(size);
  size_t idx = mock_alloc_count;
  for (size_t i = 0; i < mock_alloc_count; i++) {
    if (mock_allocs[i].ptr == ptr) {
      idx = i;
      break;
    }
  }
  assert_true(idx < mock_alloc_count);
  void* new_ptr = realloc(ptr, size > 0 ? size : 1);
  if (new_ptr != NULL) {
    mock_allocs[idx].ptr = new_ptr;
    mock_allocs[idx].usable_size = size + mock_rounding_slack;
  }
  return new_ptr;
}

static void mock_backing_free(void* ptr) {
  if (ptr != NULL) {
    size_t idx = mock_alloc_count;
    for (size_t i = 0; i < mock_alloc_count; i++) {
      if (mock_allocs[i].ptr == ptr) {
        idx = i;
        break;
      }
    }
    assert_true(idx < mock_alloc_count);
    mock_allocs[idx] = mock_allocs[mock_alloc_count - 1];
    mock_alloc_count--;
  }
  free(ptr);
}

#define TEST_MAX_TOTAL_SIZE 512

#define MAX_TOTAL_SIZE TEST_MAX_TOTAL_SIZE
#define ALLOC_SIZE(ptr) mock_alloc_size(ptr)
#define malloc mock_backing_malloc
#define realloc mock_backing_realloc
#define free mock_backing_free
#define main _capped_alloc_example_main
#define usage _capped_alloc_example_usage

#include "../examples/capped_alloc.c"

#undef usage
#undef main
#undef free
#undef realloc
#undef malloc
#undef ALLOC_SIZE
#undef MAX_TOTAL_SIZE

static int setup_capped_alloc(void** _state _CBOR_UNUSED) {
  allocated_bytes = 0;
  mock_alloc_count = 0;
  mock_rounding_slack = MOCK_DEFAULT_SLACK;
  return 0;
}

static int teardown_capped_alloc(void** _state _CBOR_UNUSED) {
  cbor_set_allocs(malloc, realloc, free);
  assert_size_equal(allocated_bytes, 0);
  assert_size_equal(mock_alloc_count, 0);
  return 0;
}

static void test_malloc_rounding_overshoot_does_not_wrap(
    void** _state _CBOR_UNUSED) {
  /* Request fills the exact budget; rounding slack pushes allocated_bytes past
   * TEST_MAX_TOTAL_SIZE. */
  void* p = capping_malloc(TEST_MAX_TOTAL_SIZE);
  assert_non_null(p);
  assert_size_equal(allocated_bytes, TEST_MAX_TOTAL_SIZE + MOCK_DEFAULT_SLACK);

  /* Must refuse further allocations rather than wrapping unsigned subtraction.
   */
  assert_null(capping_malloc(1));
  assert_null(capping_malloc(0));

  /* Freeing restores the budget and allows new allocations. */
  capping_free(p);
  assert_size_equal(allocated_bytes, 0);

  void* q = capping_malloc(16);
  assert_non_null(q);
  capping_free(q);
}

static void test_realloc_overshoot_does_not_wrap(void** _state _CBOR_UNUSED) {
  void* small = capping_malloc(8);
  assert_non_null(small);
  size_t small_usable = 8 + MOCK_DEFAULT_SLACK; /* 24 */

  /* Make the second allocation overshoot the cap by more than small_usable so
   * other_bytes = allocated_bytes - old_size > TEST_MAX_TOTAL_SIZE. */
  mock_rounding_slack = 64;
  size_t remaining = TEST_MAX_TOTAL_SIZE - small_usable;
  void* big = capping_malloc(remaining);
  assert_non_null(big);
  assert_size_equal(allocated_bytes, TEST_MAX_TOTAL_SIZE + 64);

  /* Both growing and same-size reallocs must be refused while other_bytes
   * already exceeds the cap, as must realloc(NULL, 0). */
  assert_null(capping_realloc(small, 128));
  assert_null(capping_realloc(small, 8));
  assert_null(capping_realloc(NULL, 0));

  capping_free(big);
  capping_free(small);
}

static void test_realloc_within_budget_and_shrink_below_cap(
    void** _state _CBOR_UNUSED) {
  void* a = capping_malloc(100);
  assert_non_null(a);
  size_t a_usable = 100 + MOCK_DEFAULT_SLACK; /* 116 */

  size_t b_req = TEST_MAX_TOTAL_SIZE - a_usable; /* 396 */
  void* b = capping_malloc(b_req);
  assert_non_null(b);
  size_t b_usable = b_req + MOCK_DEFAULT_SLACK; /* 412 */
  assert_size_equal(allocated_bytes, TEST_MAX_TOTAL_SIZE + MOCK_DEFAULT_SLACK);

  /* For `a`, other_bytes == b_usable == 412, leaving 100 bytes of budget. */
  assert_null(capping_realloc(a, 101));

  void* a2 = capping_realloc(a, 64);
  assert_non_null(a2);
  assert_size_equal(allocated_bytes, b_usable + 64 + MOCK_DEFAULT_SLACK);

  capping_free(a2);
  capping_free(b);
}

static void test_cbor_load_respects_cap_after_rounding_overshoot(
    void** _state _CBOR_UNUSED) {
  /* With TEST_MAX_TOTAL_SIZE == 512 and slack == 256, allocating the outer
   * indefinite array and its stack record pushes allocated_bytes past 512 on
   * both 32-bit and 64-bit platforms. Without the wraparound fix, the
   * following 1000-byte byte string would bypass the cap and succeed. */
  mock_rounding_slack = 256;
  cbor_set_allocs(capping_malloc, capping_realloc, capping_free);

  unsigned char input[1 + 3 + 1000 + 1];
  memset(input, 0, sizeof(input));
  input[0] = 0x9F;                 /* indefinite array */
  input[1] = 0x59;                 /* definite byte string, uint16 length */
  input[2] = 0x03;                 /* 1000 >> 8 */
  input[3] = 0xE8;                 /* 1000 & 0xFF */
  input[sizeof(input) - 1] = 0xFF; /* break */

  struct cbor_load_result result;
  cbor_item_t* item = cbor_load(input, sizeof(input), &result);
  assert_null(item);
  assert_int_equal(result.error.code, CBOR_ERR_MEMERROR);
}

int main(void) {
  const struct CMUnitTest tests[] = {
      cmocka_unit_test_setup_teardown(
          test_malloc_rounding_overshoot_does_not_wrap, setup_capped_alloc,
          teardown_capped_alloc),
      cmocka_unit_test_setup_teardown(test_realloc_overshoot_does_not_wrap,
                                      setup_capped_alloc,
                                      teardown_capped_alloc),
      cmocka_unit_test_setup_teardown(
          test_realloc_within_budget_and_shrink_below_cap, setup_capped_alloc,
          teardown_capped_alloc),
      cmocka_unit_test_setup_teardown(
          test_cbor_load_respects_cap_after_rounding_overshoot,
          setup_capped_alloc, teardown_capped_alloc),
  };
  return cmocka_run_group_tests(tests, NULL, NULL);
}

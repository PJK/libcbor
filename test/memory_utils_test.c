/*
 * SPDX-FileCopyrightText: 2014-2026 Pavel Kalvoda <me@pavelkalvoda.com>
 * SPDX-License-Identifier: MIT
 */

#include "cbor/internal/memory_utils.h"
#include <string.h>
#include "assertions.h"

static void test_safe_multiply(void** _state _CBOR_UNUSED) {
  assert_true(_cbor_safe_to_multiply(1, 1));
  assert_true(_cbor_safe_to_multiply(SIZE_MAX, 0));
  assert_true(_cbor_safe_to_multiply(SIZE_MAX, 1));
  assert_false(_cbor_safe_to_multiply(SIZE_MAX, 2));
  assert_false(_cbor_safe_to_multiply(SIZE_MAX, SIZE_MAX));
}

static void test_safe_add(void** _state _CBOR_UNUSED) {
  assert_true(_cbor_safe_to_add(1, 1));
  assert_true(_cbor_safe_to_add(SIZE_MAX - 1, 1));
  assert_true(_cbor_safe_to_add(SIZE_MAX, 0));
  assert_false(_cbor_safe_to_add(SIZE_MAX, 1));
  assert_false(_cbor_safe_to_add(SIZE_MAX, 2));
  assert_false(_cbor_safe_to_add(SIZE_MAX, SIZE_MAX));
  assert_false(_cbor_safe_to_add(SIZE_MAX - 1, SIZE_MAX));
  assert_false(_cbor_safe_to_add(SIZE_MAX - 1, SIZE_MAX - 1));
}

static void test_safe_signalling_add(void** _state _CBOR_UNUSED) {
  assert_size_equal(_cbor_safe_signaling_add(1, 2), 3);
  assert_size_equal(_cbor_safe_signaling_add(0, 1), 0);
  assert_size_equal(_cbor_safe_signaling_add(0, SIZE_MAX), 0);
  assert_size_equal(_cbor_safe_signaling_add(1, SIZE_MAX), 0);
  assert_size_equal(_cbor_safe_signaling_add(1, SIZE_MAX - 1), SIZE_MAX);
}

static void test_realloc_multiple(void** _state _CBOR_UNUSED) {
  unsigned char* data = malloc(1);
  data[0] = 0x2a;

  data = _cbor_realloc_multiple(data, /*item_size=*/1, /*item_count=*/10);
  assert_size_equal(data[0], 0x2a);
  data[9] = 0x2b;  // Sanitizer will stop us if not ok
  free(data);

  assert_null(_cbor_realloc_multiple(NULL, SIZE_MAX, 2));
}

static void test_alloc_multiple(void** _state _CBOR_UNUSED) {
  unsigned char* data =
      _cbor_alloc_multiple(/*item_size=*/1, /*item_count=*/10);
  data[9] = 0x2b;  // Sanitizer will stop us if not ok
  free(data);

  assert_null(_cbor_alloc_multiple(SIZE_MAX, 2));
}

static void test_grown_capacity(void** _state _CBOR_UNUSED) {
  assert_size_equal(_cbor_grown_capacity(0, 10), 1);
  assert_size_equal(_cbor_grown_capacity(1, 2), 2);
  const size_t scaled = (size_t)(4 * CBOR_BUFFER_GROWTH);
  assert_size_equal(_cbor_grown_capacity(4, 1000), scaled > 4 ? scaled : 5);
  assert_size_equal(_cbor_grown_capacity(9, 10), 10);
  assert_size_equal(_cbor_grown_capacity(SIZE_MAX / 2 + 1, SIZE_MAX), SIZE_MAX);
  assert_size_equal(_cbor_grown_capacity(SIZE_MAX - 1, SIZE_MAX), SIZE_MAX);

  // Cannot grow past the limit
  assert_size_equal(_cbor_grown_capacity(10, 10), 0);
  assert_size_equal(_cbor_grown_capacity(11, 10), 0);
  assert_size_equal(_cbor_grown_capacity(SIZE_MAX, SIZE_MAX), 0);

  // Always grows, including when a decimal factor rounds down
  for (size_t capacity = 0; capacity < 1000; capacity++) {
    size_t grown = _cbor_grown_capacity(capacity, 1000);
    assert_true(grown > capacity);
    assert_true(grown <= 1000);
  }
}

int main(void) {
  const struct CMUnitTest tests[] = {
      cmocka_unit_test(test_safe_multiply),
      cmocka_unit_test(test_safe_add),
      cmocka_unit_test(test_safe_signalling_add),
      cmocka_unit_test(test_realloc_multiple),
      cmocka_unit_test(test_alloc_multiple),
      cmocka_unit_test(test_grown_capacity),
  };
  return cmocka_run_group_tests(tests, NULL, NULL);
}

/*
 * SPDX-FileCopyrightText: 2014-2026 Pavel Kalvoda <me@pavelkalvoda.com>
 * SPDX-License-Identifier: MIT
 */

/*
 * Simulates a client compiled with DEBUG and active assertions linking against
 * a libcbor built without DEBUG (e.g., Release or MSVC builds). Inline helpers
 * in cbor/common.h must not pull in Debug-only library symbols.
 */
#ifndef DEBUG
#define DEBUG 1
#endif
#undef NDEBUG

#include "assertions.h"
#include "cbor.h"

static void test_refcount_with_debug_defined(void** _state _CBOR_UNUSED) {
  cbor_item_t* item = cbor_build_uint8(42);
  assert_non_null(item);

  cbor_item_t* ref = cbor_incref(item);
  assert_size_equal(cbor_refcount(item), 2);

  cbor_decref(&ref);
  assert_non_null(ref);
  assert_size_equal(cbor_refcount(item), 1);

  cbor_decref(&item);
  assert_null(item);
}

int main(void) {
  const struct CMUnitTest tests[] = {
      cmocka_unit_test(test_refcount_with_debug_defined),
  };
  return cmocka_run_group_tests(tests, NULL, NULL);
}

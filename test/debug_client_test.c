/*
 * SPDX-FileCopyrightText: libcbor contributors
 * SPDX-License-Identifier: MIT
 */

/*
 * Built like a client's debug build (DEBUG defined, asserts on). The inline
 * functions in cbor/common.h must link even when libcbor was built without
 * DEBUG (Release builds, MSVC).
 */
#ifndef DEBUG
#define DEBUG 1
#endif
#undef NDEBUG

#include "assertions.h"
#include "cbor.h"

static void test_refcounting_in_debug_client(void** _state _CBOR_UNUSED) {
  cbor_item_t* item = cbor_build_uint8(42);
  assert_non_null(item);
  cbor_item_t* reference = cbor_incref(item);
  assert_size_equal(cbor_refcount(item), 2);

  cbor_decref(&reference);
  assert_non_null(reference);
  assert_size_equal(cbor_refcount(item), 1);

  cbor_decref(&item);
  assert_null(item);
}

int main(void) {
  const struct CMUnitTest tests[] = {
      cmocka_unit_test(test_refcounting_in_debug_client),
  };
  return cmocka_run_group_tests(tests, NULL, NULL);
}

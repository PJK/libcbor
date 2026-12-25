/*
 * SPDX-FileCopyrightText: 2014-2026 Pavel Kalvoda <me@pavelkalvoda.com>
 * SPDX-License-Identifier: MIT
 */

#include "assertions.h"
#include "cbor.h"
#include "test_allocator.h"

cbor_item_t *item, *copy, *tmp;

static void test_uints(void** _state _CBOR_UNUSED) {
  item = cbor_build_uint8(10);
  assert_uint8(copy = cbor_copy(item), 10);
  cbor_decref(&item);
  cbor_decref(&copy);

  item = cbor_build_uint16(10);
  assert_uint16(copy = cbor_copy(item), 10);
  cbor_decref(&item);
  cbor_decref(&copy);

  item = cbor_build_uint32(10);
  assert_uint32(copy = cbor_copy(item), 10);
  cbor_decref(&item);
  cbor_decref(&copy);

  item = cbor_build_uint64(10);
  assert_uint64(copy = cbor_copy(item), 10);
  cbor_decref(&item);
  cbor_decref(&copy);
}

static void test_negints(void** _state _CBOR_UNUSED) {
  item = cbor_build_negint8(10);
  assert_true(cbor_get_uint8(copy = cbor_copy(item)) == 10);
  cbor_decref(&item);
  cbor_decref(&copy);

  item = cbor_build_negint16(10);
  assert_true(cbor_get_uint16(copy = cbor_copy(item)) == 10);
  cbor_decref(&item);
  cbor_decref(&copy);

  item = cbor_build_negint32(10);
  assert_true(cbor_get_uint32(copy = cbor_copy(item)) == 10);
  cbor_decref(&item);
  cbor_decref(&copy);

  item = cbor_build_negint64(10);
  assert_true(cbor_get_uint64(copy = cbor_copy(item)) == 10);
  cbor_decref(&item);
  cbor_decref(&copy);
}

static void test_def_bytestring(void** _state _CBOR_UNUSED) {
  item = cbor_build_bytestring((cbor_data) "abc", 3);
  assert_memory_equal(cbor_bytestring_handle(copy = cbor_copy(item)),
                      cbor_bytestring_handle(item), 3);
  cbor_decref(&item);
  cbor_decref(&copy);
}

static void test_indef_bytestring(void** _state _CBOR_UNUSED) {
  item = cbor_new_indefinite_bytestring();
  assert_true(cbor_bytestring_add_chunk(
      item, cbor_move(cbor_build_bytestring((cbor_data) "abc", 3))));
  copy = cbor_copy(item);

  assert_size_equal(cbor_bytestring_chunk_count(item),
                    cbor_bytestring_chunk_count(copy));

  assert_memory_equal(
      cbor_bytestring_handle(cbor_bytestring_chunks_handle(copy)[0]), "abc", 3);
  cbor_decref(&item);
  cbor_decref(&copy);
}

static void test_def_string(void** _state _CBOR_UNUSED) {
  item = cbor_build_string("abc");
  assert_memory_equal(cbor_string_handle(copy = cbor_copy(item)),
                      cbor_string_handle(item), 3);
  cbor_decref(&item);
  cbor_decref(&copy);
}

static void test_indef_string(void** _state _CBOR_UNUSED) {
  item = cbor_new_indefinite_string();
  assert_true(cbor_string_add_chunk(item, cbor_move(cbor_build_string("abc"))));
  copy = cbor_copy(item);

  assert_size_equal(cbor_string_chunk_count(item),
                    cbor_string_chunk_count(copy));

  assert_memory_equal(cbor_string_handle(cbor_string_chunks_handle(copy)[0]),
                      "abc", 3);
  cbor_decref(&item);
  cbor_decref(&copy);
}

static void test_def_array(void** _state _CBOR_UNUSED) {
  item = cbor_new_definite_array(1);
  assert_true(cbor_array_push(item, cbor_move(cbor_build_uint8(42))));

  assert_uint8(tmp = cbor_array_get(copy = cbor_copy(item), 0), 42);
  cbor_decref(&item);
  cbor_decref(&copy);
  cbor_decref(&tmp);
}

static void test_indef_array(void** _state _CBOR_UNUSED) {
  item = cbor_new_indefinite_array();
  assert_true(cbor_array_push(item, cbor_move(cbor_build_uint8(42))));

  assert_uint8(tmp = cbor_array_get(copy = cbor_copy(item), 0), 42);
  cbor_decref(&item);
  cbor_decref(&copy);
  cbor_decref(&tmp);
}

static void test_def_map(void** _state _CBOR_UNUSED) {
  item = cbor_new_definite_map(1);
  assert_true(cbor_map_add(item, (struct cbor_pair){
                                     .key = cbor_move(cbor_build_uint8(42)),
                                     .value = cbor_move(cbor_build_uint8(43)),
                                 }));

  assert_uint8(cbor_map_handle(copy = cbor_copy(item))[0].key, 42);

  cbor_decref(&item);
  cbor_decref(&copy);
}

static void test_indef_map(void** _state _CBOR_UNUSED) {
  item = cbor_new_indefinite_map();
  assert_true(cbor_map_add(item, (struct cbor_pair){
                                     .key = cbor_move(cbor_build_uint8(42)),
                                     .value = cbor_move(cbor_build_uint8(43)),
                                 }));

  assert_uint8(cbor_map_handle(copy = cbor_copy(item))[0].key, 42);

  cbor_decref(&item);
  cbor_decref(&copy);
}

static void test_tag(void** _state _CBOR_UNUSED) {
  item = cbor_build_tag(10, cbor_move(cbor_build_uint8(42)));

  assert_uint8(cbor_move(cbor_tag_item(copy = cbor_copy(item))), 42);

  cbor_decref(&item);
  cbor_decref(&copy);
}

static void test_empty_tag(void** _state _CBOR_UNUSED) {
  item = cbor_new_tag(10);

  copy = cbor_copy(item);
  assert_non_null(copy);
  assert_true(cbor_isa_tag(copy));
  assert_int_equal(cbor_tag_value(copy), 10);
  assert_null(cbor_tag_item(copy));

  cbor_decref(&item);
  cbor_decref(&copy);
}

// Builds [_ tag(10), {tag(11): tag(12)}, tag(13, tag(14))], where tags 10, 11,
// 12, and 14 have no item set.
static cbor_item_t* build_nested_empty_tags(void) {
  cbor_item_t* array = cbor_new_indefinite_array();
  assert_true(cbor_array_push(array, cbor_move(cbor_new_tag(10))));
  cbor_item_t* map = cbor_new_definite_map(1);
  assert_true(cbor_map_add(
      map, (struct cbor_pair){.key = cbor_move(cbor_new_tag(11)),
                              .value = cbor_move(cbor_new_tag(12))}));
  assert_true(cbor_array_push(array, cbor_move(map)));
  assert_true(cbor_array_push(
      array, cbor_move(cbor_build_tag(13, cbor_move(cbor_new_tag(14))))));
  return array;
}

static void test_nested_empty_tags(void** _state _CBOR_UNUSED) {
  item = build_nested_empty_tags();

  copy = cbor_copy(item);
  assert_non_null(copy);
  assert_true(cbor_structurally_equal(item, copy));

  cbor_decref(&item);
  cbor_decref(&copy);
}

static void test_ctrls(void** _state _CBOR_UNUSED) {
  item = cbor_new_null();
  assert_true(cbor_is_null(copy = cbor_copy(item)));
  cbor_decref(&item);
  cbor_decref(&copy);
}

static void test_floats(void** _state _CBOR_UNUSED) {
  item = cbor_build_float2(3.14f);
  assert_true(cbor_float_get_float2(copy = cbor_copy(item)) ==
              cbor_float_get_float2(item));
  cbor_decref(&item);
  cbor_decref(&copy);

  item = cbor_build_float4(3.14f);
  assert_true(cbor_float_get_float4(copy = cbor_copy(item)) ==
              cbor_float_get_float4(item));
  cbor_decref(&item);
  cbor_decref(&copy);

  item = cbor_build_float8(3.14);
  assert_true(cbor_float_get_float8(copy = cbor_copy(item)) ==
              cbor_float_get_float8(item));
  cbor_decref(&item);
  cbor_decref(&copy);
}

static void test_definite_uints(void** _state _CBOR_UNUSED) {
  item = cbor_build_uint8(10);
  assert_uint8(copy = cbor_copy_definite(item), 10);
  cbor_decref(&item);
  cbor_decref(&copy);
}

static void test_definite_negints(void** _state _CBOR_UNUSED) {
  item = cbor_build_negint16(10);
  assert_true(cbor_get_uint16(copy = cbor_copy_definite(item)) == 10);
  cbor_decref(&item);
  cbor_decref(&copy);
}

static void test_definite_bytestring(void** _state _CBOR_UNUSED) {
  item = cbor_build_bytestring((cbor_data) "abc", 3);
  assert_memory_equal(cbor_bytestring_handle(copy = cbor_copy_definite(item)),
                      cbor_bytestring_handle(item), 3);
  cbor_decref(&item);
  cbor_decref(&copy);
}

static void test_definite_indef_bytestring(void** _state _CBOR_UNUSED) {
  item = cbor_new_indefinite_bytestring();
  assert_true(cbor_bytestring_add_chunk(
      item, cbor_move(cbor_build_bytestring((cbor_data) "abc", 3))));

  assert_memory_equal(cbor_bytestring_handle(copy = cbor_copy_definite(item)),
                      "abc", 3);
  assert_true(cbor_isa_bytestring(copy));
  assert_true(cbor_bytestring_is_definite(copy));
  assert_size_equal(cbor_bytestring_length(copy), 3);

  cbor_decref(&item);
  cbor_decref(&copy);
}

static void test_definite_indef_bytestring_chunk_length_overflow(
    void** _state _CBOR_UNUSED) {
  item = cbor_new_indefinite_bytestring();
  assert_true(cbor_bytestring_add_chunk(
      item, cbor_move(cbor_build_bytestring((cbor_data) "a", 1))));
  assert_true(cbor_bytestring_add_chunk(
      item, cbor_move(cbor_build_bytestring((cbor_data) "b", 1))));

  // Simulate overflow: set the first chunk's length to SIZE_MAX so that
  // total_length would wrap around when adding the second chunk's length.
  cbor_bytestring_chunks_handle(item)[0]->metadata.bytestring_metadata.length =
      SIZE_MAX;

  assert_null(cbor_copy_definite(item));

  // Restore the length so cleanup doesn't read out of bounds.
  cbor_bytestring_chunks_handle(item)[0]->metadata.bytestring_metadata.length =
      1;
  cbor_decref(&item);
}

static void test_definite_indef_string_chunk_length_overflow(
    void** _state _CBOR_UNUSED) {
  item = cbor_new_indefinite_string();
  assert_true(cbor_string_add_chunk(item, cbor_move(cbor_build_string("a"))));
  assert_true(cbor_string_add_chunk(item, cbor_move(cbor_build_string("b"))));

  // Simulate overflow: set the first chunk's length to SIZE_MAX.
  cbor_string_chunks_handle(item)[0]->metadata.string_metadata.length =
      SIZE_MAX;

  assert_null(cbor_copy_definite(item));

  // Restore the length so cleanup doesn't read out of bounds.
  cbor_string_chunks_handle(item)[0]->metadata.string_metadata.length = 1;
  cbor_decref(&item);
}

static void test_definite_bytestring_alloc_failure(void** _state _CBOR_UNUSED) {
  item = cbor_new_indefinite_bytestring();
  assert_true(cbor_bytestring_add_chunk(
      item, cbor_move(cbor_build_bytestring((cbor_data) "abc", 3))));

  WITH_FAILING_MALLOC({ assert_null(cbor_copy_definite(item)); });
  assert_size_equal(cbor_refcount(item), 1);

  cbor_decref(&item);
}

static void test_definite_bytestring_item_alloc_failure(
    void** _state _CBOR_UNUSED) {
  item = cbor_new_indefinite_bytestring();
  assert_true(cbor_bytestring_add_chunk(
      item, cbor_move(cbor_build_bytestring((cbor_data) "abc", 3))));

  // combined_data malloc succeeds, cbor_new_definite_bytestring fails
  WITH_MOCK_MALLOC({ assert_null(cbor_copy_definite(item)); }, 2, MALLOC,
                   MALLOC_FAIL);
  assert_size_equal(cbor_refcount(item), 1);

  cbor_decref(&item);
}

static void test_definite_string(void** _state _CBOR_UNUSED) {
  item = cbor_build_string("abc");
  assert_memory_equal(cbor_string_handle(copy = cbor_copy_definite(item)),
                      cbor_string_handle(item), 3);
  cbor_decref(&item);
  cbor_decref(&copy);
}

static void test_definite_indef_string(void** _state _CBOR_UNUSED) {
  item = cbor_new_indefinite_string();
  assert_true(cbor_string_add_chunk(item, cbor_move(cbor_build_string("abc"))));

  assert_memory_equal(cbor_string_handle(copy = cbor_copy_definite(item)),
                      "abc", 3);
  assert_true(cbor_isa_string(copy));
  assert_true(cbor_string_is_definite(copy));
  assert_size_equal(cbor_string_length(copy), 3);

  cbor_decref(&item);
  cbor_decref(&copy);
}

static void test_definite_string_alloc_failure(void** _state _CBOR_UNUSED) {
  item = cbor_new_indefinite_string();
  assert_true(cbor_string_add_chunk(item, cbor_move(cbor_build_string("abc"))));

  WITH_FAILING_MALLOC({ assert_null(cbor_copy_definite(item)); });
  assert_size_equal(cbor_refcount(item), 1);

  cbor_decref(&item);
}

static void test_definite_string_item_alloc_failure(
    void** _state _CBOR_UNUSED) {
  item = cbor_new_indefinite_string();
  assert_true(cbor_string_add_chunk(item, cbor_move(cbor_build_string("abc"))));

  // combined_data malloc succeeds, cbor_new_definite_string fails
  WITH_MOCK_MALLOC({ assert_null(cbor_copy_definite(item)); }, 2, MALLOC,
                   MALLOC_FAIL);
  assert_size_equal(cbor_refcount(item), 1);

  cbor_decref(&item);
}

static void test_definite_array(void** _state _CBOR_UNUSED) {
  item = cbor_new_definite_array(1);
  assert_true(cbor_array_push(item, cbor_move(cbor_build_uint8(42))));

  copy = cbor_copy_definite(item);
  assert_true(cbor_isa_array(copy));
  assert_true(cbor_array_is_definite(copy));
  assert_size_equal(cbor_array_size(copy), 1);
  assert_uint8(tmp = cbor_array_get(copy, 0), 42);

  cbor_decref(&item);
  cbor_decref(&copy);
  cbor_decref(&tmp);
}

static void test_definite_indef_array(void** _state _CBOR_UNUSED) {
  item = cbor_new_indefinite_array();
  assert_true(cbor_array_push(item, cbor_move(cbor_build_uint8(42))));

  copy = cbor_copy_definite(item);
  assert_true(cbor_isa_array(copy));
  assert_true(cbor_array_is_definite(copy));
  assert_uint8(tmp = cbor_array_get(copy, 0), 42);

  cbor_decref(&item);
  cbor_decref(&copy);
  cbor_decref(&tmp);
}

static void test_definite_indef_array_nested(void** _state _CBOR_UNUSED) {
  item = cbor_new_indefinite_array();
  cbor_item_t* nested_array = cbor_new_indefinite_array();
  assert_true(cbor_array_push(item, cbor_move(nested_array)));

  copy = cbor_copy_definite(item);
  assert_true(cbor_isa_array(copy));
  assert_true(cbor_array_is_definite(copy));
  assert_size_equal(cbor_array_size(copy), 1);

  tmp = cbor_array_get(copy, 0);
  assert_true(cbor_isa_array(tmp));
  assert_true(cbor_array_is_definite(tmp));
  assert_size_equal(cbor_array_size(tmp), 0);

  cbor_decref(&item);
  cbor_decref(&copy);
  cbor_decref(&tmp);
}

static void test_definite_array_alloc_failure(void** _state _CBOR_UNUSED) {
  item = cbor_new_indefinite_array();
  assert_true(cbor_array_push(item, cbor_move(cbor_build_uint8(42))));

  WITH_FAILING_MALLOC({ assert_null(cbor_copy_definite(item)); });
  assert_size_equal(cbor_refcount(item), 1);

  cbor_decref(&item);
}

static void test_definite_array_item_alloc_failure(void** _state _CBOR_UNUSED) {
  item = cbor_new_indefinite_array();
  assert_true(cbor_array_push(item, cbor_move(cbor_build_uint8(42))));

  WITH_MOCK_MALLOC({ assert_null(cbor_copy_definite(item)); }, 3,
                   // New array, new array data, item copy
                   MALLOC, MALLOC, MALLOC_FAIL);

  assert_size_equal(cbor_refcount(item), 1);

  cbor_decref(&item);
}

static void test_definite_map(void** _state _CBOR_UNUSED) {
  item = cbor_new_definite_map(1);
  assert_true(cbor_map_add(item, (struct cbor_pair){
                                     .key = cbor_move(cbor_build_uint8(42)),
                                     .value = cbor_move(cbor_build_uint8(43)),
                                 }));

  copy = cbor_copy_definite(item);
  assert_true(cbor_isa_map(copy));
  assert_true(cbor_map_is_definite(copy));
  assert_size_equal(cbor_map_size(copy), 1);
  assert_uint8(cbor_map_handle(copy)[0].key, 42);

  cbor_decref(&item);
  cbor_decref(&copy);
}

static void test_definite_indef_map(void** _state _CBOR_UNUSED) {
  item = cbor_new_indefinite_map();
  assert_true(cbor_map_add(item, (struct cbor_pair){
                                     .key = cbor_move(cbor_build_uint8(42)),
                                     .value = cbor_move(cbor_build_uint8(43)),
                                 }));

  copy = cbor_copy_definite(item);
  assert_true(cbor_isa_map(copy));
  assert_true(cbor_map_is_definite(copy));
  assert_size_equal(cbor_map_size(copy), 1);
  assert_uint8(cbor_map_handle(copy)[0].key, 42);

  cbor_decref(&item);
  cbor_decref(&copy);
}

static void test_definite_indef_map_nested(void** _state _CBOR_UNUSED) {
  item = cbor_new_indefinite_map();
  cbor_item_t* key = cbor_new_indefinite_array();
  cbor_item_t* value = cbor_new_indefinite_array();
  assert_true(cbor_map_add(item, (struct cbor_pair){
                                     .key = cbor_move(key),
                                     .value = cbor_move(value),
                                 }));

  copy = cbor_copy_definite(item);
  assert_true(cbor_isa_map(copy));
  assert_true(cbor_map_is_definite(copy));
  assert_size_equal(cbor_map_size(copy), 1);

  assert_true(cbor_isa_array(cbor_map_handle(copy)[0].key));
  assert_true(cbor_array_is_definite(cbor_map_handle(copy)[0].key));
  assert_size_equal(cbor_array_size(cbor_map_handle(copy)[0].key), 0);

  assert_true(cbor_isa_array(cbor_map_handle(copy)[0].value));
  assert_true(cbor_array_is_definite(cbor_map_handle(copy)[0].value));
  assert_size_equal(cbor_array_size(cbor_map_handle(copy)[0].value), 0);

  cbor_decref(&item);
  cbor_decref(&copy);
}

static void test_definite_map_alloc_failure(void** _state _CBOR_UNUSED) {
  item = cbor_new_indefinite_map();
  assert_true(cbor_map_add(item, (struct cbor_pair){
                                     .key = cbor_move(cbor_build_uint8(42)),
                                     .value = cbor_move(cbor_build_uint8(43)),
                                 }));

  WITH_FAILING_MALLOC({ assert_null(cbor_copy_definite(item)); });
  assert_size_equal(cbor_refcount(item), 1);

  cbor_decref(&item);
}

static void test_definite_map_key_alloc_failure(void** _state _CBOR_UNUSED) {
  item = cbor_new_indefinite_map();
  assert_true(cbor_map_add(item, (struct cbor_pair){
                                     .key = cbor_move(cbor_build_uint8(42)),
                                     .value = cbor_move(cbor_build_uint8(43)),
                                 }));

  WITH_MOCK_MALLOC({ assert_null(cbor_copy_definite(item)); }, 3,
                   // New map, map data, key copy
                   MALLOC, MALLOC, MALLOC_FAIL);

  assert_size_equal(cbor_refcount(item), 1);

  cbor_decref(&item);
}

static void test_definite_map_value_alloc_failure(void** _state _CBOR_UNUSED) {
  item = cbor_new_indefinite_map();
  assert_true(cbor_map_add(item, (struct cbor_pair){
                                     .key = cbor_move(cbor_build_uint8(42)),
                                     .value = cbor_move(cbor_build_uint8(43)),
                                 }));

  WITH_MOCK_MALLOC({ assert_null(cbor_copy_definite(item)); }, 4,
                   // New map, map data, key copy, value copy
                   MALLOC, MALLOC, MALLOC, MALLOC_FAIL);

  assert_size_equal(cbor_refcount(item), 1);

  cbor_decref(&item);
}

static void test_definite_tag(void** _state _CBOR_UNUSED) {
  item = cbor_build_tag(10, cbor_move(cbor_build_uint8(42)));

  copy = cbor_copy_definite(item);
  assert_uint8(tmp = cbor_tag_item(copy), 42);

  cbor_decref(&item);
  cbor_decref(&copy);
  cbor_decref(&tmp);
}

static void test_definite_empty_tag(void** _state _CBOR_UNUSED) {
  item = cbor_new_tag(10);

  copy = cbor_copy_definite(item);
  assert_non_null(copy);
  assert_true(cbor_isa_tag(copy));
  assert_int_equal(cbor_tag_value(copy), 10);
  assert_null(cbor_tag_item(copy));

  cbor_decref(&item);
  cbor_decref(&copy);
}

static void test_definite_nested_empty_tags(void** _state _CBOR_UNUSED) {
  item = build_nested_empty_tags();

  copy = cbor_copy_definite(item);
  assert_non_null(copy);
  assert_true(cbor_array_is_definite(copy));
  assert_size_equal(cbor_array_size(copy), cbor_array_size(item));
  for (size_t i = 0; i < cbor_array_size(item); i++) {
    assert_true(cbor_structurally_equal(cbor_array_handle(item)[i],
                                        cbor_array_handle(copy)[i]));
  }

  cbor_decref(&item);
  cbor_decref(&copy);
}

static void test_definite_tag_nested(void** _state _CBOR_UNUSED) {
  item = cbor_build_tag(10, cbor_move(cbor_new_indefinite_array()));

  copy = cbor_copy_definite(item);
  assert_true(cbor_isa_tag(copy));

  tmp = cbor_tag_item(copy);
  assert_true(cbor_isa_array(tmp));
  assert_true(cbor_array_is_definite(tmp));
  assert_size_equal(cbor_array_size(tmp), 0);

  cbor_decref(&item);
  cbor_decref(&copy);
  cbor_decref(&tmp);
}

static void test_definite_tag_alloc_failure(void** _state _CBOR_UNUSED) {
  item = cbor_build_tag(10, cbor_move(cbor_build_uint8(42)));

  WITH_FAILING_MALLOC({ assert_null(cbor_copy_definite(item)); });
  assert_size_equal(cbor_refcount(item), 1);

  cbor_decref(&item);
}

static void test_definite_ctrls(void** _state _CBOR_UNUSED) {
  item = cbor_new_null();
  assert_true(cbor_is_null(copy = cbor_copy_definite(item)));
  cbor_decref(&item);
  cbor_decref(&copy);
}

static void test_definite_floats(void** _state _CBOR_UNUSED) {
  item = cbor_build_float2(3.14f);
  assert_true(cbor_float_get_float2(copy = cbor_copy_definite(item)) ==
              cbor_float_get_float2(item));
  cbor_decref(&item);
  cbor_decref(&copy);

  item = cbor_build_float4(3.14f);
  assert_true(cbor_float_get_float4(copy = cbor_copy_definite(item)) ==
              cbor_float_get_float4(item));
  cbor_decref(&item);
  cbor_decref(&copy);

  item = cbor_build_float8(3.14);
  assert_true(cbor_float_get_float8(copy = cbor_copy_definite(item)) ==
              cbor_float_get_float8(item));
  cbor_decref(&item);
  cbor_decref(&copy);
}

static void test_alloc_failure_simple(void** _state _CBOR_UNUSED) {
  item = cbor_build_uint8(10);

  WITH_FAILING_MALLOC({ assert_null(cbor_copy(item)); });
  assert_size_equal(cbor_refcount(item), 1);

  cbor_decref(&item);
}

static void test_negint8_alloc_failure(void** _state _CBOR_UNUSED) {
  item = cbor_build_negint8(10);
  WITH_FAILING_MALLOC({ assert_null(cbor_copy(item)); });
  assert_size_equal(cbor_refcount(item), 1);
  cbor_decref(&item);
}

static void test_negint16_alloc_failure(void** _state _CBOR_UNUSED) {
  item = cbor_build_negint16(10);
  WITH_FAILING_MALLOC({ assert_null(cbor_copy(item)); });
  assert_size_equal(cbor_refcount(item), 1);
  cbor_decref(&item);
}

static void test_negint32_alloc_failure(void** _state _CBOR_UNUSED) {
  item = cbor_build_negint32(10);
  WITH_FAILING_MALLOC({ assert_null(cbor_copy(item)); });
  assert_size_equal(cbor_refcount(item), 1);
  cbor_decref(&item);
}

static void test_negint64_alloc_failure(void** _state _CBOR_UNUSED) {
  item = cbor_build_negint64(10);
  WITH_FAILING_MALLOC({ assert_null(cbor_copy(item)); });
  assert_size_equal(cbor_refcount(item), 1);
  cbor_decref(&item);
}

// The copy stores its traversal state in unfinished arrays and maps
static void assert_no_traversal_state(cbor_item_t* it) {
  assert_size_equal(cbor_refcount(it), 1);
  if (cbor_isa_array(it)) {
    assert_size_equal(cbor_array_allocated(it), cbor_array_size(it));
    for (size_t i = 0; i < cbor_array_size(it); i++) {
      assert_no_traversal_state(cbor_array_handle(it)[i]);
    }
  } else if (cbor_isa_map(it)) {
    assert_size_equal(cbor_map_allocated(it), cbor_map_size(it));
    for (size_t i = 0; i < cbor_map_size(it); i++) {
      assert_no_traversal_state(cbor_map_handle(it)[i].key);
      assert_no_traversal_state(cbor_map_handle(it)[i].value);
    }
  } else if (cbor_isa_tag(it)) {
    assert_no_traversal_state(it->metadata.tag_metadata.tagged_item);
  }
}

static void test_no_traversal_state_in_copy(void** _state _CBOR_UNUSED) {
  // Nested containers as first, middle, and last children, keys, and values,
  // both definite and indefinite, some of them tagged or empty
  unsigned char data[] = {
      0x9F, 0x83, 0x81, 0x01, 0xC1, 0x82, 0x02, 0x80, 0x03,        // Array
      0xA2, 0x82, 0x04, 0x05, 0x9F, 0x06, 0xFF, 0xA0, 0x81, 0x07,  // Map
      0xBF, 0xC2, 0xBF, 0x08, 0x81, 0x09, 0xFF, 0x0A, 0xBF, 0xFF,
      0x81, 0x9F, 0xFF, 0xFF,  // Indefinite map
      0x0B, 0xFF};
  struct cbor_load_result load_result;
  item = cbor_load(data, sizeof(data), &load_result);
  assert_non_null(item);
  assert_size_equal(load_result.read, sizeof(data));

  cbor_item_t* (*copy_functions[])(cbor_item_t*) = {cbor_copy,
                                                    cbor_copy_definite};
  for (size_t i = 0; i < 2; i++) {
    copy = copy_functions[i](item);
    assert_non_null(copy);
    assert_true(cbor_structurally_equal(item, copy) == (i == 0));
    assert_no_traversal_state(copy);
    cbor_decref(&copy);
  }

  copy = cbor_copy(item);
  assert_non_null(copy);
  assert_true(cbor_array_push(copy, cbor_move(cbor_build_uint8(1))));
  assert_size_equal(cbor_array_size(copy), cbor_array_size(item) + 1);
  cbor_decref(&copy);
  cbor_decref(&item);
}

static void test_string_codepoint_count(void** _state _CBOR_UNUSED) {
  const char* strings[] = {"", "abc", "\xC5\x99\xC3\xA1", "\xFF"};
  for (size_t i = 0; i < 4; i++) {
    item = cbor_build_string(strings[i]);
    copy = cbor_copy(item);
    assert_non_null(copy);
    assert_size_equal(cbor_string_length(copy), cbor_string_length(item));
    assert_size_equal(cbor_string_codepoint_count(copy),
                      cbor_string_codepoint_count(item));
    cbor_decref(&copy);
    cbor_decref(&item);
  }
}

static void test_bytestring_alloc_failure(void** _state _CBOR_UNUSED) {
  item = cbor_new_indefinite_bytestring();
  assert_true(cbor_bytestring_add_chunk(
      item, cbor_move(cbor_build_bytestring((cbor_data) "abc", 3))));

  WITH_FAILING_MALLOC({ assert_null(cbor_copy(item)); });
  assert_size_equal(cbor_refcount(item), 1);

  cbor_decref(&item);
}

static void test_bytestring_chunk_alloc_failure(void** _state _CBOR_UNUSED) {
  item = cbor_new_indefinite_bytestring();
  assert_true(cbor_bytestring_add_chunk(
      item, cbor_move(cbor_build_bytestring((cbor_data) "abc", 3))));

  WITH_MOCK_MALLOC({ assert_null(cbor_copy(item)); }, 2, MALLOC, MALLOC_FAIL);
  WITH_MOCK_MALLOC({ assert_null(cbor_copy(item)); }, 3, MALLOC, MALLOC,
                   MALLOC_FAIL);
  assert_size_equal(cbor_refcount(item), 1);

  cbor_decref(&item);
}

static void test_bytestring_chunk_data_alloc_failure(
    void** _state _CBOR_UNUSED) {
  item = cbor_new_indefinite_bytestring();
  assert_true(cbor_bytestring_add_chunk(
      item, cbor_move(cbor_build_bytestring((cbor_data) "abc", 3))));

  WITH_MOCK_MALLOC({ assert_null(cbor_copy(item)); }, 5,
                   // New indef string, cbor_indefinite_string_data,
                   // cbor_indefinite_string_data.chunks, chunk item, chunk data
                   MALLOC, MALLOC, MALLOC, MALLOC, MALLOC_FAIL);
  assert_size_equal(cbor_refcount(item), 1);

  cbor_decref(&item);
}

static void test_bytestring_second_chunk_alloc_failure(
    void** _state _CBOR_UNUSED) {
  item = cbor_new_indefinite_bytestring();
  assert_true(cbor_bytestring_add_chunk(
      item, cbor_move(cbor_build_bytestring((cbor_data) "abc", 3))));
  assert_true(cbor_bytestring_add_chunk(
      item, cbor_move(cbor_build_bytestring((cbor_data) "def", 3))));

  WITH_MOCK_MALLOC({ assert_null(cbor_copy(item)); }, 6,
                   // New indef string, cbor_indefinite_string_data,
                   // cbor_indefinite_string_data.chunks, chunk item, chunk data,
                   // second chunk item
                   MALLOC, MALLOC, MALLOC, MALLOC, MALLOC, MALLOC_FAIL);
  assert_size_equal(cbor_refcount(item), 1);

  cbor_decref(&item);
}

static void test_string_alloc_failure(void** _state _CBOR_UNUSED) {
  item = cbor_new_indefinite_string();
  assert_true(cbor_string_add_chunk(item, cbor_move(cbor_build_string("abc"))));

  WITH_FAILING_MALLOC({ assert_null(cbor_copy(item)); });
  assert_size_equal(cbor_refcount(item), 1);

  cbor_decref(&item);
}

static void test_string_chunk_alloc_failure(void** _state _CBOR_UNUSED) {
  item = cbor_new_indefinite_string();
  assert_true(cbor_string_add_chunk(item, cbor_move(cbor_build_string("abc"))));

  WITH_MOCK_MALLOC({ assert_null(cbor_copy(item)); }, 2, MALLOC, MALLOC_FAIL);
  WITH_MOCK_MALLOC({ assert_null(cbor_copy(item)); }, 3, MALLOC, MALLOC,
                   MALLOC_FAIL);
  assert_size_equal(cbor_refcount(item), 1);

  cbor_decref(&item);
}

static void test_string_chunk_data_alloc_failure(void** _state _CBOR_UNUSED) {
  item = cbor_new_indefinite_string();
  assert_true(cbor_string_add_chunk(item, cbor_move(cbor_build_string("abc"))));

  WITH_MOCK_MALLOC({ assert_null(cbor_copy(item)); }, 5,
                   // New indef string, cbor_indefinite_string_data,
                   // cbor_indefinite_string_data.chunks, chunk item, chunk data
                   MALLOC, MALLOC, MALLOC, MALLOC, MALLOC_FAIL);
  assert_size_equal(cbor_refcount(item), 1);

  cbor_decref(&item);
}

static void test_string_second_chunk_alloc_failure(void** _state _CBOR_UNUSED) {
  item = cbor_new_indefinite_string();
  assert_true(cbor_string_add_chunk(item, cbor_move(cbor_build_string("abc"))));
  assert_true(cbor_string_add_chunk(item, cbor_move(cbor_build_string("def"))));

  WITH_MOCK_MALLOC({ assert_null(cbor_copy(item)); }, 6,
                   // New indef string, cbor_indefinite_string_data,
                   // cbor_indefinite_string_data.chunks, chunk item, chunk data,
                   // second chunk item
                   MALLOC, MALLOC, MALLOC, MALLOC, MALLOC, MALLOC_FAIL);
  assert_size_equal(cbor_refcount(item), 1);

  cbor_decref(&item);
}

static void test_array_alloc_failure(void** _state _CBOR_UNUSED) {
  item = cbor_new_indefinite_array();
  assert_true(cbor_array_push(item, cbor_move(cbor_build_uint8(42))));

  WITH_FAILING_MALLOC({ assert_null(cbor_copy(item)); });
  assert_size_equal(cbor_refcount(item), 1);

  cbor_decref(&item);
}

static void test_array_data_alloc_failure(void** _state _CBOR_UNUSED) {
  item = cbor_new_indefinite_array();
  assert_true(cbor_array_push(item, cbor_move(cbor_build_uint8(42))));

  WITH_MOCK_MALLOC({ assert_null(cbor_copy(item)); }, 2,
                   // New array, array data
                   MALLOC, MALLOC_FAIL);

  assert_size_equal(cbor_refcount(item), 1);

  cbor_decref(&item);
}

static void test_array_item_alloc_failure(void** _state _CBOR_UNUSED) {
  item = cbor_new_indefinite_array();
  assert_true(cbor_array_push(item, cbor_move(cbor_build_uint8(42))));

  WITH_MOCK_MALLOC({ assert_null(cbor_copy(item)); }, 3,
                   // New array, array data, item copy
                   MALLOC, MALLOC, MALLOC_FAIL);

  assert_size_equal(cbor_refcount(item), 1);

  cbor_decref(&item);
}

static void test_array_second_item_alloc_failure(void** _state _CBOR_UNUSED) {
  item = cbor_new_indefinite_array();
  assert_true(cbor_array_push(item, cbor_move(cbor_build_uint8(42))));
  assert_true(cbor_array_push(item, cbor_move(cbor_build_uint8(43))));

  WITH_MOCK_MALLOC({ assert_null(cbor_copy(item)); }, 4,
                   // New array, array data, item copy, second item copy
                   MALLOC, MALLOC, MALLOC, MALLOC_FAIL);

  assert_size_equal(cbor_refcount(item), 1);

  cbor_decref(&item);
}

static void test_map_alloc_failure(void** _state _CBOR_UNUSED) {
  item = cbor_new_indefinite_map();
  assert_true(
      cbor_map_add(item, (struct cbor_pair){cbor_move(cbor_build_uint8(42)),
                                            cbor_move(cbor_build_bool(true))}));

  WITH_FAILING_MALLOC({ assert_null(cbor_copy(item)); });
  assert_size_equal(cbor_refcount(item), 1);

  cbor_decref(&item);
}

static void test_map_data_alloc_failure(void** _state _CBOR_UNUSED) {
  item = cbor_new_indefinite_map();
  assert_true(
      cbor_map_add(item, (struct cbor_pair){cbor_move(cbor_build_uint8(42)),
                                            cbor_move(cbor_build_bool(true))}));

  WITH_MOCK_MALLOC({ assert_null(cbor_copy(item)); }, 2,
                   // New map, map data
                   MALLOC, MALLOC_FAIL);
  assert_size_equal(cbor_refcount(item), 1);

  cbor_decref(&item);
}

static void test_map_value_alloc_failure(void** _state _CBOR_UNUSED) {
  item = cbor_new_indefinite_map();
  assert_true(
      cbor_map_add(item, (struct cbor_pair){cbor_move(cbor_build_uint8(42)),
                                            cbor_move(cbor_build_bool(true))}));

  WITH_MOCK_MALLOC({ assert_null(cbor_copy(item)); }, 4,
                   // New map, map data, key copy, value copy
                   MALLOC, MALLOC, MALLOC, MALLOC_FAIL);
  assert_size_equal(cbor_refcount(item), 1);

  cbor_decref(&item);
}

static void test_map_key_alloc_failure(void** _state _CBOR_UNUSED) {
  item = cbor_new_indefinite_map();
  assert_true(
      cbor_map_add(item, (struct cbor_pair){cbor_move(cbor_build_uint8(42)),
                                            cbor_move(cbor_build_bool(true))}));

  WITH_MOCK_MALLOC({ assert_null(cbor_copy(item)); }, 3,
                   // New map, map data, key copy
                   MALLOC, MALLOC, MALLOC_FAIL);
  assert_size_equal(cbor_refcount(item), 1);

  cbor_decref(&item);
}

static void test_map_second_key_failure(void** _state _CBOR_UNUSED) {
  item = cbor_new_indefinite_map();
  assert_true(
      cbor_map_add(item, (struct cbor_pair){cbor_move(cbor_build_uint8(42)),
                                            cbor_move(cbor_build_bool(true))}));
  assert_true(cbor_map_add(
      item, (struct cbor_pair){cbor_move(cbor_build_uint8(43)),
                               cbor_move(cbor_build_bool(false))}));

  WITH_MOCK_MALLOC({ assert_null(cbor_copy(item)); }, 5,
                   // New map, map data, key copy, value copy, second key copy
                   MALLOC, MALLOC, MALLOC, MALLOC, MALLOC_FAIL);
  assert_size_equal(cbor_refcount(item), 1);

  cbor_decref(&item);
}

static void test_empty_tag_alloc_failure(void** _state _CBOR_UNUSED) {
  item = cbor_new_tag(1);

  WITH_FAILING_MALLOC({ assert_null(cbor_copy(item)); });
  assert_size_equal(cbor_refcount(item), 1);
  WITH_FAILING_MALLOC({ assert_null(cbor_copy_definite(item)); });
  assert_size_equal(cbor_refcount(item), 1);

  cbor_decref(&item);
}

static void test_nested_empty_tag_alloc_failure(void** _state _CBOR_UNUSED) {
  item = cbor_build_tag(1, cbor_move(cbor_new_tag(2)));

  WITH_MOCK_MALLOC({ assert_null(cbor_copy(item)); }, 1,
                   // Inner tag
                   MALLOC_FAIL);
  WITH_MOCK_MALLOC({ assert_null(cbor_copy(item)); }, 2,
                   // Inner tag, outer tag
                   MALLOC, MALLOC_FAIL);
  WITH_MOCK_MALLOC({ assert_null(cbor_copy_definite(item)); }, 1,
                   // Inner tag
                   MALLOC_FAIL);
  WITH_MOCK_MALLOC({ assert_null(cbor_copy_definite(item)); }, 2,
                   // Inner tag, outer tag
                   MALLOC, MALLOC_FAIL);
  assert_size_equal(cbor_refcount(item), 1);

  cbor_decref(&item);
}

static void test_tag_item_alloc_failure(void** _state _CBOR_UNUSED) {
  item = cbor_build_tag(1, cbor_move(cbor_build_uint8(42)));

  WITH_FAILING_MALLOC({ assert_null(cbor_copy(item)); });
  assert_size_equal(cbor_refcount(item), 1);

  cbor_decref(&item);
}

static void test_tag_alloc_failure(void** _state _CBOR_UNUSED) {
  item = cbor_build_tag(1, cbor_move(cbor_build_uint8(42)));

  WITH_MOCK_MALLOC({ assert_null(cbor_copy(item)); }, 2,
                   // Item copy, tag
                   MALLOC, MALLOC_FAIL);
  assert_size_equal(cbor_refcount(item), 1);

  cbor_decref(&item);
}

int main(void) {
  const struct CMUnitTest tests[] = {
      cmocka_unit_test(test_uints),
      cmocka_unit_test(test_negints),
      cmocka_unit_test(test_def_bytestring),
      cmocka_unit_test(test_indef_bytestring),
      cmocka_unit_test(test_def_string),
      cmocka_unit_test(test_indef_string),
      cmocka_unit_test(test_def_array),
      cmocka_unit_test(test_indef_array),
      cmocka_unit_test(test_def_map),
      cmocka_unit_test(test_indef_map),
      cmocka_unit_test(test_tag),
      cmocka_unit_test(test_empty_tag),
      cmocka_unit_test(test_nested_empty_tags),
      cmocka_unit_test(test_ctrls),
      cmocka_unit_test(test_floats),
      cmocka_unit_test(test_alloc_failure_simple),
      cmocka_unit_test(test_negint8_alloc_failure),
      cmocka_unit_test(test_negint16_alloc_failure),
      cmocka_unit_test(test_negint32_alloc_failure),
      cmocka_unit_test(test_negint64_alloc_failure),
      cmocka_unit_test(test_no_traversal_state_in_copy),
      cmocka_unit_test(test_string_codepoint_count),
      cmocka_unit_test(test_bytestring_alloc_failure),
      cmocka_unit_test(test_bytestring_chunk_alloc_failure),
      cmocka_unit_test(test_bytestring_chunk_data_alloc_failure),
      cmocka_unit_test(test_bytestring_second_chunk_alloc_failure),
      cmocka_unit_test(test_string_alloc_failure),
      cmocka_unit_test(test_string_chunk_alloc_failure),
      cmocka_unit_test(test_string_chunk_data_alloc_failure),
      cmocka_unit_test(test_string_second_chunk_alloc_failure),
      cmocka_unit_test(test_array_alloc_failure),
      cmocka_unit_test(test_array_data_alloc_failure),
      cmocka_unit_test(test_array_item_alloc_failure),
      cmocka_unit_test(test_array_second_item_alloc_failure),
      cmocka_unit_test(test_map_alloc_failure),
      cmocka_unit_test(test_map_data_alloc_failure),
      cmocka_unit_test(test_map_value_alloc_failure),
      cmocka_unit_test(test_map_key_alloc_failure),
      cmocka_unit_test(test_map_second_key_failure),
      cmocka_unit_test(test_empty_tag_alloc_failure),
      cmocka_unit_test(test_nested_empty_tag_alloc_failure),
      cmocka_unit_test(test_tag_item_alloc_failure),
      cmocka_unit_test(test_tag_alloc_failure),
      cmocka_unit_test(test_definite_uints),
      cmocka_unit_test(test_definite_negints),
      cmocka_unit_test(test_definite_bytestring),
      cmocka_unit_test(test_definite_bytestring_alloc_failure),
      cmocka_unit_test(test_definite_bytestring_item_alloc_failure),
      cmocka_unit_test(test_definite_indef_bytestring),
      cmocka_unit_test(test_definite_indef_bytestring_chunk_length_overflow),
      cmocka_unit_test(test_definite_string),
      cmocka_unit_test(test_definite_indef_string),
      cmocka_unit_test(test_definite_indef_string_chunk_length_overflow),
      cmocka_unit_test(test_definite_string_alloc_failure),
      cmocka_unit_test(test_definite_string_item_alloc_failure),
      cmocka_unit_test(test_definite_array),
      cmocka_unit_test(test_definite_indef_array),
      cmocka_unit_test(test_definite_indef_array_nested),
      cmocka_unit_test(test_definite_array_alloc_failure),
      cmocka_unit_test(test_definite_array_item_alloc_failure),
      cmocka_unit_test(test_definite_map),
      cmocka_unit_test(test_definite_indef_map),
      cmocka_unit_test(test_definite_indef_map_nested),
      cmocka_unit_test(test_definite_map_alloc_failure),
      cmocka_unit_test(test_definite_map_key_alloc_failure),
      cmocka_unit_test(test_definite_map_value_alloc_failure),
      cmocka_unit_test(test_definite_tag),
      cmocka_unit_test(test_definite_empty_tag),
      cmocka_unit_test(test_definite_nested_empty_tags),
      cmocka_unit_test(test_definite_tag_nested),
      cmocka_unit_test(test_definite_tag_alloc_failure),
      cmocka_unit_test(test_definite_ctrls),
      cmocka_unit_test(test_definite_floats),
  };
  return cmocka_run_group_tests(tests, NULL, NULL);
}

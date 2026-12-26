/*
 * SPDX-FileCopyrightText: libcbor contributors
 * SPDX-License-Identifier: MIT
 */

#ifdef CBOR_TEST_PTHREADS
#include <limits.h>
#include <pthread.h>
#endif
#include <stdio.h>
#include <string.h>

#include "assertions.h"
#include "cbor.h"
#include "cbor/internal/memory_utils.h"

static size_t generate_overflow_data(unsigned char** overflow_data) {
  int i;
  *overflow_data = (unsigned char*)malloc(CBOR_MAX_STACK_SIZE + 3);
  assert_non_null(*overflow_data);
  for (i = 0; i < CBOR_MAX_STACK_SIZE + 1; i++) {
    (*overflow_data)[i] = 0xC2;  // tag of positive bignum
  }
  (*overflow_data)[CBOR_MAX_STACK_SIZE + 1] = 0x41;  // bytestring of length 1
  (*overflow_data)[CBOR_MAX_STACK_SIZE + 2] = 0x01;  // a bignum of value 1
  return CBOR_MAX_STACK_SIZE + 3;
}

static void test_stack_over_limit(void** _state _CBOR_UNUSED) {
  unsigned char* overflow_data;
  size_t overflow_data_len;
  struct cbor_load_result res;
  overflow_data_len = generate_overflow_data(&overflow_data);
  assert_null(cbor_load(overflow_data, overflow_data_len, &res));
  free(overflow_data);
  assert_size_equal(res.error.code, CBOR_ERR_MEMERROR);
}

// Regression test for https://github.com/PJK/libcbor/issues/464:
// Exact CBOR_MAX_STACK_SIZE nested definite arrays of size 1 unwind all levels
// at once when the leaf item is appended.
static void test_definite_arrays_at_stack_limit(void** _state _CBOR_UNUSED) {
  const size_t depth = CBOR_MAX_STACK_SIZE;
  const size_t buf_len = depth + 2;
  unsigned char* buf = (unsigned char*)malloc(buf_len);
  assert_non_null(buf);
  memset(buf, 0x81, depth);  // array(1)
  buf[depth] = 0x18;         // uint8(42)
  buf[depth + 1] = 0x2A;

  struct cbor_load_result res;
  cbor_item_t* root = cbor_load(buf, buf_len, &res);
  free(buf);
  assert_non_null(root);
  assert_size_equal(res.error.code, CBOR_ERR_NONE);
  assert_size_equal(res.read, buf_len);

  cbor_item_t* cur = root;
  for (size_t i = 0; i < depth; i++) {
    assert_true(cbor_isa_array(cur));
    assert_true(cbor_array_is_definite(cur));
    assert_size_equal(cbor_array_size(cur), 1);
    cur = cbor_array_handle(cur)[0];
  }
  assert_uint8(cur, 42);

  cbor_decref(&root);
  assert_null(root);

  // One level deeper must be rejected with CBOR_ERR_MEMERROR.
  const size_t over_len = depth + 3;
  unsigned char* over_buf = (unsigned char*)malloc(over_len);
  assert_non_null(over_buf);
  memset(over_buf, 0x81, depth + 1);
  over_buf[depth + 1] = 0x18;
  over_buf[depth + 2] = 0x2A;
  assert_null(cbor_load(over_buf, over_len, &res));
  free(over_buf);
  assert_size_equal(res.error.code, CBOR_ERR_MEMERROR);
}

// Nested definite size-1 maps in value position: {0: {0: ... {0: 1}...}}.
// Exercises full-depth iterative unwinding in _cbor_builder_append and
// value-branch parent stashing in _cbor_decref_free.
static void test_definite_maps_value_at_stack_limit(
    void** _state _CBOR_UNUSED) {
  const size_t depth = CBOR_MAX_STACK_SIZE;
  const size_t buf_len = depth * 2 + 1;
  unsigned char* buf = (unsigned char*)malloc(buf_len);
  assert_non_null(buf);
  for (size_t i = 0; i < depth; i++) {
    buf[i * 2] = 0xA1;      // map(1)
    buf[i * 2 + 1] = 0x00;  // key: 0
  }
  buf[depth * 2] = 0x01;  // innermost value: 1

  struct cbor_load_result res;
  cbor_item_t* root = cbor_load(buf, buf_len, &res);
  free(buf);
  assert_non_null(root);
  assert_size_equal(res.error.code, CBOR_ERR_NONE);
  assert_size_equal(res.read, buf_len);

  cbor_item_t* cur = root;
  for (size_t i = 0; i < depth; i++) {
    assert_true(cbor_isa_map(cur));
    assert_true(cbor_map_is_definite(cur));
    assert_size_equal(cbor_map_size(cur), 1);
    struct cbor_pair* pairs = cbor_map_handle(cur);
    assert_uint8(pairs[0].key, 0);
    cur = pairs[0].value;
  }
  assert_uint8(cur, 1);

  cbor_decref(&root);
  assert_null(root);

  // One level deeper must be rejected with CBOR_ERR_MEMERROR.
  const size_t over_len = (depth + 1) * 2 + 1;
  unsigned char* over_buf = (unsigned char*)malloc(over_len);
  assert_non_null(over_buf);
  for (size_t i = 0; i < depth + 1; i++) {
    over_buf[i * 2] = 0xA1;
    over_buf[i * 2 + 1] = 0x00;
  }
  over_buf[(depth + 1) * 2] = 0x01;
  assert_null(cbor_load(over_buf, over_len, &res));
  free(over_buf);
  assert_size_equal(res.error.code, CBOR_ERR_MEMERROR);
}

// Nested definite size-1 maps in key position: {{{{1: 2}: 2}: ...}: 2}.
// Exercises partial unwinding (stopping when completed child becomes the outer
// map's key with subitems == 1) and key-branch parent stashing in
// _cbor_decref_free.
static void test_definite_maps_key_at_stack_limit(void** _state _CBOR_UNUSED) {
  const size_t depth = CBOR_MAX_STACK_SIZE;
  const size_t buf_len = depth * 2 + 1;
  unsigned char* buf = (unsigned char*)malloc(buf_len);
  assert_non_null(buf);
  memset(buf, 0xA1, depth);              // depth nested map(1) headers
  buf[depth] = 0x01;                     // innermost key: 1
  memset(buf + depth + 1, 0x02, depth);  // value 2 for each map

  struct cbor_load_result res;
  cbor_item_t* root = cbor_load(buf, buf_len, &res);
  free(buf);
  assert_non_null(root);
  assert_size_equal(res.error.code, CBOR_ERR_NONE);
  assert_size_equal(res.read, buf_len);

  cbor_item_t* cur = root;
  for (size_t i = 0; i < depth; i++) {
    assert_true(cbor_isa_map(cur));
    assert_true(cbor_map_is_definite(cur));
    assert_size_equal(cbor_map_size(cur), 1);
    struct cbor_pair* pairs = cbor_map_handle(cur);
    assert_uint8(pairs[0].value, 2);
    cur = pairs[0].key;
  }
  assert_uint8(cur, 1);

  cbor_decref(&root);
  assert_null(root);
}

// Exact CBOR_MAX_STACK_SIZE nested tags wrapping a 1-byte bytestring.
static void test_tags_at_stack_limit(void** _state _CBOR_UNUSED) {
  const size_t depth = CBOR_MAX_STACK_SIZE;
  const size_t buf_len = depth + 2;
  unsigned char* buf = (unsigned char*)malloc(buf_len);
  assert_non_null(buf);
  memset(buf, 0xC2, depth);
  buf[depth] = 0x41;
  buf[depth + 1] = 0x01;

  struct cbor_load_result res;
  cbor_item_t* root = cbor_load(buf, buf_len, &res);
  free(buf);
  assert_non_null(root);
  assert_size_equal(res.error.code, CBOR_ERR_NONE);
  assert_size_equal(res.read, buf_len);

  cbor_item_t* cur = root;
  for (size_t i = 0; i < depth; i++) {
    assert_true(cbor_isa_tag(cur));
    assert_true(cbor_tag_value(cur) == 2);
    cbor_item_t* next = cbor_tag_item(cur);
    cbor_decref(&next);  // Balance cbor_tag_item's incref; parent owns it
    cur = next;
  }
  assert_true(cbor_isa_bytestring(cur));
  assert_size_equal(cbor_bytestring_length(cur), 1);
  assert_int_equal(cbor_bytestring_handle(cur)[0], 0x01);

  cbor_decref(&root);
  assert_null(root);
}

// Exercises cbor_builder_indef_break_callback unwinding CBOR_MAX_STACK_SIZE - 1
// enclosing definite arrays, plus empty definite array/map leaves at max depth.
static void test_indef_break_and_empty_containers_at_stack_limit(
    void** _state _CBOR_UNUSED) {
  const size_t depth = CBOR_MAX_STACK_SIZE;

  // (depth - 1) definite array(1)s wrapping [_ 7]
  const size_t indef_len = depth + 2;
  unsigned char* indef_buf = (unsigned char*)malloc(indef_len);
  assert_non_null(indef_buf);
  memset(indef_buf, 0x81, depth - 1);
  indef_buf[depth - 1] = 0x9F;  // indef array start (stack reaches depth)
  indef_buf[depth] = 0x07;      // element: 7
  indef_buf[depth + 1] = 0xFF;  // break -> unwinds all enclosing arrays

  struct cbor_load_result res;
  cbor_item_t* root = cbor_load(indef_buf, indef_len, &res);
  free(indef_buf);
  assert_non_null(root);
  assert_size_equal(res.error.code, CBOR_ERR_NONE);

  cbor_item_t* cur = root;
  for (size_t i = 0; i < depth - 1; i++) {
    assert_true(cbor_array_is_definite(cur));
    cur = cbor_array_handle(cur)[0];
  }
  assert_true(cbor_array_is_indefinite(cur));
  assert_size_equal(cbor_array_size(cur), 1);
  assert_uint8(cbor_array_handle(cur)[0], 7);
  cbor_decref(&root);

  // Empty definite array (0x80) and empty definite map (0xA0) do not push onto
  // the builder stack, so they are valid leaves at stack depth == limit.
  const unsigned char leaves[2] = {0x80, 0xA0};
  for (size_t k = 0; k < 2; k++) {
    unsigned char* buf = (unsigned char*)malloc(depth + 1);
    assert_non_null(buf);
    memset(buf, 0x81, depth);
    buf[depth] = leaves[k];
    root = cbor_load(buf, depth + 1, &res);
    free(buf);
    assert_non_null(root);
    assert_size_equal(res.error.code, CBOR_ERR_NONE);
    cbor_decref(&root);
  }
}

// Exercises cbor_load's error-cleanup path on deep partially-populated trees:
// 1) Outer array(2) whose first element is a (CBOR_MAX_STACK_SIZE - 1)-deep
//    completed array chain and whose second element is missing.
// 2) Deep map chain truncated right after a key is added (pair.value == NULL).
static void test_truncated_deep_containers_cleanup(void** _state _CBOR_UNUSED) {
  const size_t depth = CBOR_MAX_STACK_SIZE;
  struct cbor_load_result res;

  unsigned char* arr_buf = (unsigned char*)malloc(depth + 1);
  assert_non_null(arr_buf);
  arr_buf[0] = 0x82;  // array(2)
  memset(arr_buf + 1, 0x81, depth - 1);
  arr_buf[depth] = 0x00;  // completes element 0; element 1 is missing
  assert_null(cbor_load(arr_buf, depth + 1, &res));
  free(arr_buf);
  assert_size_equal(res.error.code, CBOR_ERR_NOTENOUGHDATA);

  unsigned char* map_buf = (unsigned char*)malloc(depth + 1);
  assert_non_null(map_buf);
  memset(map_buf, 0xA1, depth);
  map_buf[depth] = 0x01;  // innermost key added; value missing
  assert_null(cbor_load(map_buf, depth + 1, &res));
  free(map_buf);
  assert_size_equal(res.error.code, CBOR_ERR_NOTENOUGHDATA);
}

static size_t live_allocations = 0;

static void* counting_malloc(size_t size) {
  if (size == 0) return NULL;
  void* ptr = malloc(size);
  if (ptr != NULL) {
    live_allocations++;
  }
  return ptr;
}

static void* counting_realloc(void* ptr, size_t size) {
  if (size == 0) {
    if (ptr != NULL) {
      assert_true(live_allocations > 0);
      live_allocations--;
      free(ptr);
    }
    return NULL;
  }
  void* new_ptr = realloc(ptr, size);
  if (ptr == NULL && new_ptr != NULL) {
    live_allocations++;
  }
  return new_ptr;
}

static void counting_free(void* ptr) {
  if (ptr != NULL) {
    assert_true(live_allocations > 0);
    live_allocations--;
    free(ptr);
  }
}

// Programmatically builds a 65,536-deep structure (32x CBOR_MAX_STACK_SIZE)
// mixing definite/indefinite arrays, definite/indefinite maps (both key and
// value positions), tags, indefinite strings/bytestrings with multiple chunks,
// and shared-refcount items, then verifies cbor_decref frees every allocation
// in O(1) stack space.
static void test_deep_decref_mixed_containers_and_shared_refs(
    void** _state _CBOR_UNUSED) {
  const size_t depth = 65536;
  live_allocations = 0;
  cbor_set_allocs(counting_malloc, counting_realloc, counting_free);

  // Check empty tag and empty definite/indefinite items first.
  cbor_item_t* empty_tag = cbor_new_tag(0);
  assert_non_null(empty_tag);
  cbor_decref(&empty_tag);
  cbor_item_t* empty_indef_str = cbor_new_indefinite_string();
  assert_non_null(empty_indef_str);
  cbor_decref(&empty_indef_str);
  cbor_item_t* empty_indef_bstr = cbor_new_indefinite_bytestring();
  assert_non_null(empty_indef_bstr);
  cbor_decref(&empty_indef_bstr);
  assert_size_equal(live_allocations, 0);

  // Shared items referenced repeatedly throughout the deep tree; their
  // refcounts must drop back to 1 when the tree is freed, not 0.
  cbor_item_t* shared_int = cbor_build_uint32(0xDEADBEEF);
  cbor_item_t* shared_str_chunk = cbor_build_string("shared");
  const unsigned char raw_bytes[] = {0xAA, 0xBB};
  cbor_item_t* shared_bstr_chunk =
      cbor_build_bytestring(raw_bytes, sizeof(raw_bytes));
  assert_non_null(shared_int);
  assert_non_null(shared_str_chunk);
  assert_non_null(shared_bstr_chunk);

  cbor_item_t* cur = cbor_build_uint8(99);
  assert_non_null(cur);

  for (size_t i = 0; i < depth; i++) {
    cbor_item_t* next = NULL;
    switch (i % 6) {
      case 0: {
        next = cbor_new_definite_array(2);
        assert_non_null(next);
        assert_true(cbor_array_push(next, shared_int));
        assert_true(cbor_array_push(next, cbor_move(cur)));
        break;
      }
      case 1: {
        next = cbor_new_indefinite_array();
        assert_non_null(next);
        assert_true(cbor_array_push(next, cbor_move(cur)));
        break;
      }
      case 2: {
        next = cbor_new_definite_map(1);
        assert_non_null(next);
        cbor_item_t* k = cbor_build_uint8((uint8_t)(i & 0xFF));
        assert_non_null(k);
        assert_true(cbor_map_add(
            next,
            (struct cbor_pair){.key = cbor_move(k), .value = cbor_move(cur)}));
        break;
      }
      case 3: {
        next = cbor_new_indefinite_map();
        assert_non_null(next);
        assert_true(cbor_map_add(
            next,
            (struct cbor_pair){.key = cbor_move(cur), .value = shared_int}));
        break;
      }
      case 4: {
        next = cbor_build_tag(i, cbor_move(cur));
        assert_non_null(next);
        break;
      }
      case 5: {
        if (i % 512 == 5) {
          next = cbor_new_definite_array(3);
          assert_non_null(next);

          cbor_item_t* istr = cbor_new_indefinite_string();
          cbor_item_t* owned_str = cbor_build_string("owned");
          assert_non_null(istr);
          assert_non_null(owned_str);
          assert_true(cbor_string_add_chunk(istr, shared_str_chunk));
          assert_true(cbor_string_add_chunk(istr, cbor_move(owned_str)));

          cbor_item_t* ibstr = cbor_new_indefinite_bytestring();
          cbor_item_t* owned_bstr =
              cbor_build_bytestring(raw_bytes, sizeof(raw_bytes));
          assert_non_null(ibstr);
          assert_non_null(owned_bstr);
          assert_true(cbor_bytestring_add_chunk(ibstr, cbor_move(owned_bstr)));
          assert_true(cbor_bytestring_add_chunk(ibstr, shared_bstr_chunk));

          assert_true(cbor_array_push(next, cbor_move(istr)));
          assert_true(cbor_array_push(next, cbor_move(ibstr)));
          assert_true(cbor_array_push(next, cbor_move(cur)));
        } else {
          next = cbor_new_definite_array(1);
          assert_non_null(next);
          assert_true(cbor_array_push(next, cbor_move(cur)));
        }
        break;
      }
    }
    cur = next;
  }

  assert_true(cbor_refcount(shared_int) > 1);
  assert_true(cbor_refcount(shared_str_chunk) > 1);
  assert_true(cbor_refcount(shared_bstr_chunk) > 1);

  cbor_decref(&cur);
  assert_null(cur);

  // Every reference held inside the 65,536-level tree must have been released,
  // leaving only our local handles.
  assert_size_equal(cbor_refcount(shared_int), 1);
  assert_size_equal(cbor_refcount(shared_str_chunk), 1);
  assert_size_equal(cbor_refcount(shared_bstr_chunk), 1);

  cbor_decref(&shared_int);
  cbor_decref(&shared_str_chunk);
  cbor_decref(&shared_bstr_chunk);
  assert_size_equal(live_allocations, 0);

  cbor_set_allocs(malloc, realloc, free);
}

static void* always_failing_malloc(size_t size _CBOR_UNUSED) { return NULL; }

static void* always_failing_realloc(void* ptr _CBOR_UNUSED,
                                    size_t size _CBOR_UNUSED) {
  return NULL;
}

static size_t fail_after_allocs = 0;

static void* limited_counting_malloc(size_t size) {
  if (fail_after_allocs == 0) {
    return NULL;
  }
  fail_after_allocs--;
  return counting_malloc(size);
}

static void* limited_counting_realloc(void* ptr, size_t size) {
  if (fail_after_allocs == 0) {
    return NULL;
  }
  fail_after_allocs--;
  return counting_realloc(ptr, size);
}

// Verify copy, copy_definite, serialized_size, serialize, serialize_alloc, and
// structurally_equal on a loaded CBOR buffer at CBOR_MAX_STACK_SIZE depth.
static void verify_loaded_deep_tree(const unsigned char* buf, size_t buf_len) {
  struct cbor_load_result res;
  cbor_item_t* root = cbor_load(buf, buf_len, &res);
  assert_non_null(root);
  assert_size_equal(res.error.code, CBOR_ERR_NONE);
  assert_size_equal(res.read, buf_len);

  assert_size_equal(cbor_serialized_size(root), buf_len);

  unsigned char* out = NULL;
  size_t out_size = 0;
  assert_size_equal(cbor_serialize_alloc(root, &out, &out_size), buf_len);
  assert_non_null(out);
  assert_size_equal(out_size, buf_len);
  assert_memory_equal(out, buf, buf_len);
  _cbor_free(out);

  // Direct type-specific serializer entry points must also be iterative.
  unsigned char* direct_buf = (unsigned char*)malloc(buf_len);
  assert_non_null(direct_buf);
  size_t direct_written = 0;
  if (cbor_isa_array(root)) {
    direct_written = cbor_serialize_array(root, direct_buf, buf_len);
  } else if (cbor_isa_map(root)) {
    direct_written = cbor_serialize_map(root, direct_buf, buf_len);
  } else if (cbor_isa_tag(root)) {
    direct_written = cbor_serialize_tag(root, direct_buf, buf_len);
  }
  assert_size_equal(direct_written, buf_len);
  assert_memory_equal(direct_buf, buf, buf_len);
  free(direct_buf);

  cbor_item_t* copy = cbor_copy(root);
  assert_non_null(copy);
  assert_ptr_not_equal(copy, root);
  assert_true(cbor_structurally_equal(root, copy));
  assert_true(cbor_structurally_equal(copy, root));

  cbor_item_t* def_copy = cbor_copy_definite(root);
  assert_non_null(def_copy);
  size_t def_size = cbor_serialized_size(def_copy);
  assert_true(def_size > 0);
  unsigned char* def_out = NULL;
  size_t def_out_size = 0;
  assert_size_equal(cbor_serialize_alloc(def_copy, &def_out, &def_out_size),
                    def_size);
  cbor_item_t* def_reloaded = cbor_load(def_out, def_out_size, &res);
  assert_non_null(def_reloaded);
  assert_true(cbor_structurally_equal(def_copy, def_reloaded));
  _cbor_free(def_out);
  cbor_decref(&def_reloaded);
  cbor_decref(&def_copy);
  cbor_decref(&copy);
  cbor_decref(&root);
}

// Exercises all tree-walking helpers at exact CBOR_MAX_STACK_SIZE depth on both
// right-leaning (tail) and left-leaning (heap-spilling) shapes.
static void test_deep_walkers_at_stack_limit(void** _state _CBOR_UNUSED) {
  const size_t depth = CBOR_MAX_STACK_SIZE;

  // 1. Left-leaning definite arrays: [[[...0], 1], 1] (forces heap stack spill)
  {
    const size_t len = depth * 2 + 1;
    unsigned char* buf = (unsigned char*)malloc(len);
    assert_non_null(buf);
    memset(buf, 0x82, depth);
    buf[depth] = 0x00;
    memset(buf + depth + 1, 0x01, depth);
    verify_loaded_deep_tree(buf, len);
    free(buf);
  }

  // 2. Left-leaning indefinite arrays: [_ [_ ...0, 1], 1] (parks breaks)
  {
    const size_t len = depth * 3 + 1;
    unsigned char* buf = (unsigned char*)malloc(len);
    assert_non_null(buf);
    memset(buf, 0x9F, depth);
    buf[depth] = 0x00;
    for (size_t i = 0; i < depth; i++) {
      buf[depth + 1 + i * 2] = 0x01;
      buf[depth + 1 + i * 2 + 1] = 0xFF;
    }
    verify_loaded_deep_tree(buf, len);
    free(buf);
  }

  // 3. Alternating 1-element and 2-element indefinite arrays to exercise
  //    parking tail-eliminated breaks across pushed stack frames:
  //    [_ [_ 0, [_ [_ ...]]]]
  {
    const size_t pairs = depth / 2;
    const size_t len = pairs * 5 + 1;
    unsigned char* buf = (unsigned char*)malloc(len);
    assert_non_null(buf);
    size_t p = 0;
    for (size_t i = 0; i < pairs; i++) {
      buf[p++] = 0x9F;  // outer 1-element indef array (tail)
      buf[p++] = 0x9F;  // inner 2-element indef array (pushes frame)
      buf[p++] = 0x00;  // first element
    }
    buf[p++] = 0x01;  // innermost tail leaf
    for (size_t i = 0; i < pairs * 2; i++) {
      buf[p++] = 0xFF;
    }
    assert_size_equal(p, len);
    verify_loaded_deep_tree(buf, len);
    free(buf);
  }

  // 4. Nested definite maps in key position (forces heap spill & pending_key)
  {
    const size_t len = depth * 2 + 1;
    unsigned char* buf = (unsigned char*)malloc(len);
    assert_non_null(buf);
    memset(buf, 0xA1, depth);
    buf[depth] = 0x01;
    memset(buf + depth + 1, 0x02, depth);
    verify_loaded_deep_tree(buf, len);
    free(buf);
  }

  // 5. Nested tags (exercised without relying on compiler TCO)
  {
    const size_t len = depth + 2;
    unsigned char* buf = (unsigned char*)malloc(len);
    assert_non_null(buf);
    memset(buf, 0xC2, depth);
    buf[depth] = 0x41;
    buf[depth + 1] = 0x01;
    verify_loaded_deep_tree(buf, len);
    free(buf);
  }
}

// Programmatically builds a mixed tree deeper than CBOR_MAX_STACK_SIZE with
// both left-leaning and right-leaning branches, tags, indefinite strings, and
// shared leaves, and exercises all walkers under a leak-counting allocator.
static cbor_item_t* build_deep_mixed_tree(size_t depth, uint8_t leaf_value) {
  cbor_item_t* cur = cbor_build_uint8(leaf_value);
  assert_non_null(cur);
  cbor_item_t* shared = cbor_build_uint8(7);
  assert_non_null(shared);

  for (size_t i = 0; i < depth; i++) {
    cbor_item_t* next = NULL;
    switch (i % 5) {
      case 0: {
        // Left-leaning definite array(2)
        next = cbor_new_definite_array(2);
        assert_non_null(next);
        assert_true(cbor_array_push(next, cbor_move(cur)));
        assert_true(cbor_array_push(next, shared));
        break;
      }
      case 1: {
        // Left-leaning indefinite array(2)
        next = cbor_new_indefinite_array();
        assert_non_null(next);
        assert_true(cbor_array_push(next, cbor_move(cur)));
        assert_true(cbor_array_push(next, shared));
        break;
      }
      case 2: {
        // Definite map with deep key
        next = cbor_new_definite_map(1);
        assert_non_null(next);
        assert_true(cbor_map_add(
            next, (struct cbor_pair){.key = cbor_move(cur), .value = shared}));
        break;
      }
      case 3: {
        // Indefinite map with deep value and a sibling pair
        next = cbor_new_indefinite_map();
        assert_non_null(next);
        assert_true(cbor_map_add(
            next, (struct cbor_pair){.key = shared, .value = cbor_move(cur)}));
        assert_true(cbor_map_add(
            next, (struct cbor_pair){.key = shared, .value = shared}));
        break;
      }
      case 4: {
        // Tag
        next = cbor_build_tag(i, cbor_move(cur));
        assert_non_null(next);
        break;
      }
    }
    cur = next;
  }

  cbor_decref(&shared);
  return cur;
}

static void test_deep_walkers_programmatic_mixed(void** _state _CBOR_UNUSED) {
  const size_t depth = 4096;
  live_allocations = 0;
  cbor_set_allocs(counting_malloc, counting_realloc, counting_free);

  cbor_item_t* tree = build_deep_mixed_tree(depth, 42);
  cbor_item_t* same = cbor_copy(tree);
  assert_non_null(same);
  assert_true(cbor_structurally_equal(tree, same));

  cbor_item_t* diff = build_deep_mixed_tree(depth, 43);
  assert_false(cbor_structurally_equal(tree, diff));

  cbor_item_t* def = cbor_copy_definite(tree);
  assert_non_null(def);
  assert_false(cbor_structurally_equal(tree, def));

  size_t expected_size = cbor_serialized_size(tree);
  assert_true(expected_size > 0);
  unsigned char* out = NULL;
  size_t out_size = 0;
  assert_size_equal(cbor_serialize_alloc(tree, &out, &out_size), expected_size);
  assert_size_equal(out_size, expected_size);

  unsigned char* same_out = NULL;
  size_t same_size = 0;
  assert_size_equal(cbor_serialize_alloc(same, &same_out, &same_size),
                    expected_size);
  assert_memory_equal(out, same_out, expected_size);

  // Buffer 1 byte too small must fail cleanly without leaking the spilled stack
  assert_size_equal(cbor_serialize(tree, out, expected_size - 1), 0);

  _cbor_free(out);
  _cbor_free(same_out);
  cbor_decref(&def);
  cbor_decref(&diff);
  cbor_decref(&same);
  cbor_decref(&tree);
  assert_size_equal(live_allocations, 0);

  cbor_set_allocs(malloc, realloc, free);
}

// Exercises the chunked-recursive OOM fallback in cbor_structurally_equal,
// cbor_serialized_size, cbor_serialize, and cbor_describe when heap spillover
// fails past the inline stack capacity.
static void check_deep_walkers_oom_fallback(size_t depth) {
  cbor_item_t* tree = build_deep_mixed_tree(depth, 10);
  cbor_item_t* copy = cbor_copy(tree);
  cbor_item_t* diff = build_deep_mixed_tree(depth, 11);
  assert_non_null(copy);

  size_t expected_size = cbor_serialized_size(tree);
  assert_true(expected_size > 0);
  unsigned char* expected_bytes = NULL;
  size_t expected_bytes_size = 0;
  assert_size_equal(
      cbor_serialize_alloc(tree, &expected_bytes, &expected_bytes_size),
      expected_size);

  unsigned char* oom_bytes = (unsigned char*)malloc(expected_size);
  assert_non_null(oom_bytes);

  // Build a left-leaning array(2) tree past the inline stack with an unset
  // tag leaf to exercise array spill + OOM fallback in cbor_describe,
  // cbor_serialized_size, and cbor_serialize.
  cbor_item_t* unset_tree = cbor_new_tag(99);
  for (size_t i = 0; i < depth; i++) {
    cbor_item_t* arr = cbor_new_definite_array(2);
    assert_true(cbor_array_push(arr, cbor_move(unset_tree)));
    assert_true(cbor_array_push(arr, cbor_move(cbor_build_uint8(1))));
    unset_tree = arr;
  }

#if CBOR_PRETTY_PRINTER
  // Also cover 1-element array tail step and empty array/map in cbor_describe.
  cbor_item_t* small_containers = cbor_new_definite_array(1);
  assert_true(
      cbor_array_push(small_containers, cbor_move(cbor_new_definite_array(0))));
  cbor_item_t* empty_map = cbor_new_definite_map(0);
  FILE* ref_file = tmpfile();
  assert_non_null(ref_file);
  cbor_describe(tree, ref_file);
  cbor_describe(unset_tree, ref_file);
  cbor_describe(small_containers, ref_file);
  cbor_describe(empty_map, ref_file);
  long ref_len = ftell(ref_file);
  assert_true(ref_len > 0);
  rewind(ref_file);
  char* ref_desc = (char*)malloc((size_t)ref_len);
  assert_non_null(ref_desc);
  assert_size_equal(fread(ref_desc, 1, (size_t)ref_len, ref_file),
                    (size_t)ref_len);
  fclose(ref_file);

  FILE* oom_file = tmpfile();
  assert_non_null(oom_file);
#endif

  // Force every heap allocation inside the read-only walkers to fail.
  cbor_set_allocs(always_failing_malloc, always_failing_realloc, free);

  assert_true(cbor_structurally_equal(tree, copy));
  assert_false(cbor_structurally_equal(tree, diff));
  assert_false(cbor_structurally_equal(tree, unset_tree));
  assert_size_equal(cbor_serialized_size(tree), expected_size);
  assert_size_equal(cbor_serialized_size(unset_tree), 0);
  assert_size_equal(cbor_serialize(tree, oom_bytes, expected_size),
                    expected_size);
  assert_memory_equal(oom_bytes, expected_bytes, expected_size);
  assert_size_equal(cbor_serialize(tree, oom_bytes, expected_size - 1), 0);
  assert_size_equal(cbor_serialize(unset_tree, oom_bytes, expected_size), 0);
#if CBOR_PRETTY_PRINTER
  cbor_describe(tree, oom_file);
  cbor_describe(unset_tree, oom_file);
  cbor_describe(small_containers, oom_file);
  cbor_describe(empty_map, oom_file);
#endif

  cbor_set_allocs(malloc, realloc, free);

#if CBOR_PRETTY_PRINTER
  long oom_len = ftell(oom_file);
  assert_int_equal(oom_len, ref_len);
  rewind(oom_file);
  char* oom_desc = (char*)malloc((size_t)oom_len);
  assert_non_null(oom_desc);
  assert_size_equal(fread(oom_desc, 1, (size_t)oom_len, oom_file),
                    (size_t)oom_len);
  assert_memory_equal(oom_desc, ref_desc, (size_t)ref_len);
  free(oom_desc);
  free(ref_desc);
  fclose(oom_file);
  cbor_decref(&small_containers);
  cbor_decref(&empty_map);
#endif

  free(oom_bytes);
  _cbor_free(expected_bytes);
  cbor_decref(&unset_tree);
  cbor_decref(&diff);
  cbor_decref(&copy);
  cbor_decref(&tree);
}

static void test_deep_walkers_oom_fallback(void** _state _CBOR_UNUSED) {
  // Exceeds the inline stack by > 3x so chunked recursion runs multiple levels.
  // The mixed trees repeat every 5 levels: fall back at each kind of container.
  for (size_t i = 0; i < 5; i++) {
    check_deep_walkers_oom_fallback(_CBOR_WALKER_INLINE_STACK_SIZE * 4 + i);
  }
}

// Fails every allocation of a deep copy in turn, and checks that the first copy
// that succeeds is correct.
static void check_copy_alloc_failures(cbor_item_t* tree, size_t max_allocs,
                                      cbor_item_t* (*copy)(cbor_item_t*)) {
  cbor_item_t* expected = copy(tree);
  assert_non_null(expected);

  live_allocations = 0;
  cbor_set_allocs(limited_counting_malloc, limited_counting_realloc,
                  counting_free);
  cbor_item_t* res = NULL;
  for (size_t budget = 0; res == NULL; budget++) {
    assert_true(budget < max_allocs);
    fail_after_allocs = budget;
    res = copy(tree);
    if (res == NULL) assert_size_equal(live_allocations, 0);
  }
  assert_true(cbor_structurally_equal(res, expected));
  cbor_decref(&res);
  assert_size_equal(live_allocations, 0);

  cbor_set_allocs(malloc, realloc, free);
  cbor_decref(&expected);
}

static void test_deep_copy_alloc_failures(void** _state _CBOR_UNUSED) {
  // 4 of every 5 levels have a sibling left to copy
  const size_t depth = 60;
  cbor_item_t* tree = build_deep_mixed_tree(depth, 5);
  check_copy_alloc_failures(tree, depth * 8, cbor_copy);
  check_copy_alloc_failures(tree, depth * 8, cbor_copy_definite);
  cbor_decref(&tree);
}

#ifdef CBOR_TEST_PTHREADS
struct small_stack_args {
  cbor_item_t* tree;
  cbor_item_t* other;
  unsigned char* buffer;
  size_t buffer_size;
  FILE* out;
  // Checked by the main thread: cmocka cannot fail a test from this one
  bool ok;
};

static void* walk_on_small_stack(void* data) {
  struct small_stack_args* args = data;
  args->ok = cbor_serialized_size(args->tree) == args->buffer_size;
  args->ok &= cbor_serialize(args->tree, args->buffer, args->buffer_size) ==
              args->buffer_size;
  args->ok &= cbor_structurally_equal(args->tree, args->other);
  cbor_item_t* copy = cbor_copy(args->tree);
  args->ok &= copy != NULL;
  if (copy != NULL) cbor_decref(&copy);
  copy = cbor_copy_definite(args->tree);
  args->ok &= copy != NULL;
  if (copy != NULL) cbor_decref(&copy);
  return NULL;
}

#if CBOR_PRETTY_PRINTER
static void* describe_on_small_stack(void* data) {
  struct small_stack_args* args = data;
  cbor_describe(args->tree, args->out);
  args->ok = true;
  return NULL;
}
#endif

static void run_on_small_stack(void* (*run)(void*),
                               struct small_stack_args* args) {
  size_t stack_size = 128 * 1024;
#ifdef PTHREAD_STACK_MIN
  if (stack_size < (size_t)PTHREAD_STACK_MIN) {
    stack_size = (size_t)PTHREAD_STACK_MIN;
  }
#endif
  pthread_attr_t attr;
  pthread_t thread;
  args->ok = false;
  assert_int_equal(pthread_attr_init(&attr), 0);
  assert_int_equal(pthread_attr_setstacksize(&attr, stack_size), 0);
  assert_int_equal(pthread_create(&thread, &attr, run, args), 0);
  assert_int_equal(pthread_join(thread, NULL), 0);
  pthread_attr_destroy(&attr);
  assert_true(args->ok);
}

// Regression test for https://github.com/PJK/libcbor/issues/506:
// Walking a deep tree must not use native stack space proportional to its
// depth. Overflowing the stack crashes the test.
static void test_deep_walkers_on_small_stack(void** _state _CBOR_UNUSED) {
  struct small_stack_args args = {0};
  // Recursion would need well over 1 MB, at 50 to 100 bytes per level.
  args.tree = build_deep_mixed_tree(30000, 1);
  args.other = build_deep_mixed_tree(30000, 1);
  args.buffer_size = cbor_serialized_size(args.tree);
  args.buffer = malloc(args.buffer_size);
  assert_non_null(args.buffer);
  run_on_small_stack(walk_on_small_stack, &args);
  free(args.buffer);
  cbor_decref(&args.other);
  cbor_decref(&args.tree);

#if CBOR_PRETTY_PRINTER
  // The size of the output is quadratic in the depth because of indentation
  args.tree = build_deep_mixed_tree(2500, 1);
#ifdef _WIN32
  args.out = fopen("NUL", "w");
#else
  args.out = fopen("/dev/null", "w");
#endif
  assert_non_null(args.out);
  run_on_small_stack(describe_on_small_stack, &args);
  fclose(args.out);
  cbor_decref(&args.tree);
#endif
}
#endif

int main(void) {
  const struct CMUnitTest tests[] = {
      cmocka_unit_test(test_stack_over_limit),
      cmocka_unit_test(test_definite_arrays_at_stack_limit),
      cmocka_unit_test(test_definite_maps_value_at_stack_limit),
      cmocka_unit_test(test_definite_maps_key_at_stack_limit),
      cmocka_unit_test(test_tags_at_stack_limit),
      cmocka_unit_test(test_indef_break_and_empty_containers_at_stack_limit),
      cmocka_unit_test(test_truncated_deep_containers_cleanup),
      cmocka_unit_test(test_deep_decref_mixed_containers_and_shared_refs),
      cmocka_unit_test(test_deep_walkers_at_stack_limit),
      cmocka_unit_test(test_deep_walkers_programmatic_mixed),
      cmocka_unit_test(test_deep_walkers_oom_fallback),
      cmocka_unit_test(test_deep_copy_alloc_failures),
#ifdef CBOR_TEST_PTHREADS
      cmocka_unit_test(test_deep_walkers_on_small_stack),
#endif
  };
  return cmocka_run_group_tests(tests, NULL, NULL);
}

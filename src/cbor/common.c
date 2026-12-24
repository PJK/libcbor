/*
 * SPDX-FileCopyrightText: 2014-2026 Pavel Kalvoda <me@pavelkalvoda.com>
 * SPDX-License-Identifier: MIT
 */

#include "cbor/common.h"
#include "arrays.h"
#include "bytestrings.h"
#include "data.h"
#include "floats_ctrls.h"
#include "internal/memory_utils.h"
#include "ints.h"
#include "maps.h"
#include "strings.h"
#include "tags.h"

cbor_type cbor_typeof(const cbor_item_t* item) {
  CBOR_ASSERT(item != NULL);
  CBOR_ASSERT_VALID_TYPE(item->type);
  return item->type;
}

bool cbor_isa_uint(const cbor_item_t* item) {
  return cbor_typeof(item) == CBOR_TYPE_UINT;
}

bool cbor_isa_negint(const cbor_item_t* item) {
  return cbor_typeof(item) == CBOR_TYPE_NEGINT;
}

bool cbor_isa_bytestring(const cbor_item_t* item) {
  return cbor_typeof(item) == CBOR_TYPE_BYTESTRING;
}

bool cbor_isa_string(const cbor_item_t* item) {
  return cbor_typeof(item) == CBOR_TYPE_STRING;
}

bool cbor_isa_array(const cbor_item_t* item) {
  return cbor_typeof(item) == CBOR_TYPE_ARRAY;
}

bool cbor_isa_map(const cbor_item_t* item) {
  return cbor_typeof(item) == CBOR_TYPE_MAP;
}

bool cbor_isa_tag(const cbor_item_t* item) {
  return cbor_typeof(item) == CBOR_TYPE_TAG;
}

bool cbor_isa_float_ctrl(const cbor_item_t* item) {
  return cbor_typeof(item) == CBOR_TYPE_FLOAT_CTRL;
}

bool cbor_is_int(const cbor_item_t* item) {
  return cbor_isa_uint(item) || cbor_isa_negint(item);
}

bool cbor_is_bool(const cbor_item_t* item) {
  return cbor_isa_float_ctrl(item) && cbor_float_ctrl_is_ctrl(item) &&
         (cbor_ctrl_value(item) == CBOR_CTRL_FALSE ||
          cbor_ctrl_value(item) == CBOR_CTRL_TRUE);
}

bool cbor_is_null(const cbor_item_t* item) {
  return cbor_isa_float_ctrl(item) && cbor_float_ctrl_is_ctrl(item) &&
         cbor_ctrl_value(item) == CBOR_CTRL_NULL;
}

bool cbor_is_undef(const cbor_item_t* item) {
  return cbor_isa_float_ctrl(item) && cbor_float_ctrl_is_ctrl(item) &&
         cbor_ctrl_value(item) == CBOR_CTRL_UNDEF;
}

bool cbor_is_float(const cbor_item_t* item) {
  return cbor_isa_float_ctrl(item) && !cbor_float_ctrl_is_ctrl(item);
}

static inline bool _cbor_decref_should_free(cbor_item_t* child) {
  if (child == NULL) return false;
  CBOR_ASSERT(child->refcount > 0);
  return --child->refcount == 0;
}

// Deallocate an item whose refcount has reached zero, along with any
// transitively owned children whose refcounts also reach zero, in O(1) native
// stack space and with no heap allocations.
//
// Because every visited container has `refcount == 0`, it and its backing
// buffer are exclusively owned and about to be freed. When descending into a
// child, we stash the `parent` pointer in-place inside the child slot just
// vacated:
// - Arrays / indefinite strings: `handle[end_ptr]` / `chunks[chunk_count]`
//   (after decrementing the count).
// - Maps: `handle[idx].value` while descending into a pair's value
//   (`map_metadata.allocated` set to 1), or `handle[idx].key` after
//   decrementing `end_ptr` while descending into its key
//   (`map_metadata.allocated` set to 0).
// - Tags: freed immediately before continuing to `tagged_item` (tail step).
void _cbor_decref_free(cbor_item_t* item) {
  cbor_item_t* parent = NULL;
  while (item != NULL) {
    CBOR_ASSERT(item->refcount == 0);
    CBOR_ASSERT_VALID_TYPE(item->type);
    cbor_item_t* next_child = NULL;
    switch (item->type) {
      case CBOR_TYPE_UINT:
      case CBOR_TYPE_NEGINT:
      case CBOR_TYPE_FLOAT_CTRL: {
        /* Combined allocation, freeing the item suffices */
        _cbor_free(item);
        break;
      }
      case CBOR_TYPE_BYTESTRING:
      case CBOR_TYPE_STRING: {
        bool is_definite = item->type == CBOR_TYPE_BYTESTRING
                               ? cbor_bytestring_is_definite(item)
                               : cbor_string_is_definite(item);
        if (is_definite) {
          _cbor_free(item->data);
          _cbor_free(item);
        } else {
          struct cbor_indefinite_string_data* data =
              (struct cbor_indefinite_string_data*)item->data;
          while (data->chunk_count > 0) {
            size_t idx = --data->chunk_count;
            cbor_item_t* chunk = data->chunks[idx];
            if (_cbor_decref_should_free(chunk)) {
              data->chunks[idx] = parent;
              parent = item;
              next_child = chunk;
              break;
            }
          }
          if (next_child == NULL) {
            _cbor_free(data->chunks);
            _cbor_free(data);
            _cbor_free(item);
          }
        }
        break;
      }
      case CBOR_TYPE_ARRAY: {
        cbor_item_t** handle = cbor_array_handle(item);
        while (item->metadata.array_metadata.end_ptr > 0) {
          size_t idx = --item->metadata.array_metadata.end_ptr;
          cbor_item_t* child = handle[idx];
          if (_cbor_decref_should_free(child)) {
            handle[idx] = parent;
            parent = item;
            next_child = child;
            break;
          }
        }
        if (next_child == NULL) {
          _cbor_free(item->data);
          _cbor_free(item);
        }
        break;
      }
      case CBOR_TYPE_MAP: {
        struct cbor_pair* handle = cbor_map_handle(item);
        while (item->metadata.map_metadata.end_ptr > 0) {
          size_t idx = item->metadata.map_metadata.end_ptr - 1;
          if (handle[idx].value != NULL) {
            cbor_item_t* val = handle[idx].value;
            handle[idx].value = NULL;
            if (_cbor_decref_should_free(val)) {
              item->metadata.map_metadata.allocated = 1;
              handle[idx].value = parent;
              parent = item;
              next_child = val;
              break;
            }
          }
          item->metadata.map_metadata.end_ptr--;
          cbor_item_t* key = handle[idx].key;
          if (_cbor_decref_should_free(key)) {
            item->metadata.map_metadata.allocated = 0;
            handle[idx].key = parent;
            parent = item;
            next_child = key;
            break;
          }
        }
        if (next_child == NULL) {
          _cbor_free(item->data);
          _cbor_free(item);
        }
        break;
      }
      case CBOR_TYPE_TAG: {
        cbor_item_t* child = item->metadata.tag_metadata.tagged_item;
        _cbor_free(item->data);
        _cbor_free(item);
        if (_cbor_decref_should_free(child)) {
          next_child = child;
        }
        break;
      }
    }

    if (next_child != NULL) {
      item = next_child;
      continue;
    }
    if (parent == NULL) {
      return;
    }
    item = parent;
    switch (item->type) {
      case CBOR_TYPE_BYTESTRING:
      case CBOR_TYPE_STRING: {
        struct cbor_indefinite_string_data* data =
            (struct cbor_indefinite_string_data*)item->data;
        parent = data->chunks[data->chunk_count];
        break;
      }
      case CBOR_TYPE_ARRAY: {
        parent = cbor_array_handle(item)[item->metadata.array_metadata.end_ptr];
        break;
      }
      case CBOR_TYPE_MAP: {
        struct cbor_pair* handle = cbor_map_handle(item);
        if (item->metadata.map_metadata.allocated == 1) {
          size_t idx = item->metadata.map_metadata.end_ptr - 1;
          parent = handle[idx].value;
          handle[idx].value = NULL;
        } else {
          parent = handle[item->metadata.map_metadata.end_ptr].key;
        }
        break;
      }
      default:  // LCOV_EXCL_START
        _CBOR_UNREACHABLE;
        return;  // LCOV_EXCL_STOP
    }
  }
}

void cbor_intermediate_decref(cbor_item_t* item) { cbor_decref(&item); }

size_t cbor_refcount(const cbor_item_t* item) { return item->refcount; }

cbor_item_t* cbor_move(cbor_item_t* item) {
  if (item == NULL) return NULL;
  item->refcount--;
  return item;
}

static bool _cbor_definite_bytestring_equal(const cbor_item_t* item1,
                                            const cbor_item_t* item2) {
  CBOR_ASSERT(cbor_isa_bytestring(item1) && cbor_bytestring_is_definite(item1));
  CBOR_ASSERT(cbor_isa_bytestring(item2) && cbor_bytestring_is_definite(item2));
  size_t len = cbor_bytestring_length(item1);
  if (len != cbor_bytestring_length(item2)) return false;
  // Empty bytestrings may have a NULL handle
  if (len == 0) return true;
  return memcmp(item1->data, item2->data, len) == 0;
}

static bool _cbor_definite_string_equal(const cbor_item_t* item1,
                                        const cbor_item_t* item2) {
  CBOR_ASSERT(cbor_isa_string(item1) && cbor_string_is_definite(item1));
  CBOR_ASSERT(cbor_isa_string(item2) && cbor_string_is_definite(item2));
  size_t len = cbor_string_length(item1);
  if (len != cbor_string_length(item2)) return false;
  // Empty strings may have a NULL handle
  if (len == 0) return true;
  return memcmp(item1->data, item2->data, len) == 0;
}

static bool _cbor_leaf_structurally_equal(const cbor_item_t* item1,
                                          const cbor_item_t* item2) {
  CBOR_ASSERT(item1->type == item2->type);
  switch (item1->type) {
    case CBOR_TYPE_UINT:
    case CBOR_TYPE_NEGINT: {
      /* Encoding width (CBOR_INT_8/16/32/64) is part of structural identity */
      if (cbor_int_get_width(item1) != cbor_int_get_width(item2)) return false;
      /* Compare the raw data bytes that back the integer value */
      static const size_t int_widths[] = {1, 2, 4, 8};
      return memcmp(item1->data, item2->data,
                    int_widths[cbor_int_get_width(item1)]) == 0;
    }

    case CBOR_TYPE_BYTESTRING: {
      /* Definite vs. indefinite encoding is structurally distinct */
      if (cbor_bytestring_is_definite(item1) !=
          cbor_bytestring_is_definite(item2)) {
        return false;
      }
      if (cbor_bytestring_is_definite(item1)) {
        return _cbor_definite_bytestring_equal(item1, item2);
      }
      /* Indefinite: chunk count and each chunk must match structurally */
      size_t count = cbor_bytestring_chunk_count(item1);
      if (count != cbor_bytestring_chunk_count(item2)) return false;
      cbor_item_t** c1 = cbor_bytestring_chunks_handle(item1);
      cbor_item_t** c2 = cbor_bytestring_chunks_handle(item2);
      for (size_t i = 0; i < count; i++) {
        if (!_cbor_definite_bytestring_equal(c1[i], c2[i])) return false;
      }
      return true;
    }

    case CBOR_TYPE_STRING: {
      /* Definite vs. indefinite encoding is structurally distinct */
      if (cbor_string_is_definite(item1) != cbor_string_is_definite(item2)) {
        return false;
      }
      if (cbor_string_is_definite(item1)) {
        return _cbor_definite_string_equal(item1, item2);
      }
      /* Indefinite: chunk boundaries are part of the structure */
      size_t count = cbor_string_chunk_count(item1);
      if (count != cbor_string_chunk_count(item2)) return false;
      cbor_item_t** c1 = cbor_string_chunks_handle(item1);
      cbor_item_t** c2 = cbor_string_chunks_handle(item2);
      for (size_t i = 0; i < count; i++) {
        if (!_cbor_definite_string_equal(c1[i], c2[i])) return false;
      }
      return true;
    }

    case CBOR_TYPE_FLOAT_CTRL: {
      /* Encoding width (CBOR_FLOAT_0/16/32/64) is part of structural identity
       */
      if (cbor_float_get_width(item1) != cbor_float_get_width(item2)) {
        return false;
      }
      if (cbor_float_ctrl_is_ctrl(item1)) {
        /* Simple/ctrl values: compare control byte */
        return cbor_ctrl_value(item1) == cbor_ctrl_value(item2);
      } else {
        /*
         * Floats: bitwise comparison of the stored representation. This treats
         * distinct NaN payloads as distinct values, consistent with structural
         * equality. Widths CBOR_FLOAT_16 and CBOR_FLOAT_32 are both backed by
         * 4 bytes (C float); CBOR_FLOAT_64 is backed by 8 bytes (C double).
         */
        size_t sz = (cbor_float_get_width(item1) == CBOR_FLOAT_64) ? 8 : 4;
        return memcmp(item1->data, item2->data, sz) == 0;
      }
    }

    default:  // LCOV_EXCL_START
      _CBOR_UNREACHABLE;
      return false;  // LCOV_EXCL_STOP
  }
}

static inline const cbor_item_t* _cbor_eq_container_child(
    const cbor_item_t* container, bool is_map, size_t idx) {
  if (is_map) {
    const struct cbor_pair* pairs = (const struct cbor_pair*)container->data;
    return (idx & 1) == 0 ? pairs[idx >> 1].key : pairs[idx >> 1].value;
  }
  return ((cbor_item_t* const*)container->data)[idx];
}

struct _cbor_eq_frame {
  const cbor_item_t* a;
  const cbor_item_t* b;
  size_t idx;
};

bool cbor_structurally_equal(const cbor_item_t* item1,
                             const cbor_item_t* item2) {
  CBOR_ASSERT(item1 != NULL);
  CBOR_ASSERT(item2 != NULL);
  if (item1 == item2) return true;
  if (item1->type != item2->type) return false;

  if (item1->type != CBOR_TYPE_ARRAY && item1->type != CBOR_TYPE_MAP &&
      item1->type != CBOR_TYPE_TAG) {
    return _cbor_leaf_structurally_equal(item1, item2);
  }

  struct _cbor_eq_frame inline_frames[_CBOR_WALKER_INLINE_STACK_SIZE];
  struct _cbor_eq_frame* frames = inline_frames;
  size_t capacity = _CBOR_WALKER_INLINE_STACK_SIZE;
  size_t depth = 0;
  bool equal = true;
  const cbor_item_t* a = item1;
  const cbor_item_t* b = item2;

  for (;;) {
    CBOR_ASSERT(a != NULL);
    CBOR_ASSERT(b != NULL);

    while (a != b && a->type == CBOR_TYPE_TAG && b->type == CBOR_TYPE_TAG) {
      if (cbor_tag_value(a) != cbor_tag_value(b)) {
        equal = false;
        goto done;
      }
      /* Access the tagged item directly to avoid refcount churn */
      a = a->metadata.tag_metadata.tagged_item;
      b = b->metadata.tag_metadata.tagged_item;
      if (a == NULL || b == NULL) {
        if (a != b) {
          equal = false;
          goto done;
        }
        goto pop_next;
      }
    }

    if (a != b) {
      if (a->type != b->type) {
        equal = false;
        goto done;
      }

      if (a->type == CBOR_TYPE_ARRAY || a->type == CBOR_TYPE_MAP) {
        bool is_map = (a->type == CBOR_TYPE_MAP);
        bool def_match =
            is_map ? (cbor_map_is_definite(a) == cbor_map_is_definite(b))
                   : (cbor_array_is_definite(a) == cbor_array_is_definite(b));
        if (!def_match) {
          equal = false;
          goto done;
        }
        size_t size = is_map ? cbor_map_size(a) : cbor_array_size(a);
        size_t size_b = is_map ? cbor_map_size(b) : cbor_array_size(b);
        if (size != size_b) {
          equal = false;
          goto done;
        }
        size_t child_count = is_map ? size * 2 : size;
        if (child_count > 0) {
          if (child_count == 1) {
            a = _cbor_eq_container_child(a, is_map, 0);
            b = _cbor_eq_container_child(b, is_map, 0);
            continue;
          }
          if (depth == capacity) {
            struct _cbor_eq_frame* grown = _cbor_grow_inline_stack(
                frames, inline_frames, sizeof(struct _cbor_eq_frame), depth,
                &capacity);
            if (grown == NULL) {
              // OOM recursive fallback: cbor_structurally_equal returns bool
              // and cannot report allocation failure (returning false on OOM
              // would silently report equal items as unequal). Instead, recurse
              // once per child pair so each recursive call gets a fresh
              // `_CBOR_WALKER_INLINE_STACK_SIZE`-frame inline stack, bounding
              // native recursion to 1 C frame per chunk of nesting levels while
              // preserving exact results.
              for (size_t i = 0; i < child_count; i++) {
                if (!cbor_structurally_equal(
                        _cbor_eq_container_child(a, is_map, i),
                        _cbor_eq_container_child(b, is_map, i))) {
                  equal = false;
                  goto done;
                }
              }
              goto pop_next;
            }
            frames = grown;
          }
          frames[depth++] = (struct _cbor_eq_frame){.a = a, .b = b, .idx = 1};
          a = _cbor_eq_container_child(a, is_map, 0);
          b = _cbor_eq_container_child(b, is_map, 0);
          continue;
        }
      } else {
        if (!_cbor_leaf_structurally_equal(a, b)) {
          equal = false;
          goto done;
        }
      }
    }

  pop_next:
    if (depth == 0) {
      break;
    }
    struct _cbor_eq_frame* top = &frames[depth - 1];
    bool is_map = (top->a->type == CBOR_TYPE_MAP);
    size_t child_count =
        is_map ? cbor_map_size(top->a) * 2 : cbor_array_size(top->a);
    size_t idx = top->idx++;
    a = _cbor_eq_container_child(top->a, is_map, idx);
    b = _cbor_eq_container_child(top->b, is_map, idx);
    if (idx + 1 == child_count) {
      depth--;
    }
  }

done:
  if (frames != inline_frames) {
    _cbor_free(frames);
  }
  return equal;
}

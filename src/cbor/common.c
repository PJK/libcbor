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
#include "internal/walker.h"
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

static bool _cbor_payload_equal(const cbor_item_t* item1,
                                const cbor_item_t* item2, size_t length) {
  // Empty strings may have a NULL handle
  return length == 0 || memcmp(item1->data, item2->data, length) == 0;
}

static bool _cbor_chunks_equal(const cbor_item_t* item1,
                               const cbor_item_t* item2) {
  const struct cbor_indefinite_string_data* data1 =
      (const struct cbor_indefinite_string_data*)item1->data;
  const struct cbor_indefinite_string_data* data2 =
      (const struct cbor_indefinite_string_data*)item2->data;
  // Chunk boundaries are part of the structure
  if (data1->chunk_count != data2->chunk_count) return false;
  for (size_t i = 0; i < data1->chunk_count; i++) {
    const cbor_item_t* chunk1 = data1->chunks[i];
    const cbor_item_t* chunk2 = data2->chunks[i];
    bool is_bytes = item1->type == CBOR_TYPE_BYTESTRING;
    size_t length =
        is_bytes ? cbor_bytestring_length(chunk1) : cbor_string_length(chunk1);
    if (length != (is_bytes ? cbor_bytestring_length(chunk2)
                            : cbor_string_length(chunk2)) ||
        !_cbor_payload_equal(chunk1, chunk2, length)) {
      return false;
    }
  }
  return true;
}

// Compares two items of the same type, other than arrays, maps, and tags. Runs
// once per item, so it reads the metadata directly: calls to the exported
// accessors cannot be inlined in shared builds.
static bool _cbor_leaf_structurally_equal(const cbor_item_t* item1,
                                          const cbor_item_t* item2) {
  CBOR_ASSERT(item1->type == item2->type);
  const union cbor_item_metadata* meta1 = &item1->metadata;
  const union cbor_item_metadata* meta2 = &item2->metadata;
  switch (item1->type) {
    case CBOR_TYPE_UINT:
    case CBOR_TYPE_NEGINT: {
      /* Encoding width (CBOR_INT_8/16/32/64) is part of structural identity */
      cbor_int_width width = meta1->int_metadata.width;
      if (width != meta2->int_metadata.width) return false;
      /* Compare the raw data bytes that back the integer value */
      static const size_t int_widths[] = {1, 2, 4, 8};
      return memcmp(item1->data, item2->data, int_widths[width]) == 0;
    }

    /* Definite vs. indefinite encoding is structurally distinct */
    case CBOR_TYPE_BYTESTRING: {
      const struct _cbor_bytestring_metadata* bytes1 =
          &meta1->bytestring_metadata;
      const struct _cbor_bytestring_metadata* bytes2 =
          &meta2->bytestring_metadata;
      if (bytes1->type != bytes2->type) return false;
      if (bytes1->type == _CBOR_METADATA_INDEFINITE) {
        return _cbor_chunks_equal(item1, item2);
      }
      return bytes1->length == bytes2->length &&
             _cbor_payload_equal(item1, item2, bytes1->length);
    }

    case CBOR_TYPE_STRING: {
      const struct _cbor_string_metadata* string1 = &meta1->string_metadata;
      const struct _cbor_string_metadata* string2 = &meta2->string_metadata;
      if (string1->type != string2->type) return false;
      if (string1->type == _CBOR_METADATA_INDEFINITE) {
        return _cbor_chunks_equal(item1, item2);
      }
      return string1->length == string2->length &&
             _cbor_payload_equal(item1, item2, string1->length);
    }

    case CBOR_TYPE_FLOAT_CTRL: {
      /* Encoding width (CBOR_FLOAT_0/16/32/64) is part of structural identity
       */
      cbor_float_width width = meta1->float_ctrl_metadata.width;
      if (width != meta2->float_ctrl_metadata.width) return false;
      if (width == CBOR_FLOAT_0) {
        /* Simple/ctrl values: compare control byte */
        return meta1->float_ctrl_metadata.ctrl ==
               meta2->float_ctrl_metadata.ctrl;
      }
      /*
       * Floats: bitwise comparison of the stored representation. This treats
       * distinct NaN payloads as distinct values, consistent with structural
       * equality. Widths CBOR_FLOAT_16 and CBOR_FLOAT_32 are both backed by
       * 4 bytes (C float); CBOR_FLOAT_64 is backed by 8 bytes (C double).
       */
      return memcmp(item1->data, item2->data, width == CBOR_FLOAT_64 ? 8 : 4) ==
             0;
    }

    default:  // LCOV_EXCL_START
      _CBOR_UNREACHABLE;
      return false;  // LCOV_EXCL_STOP
  }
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

  // Containers with children left to compare after the current one
  struct _cbor_eq_frame inline_frames[_CBOR_WALKER_INLINE_STACK_SIZE];
  struct _cbor_eq_frame* frames = inline_frames;
  size_t capacity = _CBOR_WALKER_INLINE_STACK_SIZE;
  size_t depth = 0;
  // The containers being compared, and the next child to look at
  struct _cbor_eq_frame top = {.a = NULL, .b = NULL, .idx = 0};
  size_t child_count = 0;
  bool is_map = false;

  bool equal = false;
  const cbor_item_t* a = item1;
  const cbor_item_t* b = item2;

  for (;;) {
    while (a != b && a->type == CBOR_TYPE_TAG && b->type == CBOR_TYPE_TAG) {
      if (a->metadata.tag_metadata.value != b->metadata.tag_metadata.value) {
        goto done;
      }
      a = a->metadata.tag_metadata.tagged_item;
      b = b->metadata.tag_metadata.tagged_item;
      // Two tags with no item set are equal, and a == b then
      if (a != b && (a == NULL || b == NULL)) goto done;
    }

    if (a != b) {
      if (a->type != b->type) goto done;
      if (!_cbor_is_container(a)) {
        if (!_cbor_leaf_structurally_equal(a, b)) goto done;
      } else {
        size_t new_child_count = _cbor_container_child_count(a);
        if (_cbor_container_is_definite(a) != _cbor_container_is_definite(b) ||
            new_child_count != _cbor_container_child_count(b)) {
          goto done;
        }
        if (new_child_count > 0) {
          // Nothing to come back to after the last child
          bool push = top.idx < child_count;
          if (push && depth == capacity) {
            struct _cbor_eq_frame* grown = _cbor_grow_inline_stack(
                frames, inline_frames, sizeof(struct _cbor_eq_frame), depth,
                &capacity);
            if (grown == NULL) {
              // There is no way to report an allocation failure, and returning
              // false would be wrong. Recurse instead: the call starts with an
              // empty inline stack, so this uses one C frame per
              // `_CBOR_WALKER_INLINE_STACK_SIZE` levels.
              if (!cbor_structurally_equal(a, b)) goto done;
              goto next_child;
            }
            frames = grown;
          }
          if (push) frames[depth++] = top;
          top = (struct _cbor_eq_frame){.a = a, .b = b, .idx = 0};
          child_count = new_child_count;
          is_map = a->type == CBOR_TYPE_MAP;
        }
      }
    }

  next_child:
    if (top.idx == child_count) {
      if (depth == 0) {
        equal = true;
        goto done;
      }
      // Only containers with children left are pushed
      top = frames[--depth];
      child_count = _cbor_container_child_count(top.a);
      is_map = top.a->type == CBOR_TYPE_MAP;
    }
    a = _cbor_container_child(top.a, is_map, top.idx);
    b = _cbor_container_child(top.b, is_map, top.idx);
    top.idx++;
  }

done:
  if (frames != inline_frames) {
    _cbor_free(frames);
  }
  return equal;
}

/*
 * SPDX-FileCopyrightText: 2014-2026 Pavel Kalvoda <me@pavelkalvoda.com>
 * SPDX-License-Identifier: MIT
 */

#include "serialization.h"
#include <string.h>
#include "cbor/arrays.h"
#include "cbor/bytestrings.h"
#include "cbor/floats_ctrls.h"
#include "cbor/ints.h"
#include "cbor/maps.h"
#include "cbor/strings.h"
#include "cbor/tags.h"
#include "encoding.h"
#include "internal/memory_utils.h"

/** Largest integer that can be encoded as embedded in the item leading byte. */
const uint64_t kMaxEmbeddedInt = 23;

/** How many bytes will a tag for a nested item of a given `size` take when
 * encoded.*/
size_t _cbor_encoded_header_size(uint64_t size) {
  if (size <= kMaxEmbeddedInt) {
    return 1;
  } else if (size <= UINT8_MAX) {
    return 2;
  } else if (size <= UINT16_MAX) {
    return 3;
  } else if (size <= UINT32_MAX) {
    return 5;
  } else {
    return 9;
  }
}

static inline bool _cbor_add_serialized_size(size_t* total, size_t delta) {
  if (delta == 0 || !_cbor_safe_to_add(*total, delta)) {
    *total = 0;
    return false;
  }
  *total += delta;
  return true;
}

static inline const cbor_item_t* _cbor_ser_container_child(
    const cbor_item_t* container, bool is_map, size_t idx) {
  if (is_map) {
    const struct cbor_pair* pairs = (const struct cbor_pair*)container->data;
    return (idx & 1) == 0 ? pairs[idx >> 1].key : pairs[idx >> 1].value;
  }
  return ((cbor_item_t* const*)container->data)[idx];
}

static bool _cbor_leaf_serialized_size(const cbor_item_t* item, size_t* total) {
  switch (item->type) {
    case CBOR_TYPE_UINT:
    case CBOR_TYPE_NEGINT:
      CBOR_ASSERT(cbor_int_get_width(item) >= CBOR_INT_8 &&
                  cbor_int_get_width(item) <= CBOR_INT_64);
      switch (item->metadata.int_metadata.width) {
        case CBOR_INT_8:
          return _cbor_add_serialized_size(
              total, cbor_get_uint8(item) <= kMaxEmbeddedInt ? 1 : 2);
        case CBOR_INT_16:
          return _cbor_add_serialized_size(total, 3);
        case CBOR_INT_32:
          return _cbor_add_serialized_size(total, 5);
        case CBOR_INT_64:
          return _cbor_add_serialized_size(total, 9);
        default:  // LCOV_EXCL_START
          _CBOR_UNREACHABLE;
          *total = 0;
          return false;  // LCOV_EXCL_STOP
      }
    case CBOR_TYPE_BYTESTRING: {
      if (item->metadata.bytestring_metadata.type == _CBOR_METADATA_DEFINITE) {
        size_t len = item->metadata.bytestring_metadata.length;
        if (!_cbor_add_serialized_size(total, _cbor_encoded_header_size(len))) {
          return false;
        }
        return len == 0 || _cbor_add_serialized_size(total, len);
      }
      if (!_cbor_add_serialized_size(total, 2)) {
        return false;
      }
      const struct cbor_indefinite_string_data* data =
          (const struct cbor_indefinite_string_data*)item->data;
      for (size_t i = 0; i < data->chunk_count; i++) {
        CBOR_ASSERT(cbor_bytestring_is_definite(data->chunks[i]));
        size_t len = data->chunks[i]->metadata.bytestring_metadata.length;
        if (!_cbor_add_serialized_size(total, _cbor_encoded_header_size(len))) {
          return false;
        }
        if (len > 0 && !_cbor_add_serialized_size(total, len)) {
          return false;
        }
      }
      return true;
    }
    case CBOR_TYPE_STRING: {
      if (item->metadata.string_metadata.type == _CBOR_METADATA_DEFINITE) {
        size_t len = item->metadata.string_metadata.length;
        if (!_cbor_add_serialized_size(total, _cbor_encoded_header_size(len))) {
          return false;
        }
        return len == 0 || _cbor_add_serialized_size(total, len);
      }
      if (!_cbor_add_serialized_size(total, 2)) {
        return false;
      }
      const struct cbor_indefinite_string_data* data =
          (const struct cbor_indefinite_string_data*)item->data;
      for (size_t i = 0; i < data->chunk_count; i++) {
        CBOR_ASSERT(cbor_string_is_definite(data->chunks[i]));
        size_t len = data->chunks[i]->metadata.string_metadata.length;
        if (!_cbor_add_serialized_size(total, _cbor_encoded_header_size(len))) {
          return false;
        }
        if (len > 0 && !_cbor_add_serialized_size(total, len)) {
          return false;
        }
      }
      return true;
    }
    case CBOR_TYPE_FLOAT_CTRL:
      CBOR_ASSERT(cbor_float_get_width(item) >= CBOR_FLOAT_0 &&
                  cbor_float_get_width(item) <= CBOR_FLOAT_64);
      switch (item->metadata.float_ctrl_metadata.width) {
        case CBOR_FLOAT_0:
          return _cbor_add_serialized_size(
              total, _cbor_encoded_header_size(
                         item->metadata.float_ctrl_metadata.ctrl));
        case CBOR_FLOAT_16:
          return _cbor_add_serialized_size(total, 3);
        case CBOR_FLOAT_32:
          return _cbor_add_serialized_size(total, 5);
        case CBOR_FLOAT_64:
          return _cbor_add_serialized_size(total, 9);
        default:  // LCOV_EXCL_START
          _CBOR_UNREACHABLE;
          *total = 0;
          return false;  // LCOV_EXCL_STOP
      }
    default:  // LCOV_EXCL_START
      _CBOR_UNREACHABLE;
      *total = 0;
      return false;  // LCOV_EXCL_STOP
  }
}

struct _cbor_size_frame {
  const cbor_item_t* item;
  size_t idx;
};

size_t cbor_serialized_size(const cbor_item_t* item) {
  CBOR_ASSERT(item != NULL);
  CBOR_ASSERT_VALID_TYPE(item->type);

  if (item->type != CBOR_TYPE_ARRAY && item->type != CBOR_TYPE_MAP &&
      item->type != CBOR_TYPE_TAG) {
    size_t total = 0;
    (void)_cbor_leaf_serialized_size(item, &total);
    return total;
  }

  struct _cbor_size_frame inline_frames[_CBOR_WALKER_INLINE_STACK_SIZE];
  struct _cbor_size_frame* frames = inline_frames;
  size_t capacity = _CBOR_WALKER_INLINE_STACK_SIZE;
  size_t depth = 0;
  size_t total = 0;
  const cbor_item_t* cur = item;

  for (;;) {
    CBOR_ASSERT(cur != NULL);
    CBOR_ASSERT_VALID_TYPE(cur->type);

    while (cur->type == CBOR_TYPE_TAG) {
      if (!_cbor_add_serialized_size(
              &total,
              _cbor_encoded_header_size(cur->metadata.tag_metadata.value))) {
        goto done;
      }
      cur = cur->metadata.tag_metadata.tagged_item;
      if (cur == NULL) {
        total = 0;
        goto done;
      }
      CBOR_ASSERT_VALID_TYPE(cur->type);
    }

    if (cur->type == CBOR_TYPE_ARRAY || cur->type == CBOR_TYPE_MAP) {
      bool is_map = (cur->type == CBOR_TYPE_MAP);
      size_t count = is_map ? cur->metadata.map_metadata.end_ptr
                            : cur->metadata.array_metadata.end_ptr;
      bool is_def =
          is_map
              ? (cur->metadata.map_metadata.type == _CBOR_METADATA_DEFINITE)
              : (cur->metadata.array_metadata.type == _CBOR_METADATA_DEFINITE);
      size_t header = is_def ? _cbor_encoded_header_size(count) : 2;
      if (!_cbor_add_serialized_size(&total, header)) {
        goto done;
      }
      size_t child_count = is_map ? count * 2 : count;
      if (child_count > 0) {
        if (child_count == 1) {
          cur = _cbor_ser_container_child(cur, is_map, 0);
          continue;
        }
        if (depth == capacity) {
          struct _cbor_size_frame* grown = _cbor_grow_inline_stack(
              frames, inline_frames, sizeof(struct _cbor_size_frame), depth,
              &capacity);
          if (grown == NULL) {
            // OOM recursive fallback: cbor_serialized_size returns 0 only on
            // size_t overflow or an unset tag, not allocation failure. When
            // heap spillover fails (e.g. under a tight capping allocator),
            // recurse once per child so each recursive invocation gets a fresh
            // `_CBOR_WALKER_INLINE_STACK_SIZE`-frame inline stack, bounding
            // native recursion to 1 C frame per chunk of nesting levels.
            for (size_t i = 0; i < child_count; i++) {
              size_t child_size = cbor_serialized_size(
                  _cbor_ser_container_child(cur, is_map, i));
              if (!_cbor_add_serialized_size(&total, child_size)) {
                goto done;
              }
            }
            goto pop_next;
          }
          frames = grown;
        }
        frames[depth++] = (struct _cbor_size_frame){.item = cur, .idx = 1};
        cur = _cbor_ser_container_child(cur, is_map, 0);
        continue;
      }
    } else {
      if (!_cbor_leaf_serialized_size(cur, &total)) {
        goto done;
      }
    }

  pop_next:
    if (depth == 0) {
      break;
    }
    struct _cbor_size_frame* top = &frames[depth - 1];
    bool is_map = (top->item->type == CBOR_TYPE_MAP);
    size_t child_count = is_map ? top->item->metadata.map_metadata.end_ptr * 2
                                : top->item->metadata.array_metadata.end_ptr;
    size_t idx = top->idx++;
    cur = _cbor_ser_container_child(top->item, is_map, idx);
    if (idx + 1 == child_count) {
      depth--;
    }
  }

done:
  if (frames != inline_frames) {
    _cbor_free(frames);
  }
  return total;
}

static inline size_t _cbor_serialize_uint_inline(const cbor_item_t* item,
                                                 unsigned char* buffer,
                                                 size_t buffer_size) {
  CBOR_ASSERT(cbor_isa_uint(item));
  CBOR_ASSERT(cbor_int_get_width(item) >= CBOR_INT_8 &&
              cbor_int_get_width(item) <= CBOR_INT_64);
  // cppcheck-suppress missingReturn
  switch (item->metadata.int_metadata.width) {
    case CBOR_INT_8:
      return cbor_encode_uint8(cbor_get_uint8(item), buffer, buffer_size);
    case CBOR_INT_16:
      return cbor_encode_uint16(cbor_get_uint16(item), buffer, buffer_size);
    case CBOR_INT_32:
      return cbor_encode_uint32(cbor_get_uint32(item), buffer, buffer_size);
    case CBOR_INT_64:
      return cbor_encode_uint64(cbor_get_uint64(item), buffer, buffer_size);
    default:  // LCOV_EXCL_START
      _CBOR_UNREACHABLE;
      return 0;  // LCOV_EXCL_STOP
  }
}

static inline size_t _cbor_serialize_negint_inline(const cbor_item_t* item,
                                                   unsigned char* buffer,
                                                   size_t buffer_size) {
  CBOR_ASSERT(cbor_isa_negint(item));
  CBOR_ASSERT(cbor_int_get_width(item) >= CBOR_INT_8 &&
              cbor_int_get_width(item) <= CBOR_INT_64);
  // cppcheck-suppress missingReturn
  switch (item->metadata.int_metadata.width) {
    case CBOR_INT_8:
      return cbor_encode_negint8(cbor_get_uint8(item), buffer, buffer_size);
    case CBOR_INT_16:
      return cbor_encode_negint16(cbor_get_uint16(item), buffer, buffer_size);
    case CBOR_INT_32:
      return cbor_encode_negint32(cbor_get_uint32(item), buffer, buffer_size);
    case CBOR_INT_64:
      return cbor_encode_negint64(cbor_get_uint64(item), buffer, buffer_size);
    default:  // LCOV_EXCL_START
      _CBOR_UNREACHABLE;
      return 0;  // LCOV_EXCL_STOP
  }
}

static inline size_t _cbor_serialize_definite_bytestring(
    const cbor_item_t* item, unsigned char* buffer, size_t buffer_size) {
  CBOR_ASSERT(cbor_isa_bytestring(item));
  CBOR_ASSERT(cbor_bytestring_is_definite(item));
  size_t length = item->metadata.bytestring_metadata.length;
  size_t written = cbor_encode_bytestring_start(length, buffer, buffer_size);
  if (written > 0 && (buffer_size - written >= length)) {
    // Empty bytestrings may have a NULL handle
    if (length > 0) {
      memcpy(buffer + written, item->data, length);
    }
    return written + length;
  }
  return 0;
}

static size_t _cbor_serialize_indef_bytestring(const cbor_item_t* item,
                                               unsigned char* buffer,
                                               size_t buffer_size) {
  CBOR_ASSERT(cbor_bytestring_is_indefinite(item));
  const struct cbor_indefinite_string_data* data =
      (const struct cbor_indefinite_string_data*)item->data;
  size_t written = cbor_encode_indef_bytestring_start(buffer, buffer_size);
  if (written == 0) return 0;

  for (size_t i = 0; i < data->chunk_count; i++) {
    size_t chunk_written = _cbor_serialize_definite_bytestring(
        data->chunks[i], buffer + written, buffer_size - written);
    if (chunk_written == 0) return 0;
    written += chunk_written;
  }

  size_t break_written =
      cbor_encode_break(buffer + written, buffer_size - written);
  if (break_written == 0) return 0;
  return written + break_written;
}

static inline size_t _cbor_serialize_bytestring_inline(const cbor_item_t* item,
                                                       unsigned char* buffer,
                                                       size_t buffer_size) {
  CBOR_ASSERT(cbor_isa_bytestring(item));
  if (item->metadata.bytestring_metadata.type == _CBOR_METADATA_DEFINITE) {
    return _cbor_serialize_definite_bytestring(item, buffer, buffer_size);
  }
  return _cbor_serialize_indef_bytestring(item, buffer, buffer_size);
}

static inline size_t _cbor_serialize_definite_string(const cbor_item_t* item,
                                                     unsigned char* buffer,
                                                     size_t buffer_size) {
  CBOR_ASSERT(cbor_isa_string(item));
  CBOR_ASSERT(cbor_string_is_definite(item));
  size_t length = item->metadata.string_metadata.length;
  size_t written = cbor_encode_string_start(length, buffer, buffer_size);
  if (written && (buffer_size - written >= length)) {
    // Empty strings may have a NULL handle
    if (length > 0) {
      memcpy(buffer + written, item->data, length);
    }
    return written + length;
  }
  return 0;
}

static size_t _cbor_serialize_indef_string(const cbor_item_t* item,
                                           unsigned char* buffer,
                                           size_t buffer_size) {
  CBOR_ASSERT(cbor_string_is_indefinite(item));
  const struct cbor_indefinite_string_data* data =
      (const struct cbor_indefinite_string_data*)item->data;
  size_t written = cbor_encode_indef_string_start(buffer, buffer_size);
  if (written == 0) return 0;

  for (size_t i = 0; i < data->chunk_count; i++) {
    size_t chunk_written = _cbor_serialize_definite_string(
        data->chunks[i], buffer + written, buffer_size - written);
    if (chunk_written == 0) return 0;
    written += chunk_written;
  }

  size_t break_written =
      cbor_encode_break(buffer + written, buffer_size - written);
  if (break_written == 0) return 0;
  return written + break_written;
}

static inline size_t _cbor_serialize_string_inline(const cbor_item_t* item,
                                                   unsigned char* buffer,
                                                   size_t buffer_size) {
  CBOR_ASSERT(cbor_isa_string(item));
  if (item->metadata.string_metadata.type == _CBOR_METADATA_DEFINITE) {
    return _cbor_serialize_definite_string(item, buffer, buffer_size);
  }
  return _cbor_serialize_indef_string(item, buffer, buffer_size);
}

static inline size_t _cbor_serialize_float_ctrl_inline(const cbor_item_t* item,
                                                       unsigned char* buffer,
                                                       size_t buffer_size) {
  CBOR_ASSERT(cbor_isa_float_ctrl(item));
  CBOR_ASSERT(cbor_float_get_width(item) >= CBOR_FLOAT_0 &&
              cbor_float_get_width(item) <= CBOR_FLOAT_64);
  // cppcheck-suppress missingReturn
  switch (item->metadata.float_ctrl_metadata.width) {
    case CBOR_FLOAT_0:
      /* CTRL - special treatment */
      return cbor_encode_ctrl(item->metadata.float_ctrl_metadata.ctrl, buffer,
                              buffer_size);
    case CBOR_FLOAT_16:
      return cbor_encode_half(cbor_float_get_float2(item), buffer, buffer_size);
    case CBOR_FLOAT_32:
      return cbor_encode_single(cbor_float_get_float4(item), buffer,
                                buffer_size);
    case CBOR_FLOAT_64:
      return cbor_encode_double(cbor_float_get_float8(item), buffer,
                                buffer_size);
    default:  // LCOV_EXCL_START
      _CBOR_UNREACHABLE;
      return 0;  // LCOV_EXCL_STOP
  }
}

struct _cbor_ser_frame {
  const cbor_item_t* item;
  size_t idx;
  size_t breaks;
};

static size_t _cbor_serialize_iter(const cbor_item_t* cur,
                                   unsigned char* buffer, size_t buffer_size) {
  struct _cbor_ser_frame inline_frames[_CBOR_WALKER_INLINE_STACK_SIZE];
  struct _cbor_ser_frame* frames = inline_frames;
  size_t capacity = _CBOR_WALKER_INLINE_STACK_SIZE;
  size_t depth = 0;
  size_t written = 0;
  size_t pending_breaks = 0;

  for (;;) {
    CBOR_ASSERT(cur != NULL);
    CBOR_ASSERT_VALID_TYPE(cur->type);

    while (cur->type == CBOR_TYPE_TAG) {
      size_t w = cbor_encode_tag(cur->metadata.tag_metadata.value,
                                 buffer + written, buffer_size - written);
      if (w == 0) goto fail;
      written += w;
      cur = cur->metadata.tag_metadata.tagged_item;
      if (cur == NULL) goto fail;
      CBOR_ASSERT_VALID_TYPE(cur->type);
    }

    if (cur->type == CBOR_TYPE_ARRAY || cur->type == CBOR_TYPE_MAP) {
      bool is_map = (cur->type == CBOR_TYPE_MAP);
      size_t count = is_map ? cur->metadata.map_metadata.end_ptr
                            : cur->metadata.array_metadata.end_ptr;
      bool is_def =
          is_map
              ? (cur->metadata.map_metadata.type == _CBOR_METADATA_DEFINITE)
              : (cur->metadata.array_metadata.type == _CBOR_METADATA_DEFINITE);
      size_t w;
      if (is_map) {
        w = is_def ? cbor_encode_map_start(count, buffer + written,
                                           buffer_size - written)
                   : cbor_encode_indef_map_start(buffer + written,
                                                 buffer_size - written);
      } else {
        w = is_def ? cbor_encode_array_start(count, buffer + written,
                                             buffer_size - written)
                   : cbor_encode_indef_array_start(buffer + written,
                                                   buffer_size - written);
      }
      if (w == 0) goto fail;
      written += w;

      size_t child_count = is_map ? count * 2 : count;
      if (child_count > 0) {
        if (child_count == 1) {
          if (!is_def) {
            pending_breaks++;
          }
          cur = _cbor_ser_container_child(cur, is_map, 0);
          continue;
        }
        if (depth == capacity) {
          struct _cbor_ser_frame* grown = _cbor_grow_inline_stack(
              frames, inline_frames, sizeof(struct _cbor_ser_frame), depth,
              &capacity);
          if (grown == NULL) {
            // OOM recursive fallback: cbor_serialize* into a caller-provided
            // buffer must not fail due to traversal-stack OOM (and
            // cbor_serialize_alloc relies on written == serialized_size).
            // Recursing once per child gives each call a fresh
            // `_CBOR_WALKER_INLINE_STACK_SIZE`-frame inline stack (1 C call
            // frame per chunk of nesting levels). `pending_breaks` still holds
            // any enclosing tail breaks, which are emitted right after `cur`'s
            // own break at `finish_node`.
            for (size_t i = 0; i < child_count; i++) {
              size_t child_w = _cbor_serialize_iter(
                  _cbor_ser_container_child(cur, is_map, i), buffer + written,
                  buffer_size - written);
              if (child_w == 0) goto fail;
              written += child_w;
            }
            if (!is_def) {
              pending_breaks++;
            }
            goto finish_node;
          }
          frames = grown;
        }
        frames[depth++] = (struct _cbor_ser_frame){
            .item = cur, .idx = 1, .breaks = pending_breaks};
        pending_breaks = 0;
        cur = _cbor_ser_container_child(cur, is_map, 0);
        continue;
      }
      if (!is_def) {
        pending_breaks++;
      }
    } else {
      size_t w;
      switch (cur->type) {
        case CBOR_TYPE_UINT:
          w = _cbor_serialize_uint_inline(cur, buffer + written,
                                          buffer_size - written);
          break;
        case CBOR_TYPE_NEGINT:
          w = _cbor_serialize_negint_inline(cur, buffer + written,
                                            buffer_size - written);
          break;
        case CBOR_TYPE_BYTESTRING:
          w = _cbor_serialize_bytestring_inline(cur, buffer + written,
                                                buffer_size - written);
          break;
        case CBOR_TYPE_STRING:
          w = _cbor_serialize_string_inline(cur, buffer + written,
                                            buffer_size - written);
          break;
        case CBOR_TYPE_FLOAT_CTRL:
          w = _cbor_serialize_float_ctrl_inline(cur, buffer + written,
                                                buffer_size - written);
          break;
        default:  // LCOV_EXCL_START
          _CBOR_UNREACHABLE;
          w = 0;
          break;  // LCOV_EXCL_STOP
      }
      if (w == 0) goto fail;
      written += w;
    }

  finish_node:
    while (pending_breaks > 0) {
      size_t break_w =
          cbor_encode_break(buffer + written, buffer_size - written);
      if (break_w == 0) goto fail;
      written += break_w;
      pending_breaks--;
    }

    if (depth == 0) {
      break;
    }
    struct _cbor_ser_frame* top = &frames[depth - 1];
    bool is_map = (top->item->type == CBOR_TYPE_MAP);
    size_t child_count = is_map ? top->item->metadata.map_metadata.end_ptr * 2
                                : top->item->metadata.array_metadata.end_ptr;
    size_t idx = top->idx++;
    cur = _cbor_ser_container_child(top->item, is_map, idx);
    if (idx + 1 == child_count) {
      bool is_def = is_map ? (top->item->metadata.map_metadata.type ==
                              _CBOR_METADATA_DEFINITE)
                           : (top->item->metadata.array_metadata.type ==
                              _CBOR_METADATA_DEFINITE);
      pending_breaks = top->breaks + (is_def ? 0 : 1);
      depth--;
    }
  }

  if (frames != inline_frames) {
    _cbor_free(frames);
  }
  return written;

fail:
  if (frames != inline_frames) {
    _cbor_free(frames);
  }
  return 0;
}

size_t cbor_serialize(const cbor_item_t* item, unsigned char* buffer,
                      size_t buffer_size) {
  CBOR_ASSERT(item != NULL);
  CBOR_ASSERT_VALID_TYPE(item->type);
  switch (item->type) {
    case CBOR_TYPE_UINT:
      return cbor_serialize_uint(item, buffer, buffer_size);
    case CBOR_TYPE_NEGINT:
      return cbor_serialize_negint(item, buffer, buffer_size);
    case CBOR_TYPE_BYTESTRING:
      return cbor_serialize_bytestring(item, buffer, buffer_size);
    case CBOR_TYPE_STRING:
      return cbor_serialize_string(item, buffer, buffer_size);
    case CBOR_TYPE_ARRAY:
    case CBOR_TYPE_MAP:
    case CBOR_TYPE_TAG:
      return _cbor_serialize_iter(item, buffer, buffer_size);
    case CBOR_TYPE_FLOAT_CTRL:
      return cbor_serialize_float_ctrl(item, buffer, buffer_size);
    default:  // LCOV_EXCL_START
      _CBOR_UNREACHABLE;
      return 0;  // LCOV_EXCL_STOP
  }
}

size_t cbor_serialize_alloc(const cbor_item_t* item, unsigned char** buffer,
                            size_t* buffer_size) {
  *buffer = NULL;
  size_t serialized_size = cbor_serialized_size(item);
  if (serialized_size == 0) {
    if (buffer_size != NULL) *buffer_size = 0;
    return 0;
  }
  *buffer = _cbor_malloc(serialized_size);
  if (*buffer == NULL) {
    if (buffer_size != NULL) *buffer_size = 0;
    return 0;
  }

  size_t written = cbor_serialize(item, *buffer, serialized_size);
  CBOR_ASSERT(written == serialized_size);
  if (buffer_size != NULL) *buffer_size = serialized_size;
  return written;
}

size_t cbor_serialize_uint(const cbor_item_t* item, unsigned char* buffer,
                           size_t buffer_size) {
  return _cbor_serialize_uint_inline(item, buffer, buffer_size);
}

size_t cbor_serialize_negint(const cbor_item_t* item, unsigned char* buffer,
                             size_t buffer_size) {
  return _cbor_serialize_negint_inline(item, buffer, buffer_size);
}

size_t cbor_serialize_bytestring(const cbor_item_t* item, unsigned char* buffer,
                                 size_t buffer_size) {
  return _cbor_serialize_bytestring_inline(item, buffer, buffer_size);
}

size_t cbor_serialize_string(const cbor_item_t* item, unsigned char* buffer,
                             size_t buffer_size) {
  return _cbor_serialize_string_inline(item, buffer, buffer_size);
}

size_t cbor_serialize_array(const cbor_item_t* item, unsigned char* buffer,
                            size_t buffer_size) {
  CBOR_ASSERT(cbor_isa_array(item));
  return _cbor_serialize_iter(item, buffer, buffer_size);
}

size_t cbor_serialize_map(const cbor_item_t* item, unsigned char* buffer,
                          size_t buffer_size) {
  CBOR_ASSERT(cbor_isa_map(item));
  return _cbor_serialize_iter(item, buffer, buffer_size);
}

size_t cbor_serialize_tag(const cbor_item_t* item, unsigned char* buffer,
                          size_t buffer_size) {
  CBOR_ASSERT(cbor_isa_tag(item));
  return _cbor_serialize_iter(item, buffer, buffer_size);
}

size_t cbor_serialize_float_ctrl(const cbor_item_t* item, unsigned char* buffer,
                                 size_t buffer_size) {
  return _cbor_serialize_float_ctrl_inline(item, buffer, buffer_size);
}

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
#include "internal/encoders.h"
#include "internal/memory_utils.h"
#include "internal/walker.h"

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

static inline size_t _cbor_definite_payload_size(size_t length) {
  size_t header = _cbor_encoded_header_size(length);
  if (length == 0) return header;
  return _cbor_safe_signaling_add(header, length);
}

static size_t _cbor_leaf_serialized_size(const cbor_item_t* item) {
  switch (item->type) {
    case CBOR_TYPE_UINT:
    case CBOR_TYPE_NEGINT:
      CBOR_ASSERT(cbor_int_get_width(item) >= CBOR_INT_8 &&
                  cbor_int_get_width(item) <= CBOR_INT_64);
      switch (item->metadata.int_metadata.width) {
        case CBOR_INT_8:
          return cbor_get_uint8(item) <= kMaxEmbeddedInt ? 1 : 2;
        case CBOR_INT_16:
          return 3;
        case CBOR_INT_32:
          return 5;
        case CBOR_INT_64:
          return 9;
        default:  // LCOV_EXCL_START
          _CBOR_UNREACHABLE;
          return 0;  // LCOV_EXCL_STOP
      }
    case CBOR_TYPE_BYTESTRING: {
      if (item->metadata.bytestring_metadata.type == _CBOR_METADATA_DEFINITE) {
        return _cbor_definite_payload_size(
            item->metadata.bytestring_metadata.length);
      }
      size_t size = 2;
      const struct cbor_indefinite_string_data* data =
          (const struct cbor_indefinite_string_data*)item->data;
      for (size_t i = 0; i < data->chunk_count; i++) {
        CBOR_ASSERT(cbor_bytestring_is_definite(data->chunks[i]));
        size = _cbor_safe_signaling_add(
            size, _cbor_definite_payload_size(
                      data->chunks[i]->metadata.bytestring_metadata.length));
      }
      return size;
    }
    case CBOR_TYPE_STRING: {
      if (item->metadata.string_metadata.type == _CBOR_METADATA_DEFINITE) {
        return _cbor_definite_payload_size(
            item->metadata.string_metadata.length);
      }
      size_t size = 2;
      const struct cbor_indefinite_string_data* data =
          (const struct cbor_indefinite_string_data*)item->data;
      for (size_t i = 0; i < data->chunk_count; i++) {
        CBOR_ASSERT(cbor_string_is_definite(data->chunks[i]));
        size = _cbor_safe_signaling_add(
            size, _cbor_definite_payload_size(
                      data->chunks[i]->metadata.string_metadata.length));
      }
      return size;
    }
    case CBOR_TYPE_FLOAT_CTRL:
      CBOR_ASSERT(cbor_float_get_width(item) >= CBOR_FLOAT_0 &&
                  cbor_float_get_width(item) <= CBOR_FLOAT_64);
      switch (item->metadata.float_ctrl_metadata.width) {
        case CBOR_FLOAT_0: {
          const uint8_t value = item->metadata.float_ctrl_metadata.ctrl;
          // Ctrl items cannot hold reserved values, see cbor_set_ctrl
          CBOR_ASSERT(!_cbor_is_reserved_simple_value(value));
          return value <= kMaxEmbeddedInt ? 1 : 2;
        }
        case CBOR_FLOAT_16:
          return 3;
        case CBOR_FLOAT_32:
          return 5;
        case CBOR_FLOAT_64:
          return 9;
        default:  // LCOV_EXCL_START
          _CBOR_UNREACHABLE;
          return 0;  // LCOV_EXCL_STOP
      }
    default:  // LCOV_EXCL_START
      _CBOR_UNREACHABLE;
      return 0;  // LCOV_EXCL_STOP
  }
}

struct _cbor_size_frame {
  const cbor_item_t* item;
  size_t idx;
};

size_t cbor_serialized_size(const cbor_item_t* item) {
  CBOR_ASSERT(item != NULL);
  CBOR_ASSERT_VALID_TYPE(item->type);

  if (!_cbor_is_container(item) && item->type != CBOR_TYPE_TAG) {
    return _cbor_leaf_serialized_size(item);
  }

  // Containers with children left to measure after the current one
  struct _cbor_size_frame inline_frames[_CBOR_WALKER_INLINE_STACK_SIZE];
  struct _cbor_size_frame* frames = inline_frames;
  size_t capacity = _CBOR_WALKER_INLINE_STACK_SIZE;
  size_t depth = 0;
  // The container being measured, and its next child
  struct _cbor_size_frame top = {.item = NULL, .idx = 0};
  size_t child_count = 0;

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

    if (!_cbor_is_container(cur)) {
      if (!_cbor_add_serialized_size(&total, _cbor_leaf_serialized_size(cur))) {
        goto done;
      }
    } else {
      const size_t cur_child_count = _cbor_container_child_count(cur);
      const size_t header_size =
          _cbor_container_is_definite(cur)
              ? _cbor_encoded_header_size(cur->type == CBOR_TYPE_MAP
                                              ? cur_child_count / 2
                                              : cur_child_count)
              : 2;  // The start and break bytes
      if (cur_child_count == 1) {
        // Like a tag, there is nothing to come back to
        if (!_cbor_add_serialized_size(&total, header_size)) goto done;
        cur = _cbor_container_children(cur)[0];
        continue;
      }
      // Nothing to come back to after the last child
      const bool push = cur_child_count > 0 && top.idx < child_count;
      if (push && depth == capacity) {
        struct _cbor_size_frame* grown = _cbor_grow_inline_stack(
            frames, inline_frames, sizeof(struct _cbor_size_frame), depth,
            &capacity);
        if (grown == NULL) {
          // The result must not depend on allocations. Recurse instead, see
          // cbor_structurally_equal.
          if (!_cbor_add_serialized_size(&total, cbor_serialized_size(cur))) {
            goto done;
          }
          goto next_child;
        }
        frames = grown;
      }

      if (!_cbor_add_serialized_size(&total, header_size)) goto done;
      if (cur_child_count > 0) {
        if (push) frames[depth++] = top;
        top = (struct _cbor_size_frame){.item = cur, .idx = 0};
        child_count = cur_child_count;
      }
    }

  next_child:
    if (top.idx == child_count) {
      if (depth == 0) goto done;
      // Only containers with children left are pushed
      top = frames[--depth];
      child_count = _cbor_container_child_count(top.item);
    }
    cur = _cbor_container_children(top.item)[top.idx++];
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
  // Break bytes to write after the last child: one if the container itself is
  // indefinite, and those of the containers that it is the last child of
  size_t breaks;
};

// Write the first byte or bytes of an array or map
static size_t _cbor_serialize_container_start(const cbor_item_t* item,
                                              unsigned char* buffer,
                                              size_t buffer_size) {
  const bool is_definite = _cbor_container_is_definite(item);
  if (item->type == CBOR_TYPE_MAP) {
    return is_definite
               ? cbor_encode_map_start(item->metadata.map_metadata.end_ptr,
                                       buffer, buffer_size)
               : cbor_encode_indef_map_start(buffer, buffer_size);
  }
  return is_definite
             ? cbor_encode_array_start(item->metadata.array_metadata.end_ptr,
                                       buffer, buffer_size)
             : cbor_encode_indef_array_start(buffer, buffer_size);
}

static size_t _cbor_serialize_iter(const cbor_item_t* cur,
                                   unsigned char* buffer, size_t buffer_size) {
  // Containers with children left to serialize after the current one
  struct _cbor_ser_frame inline_frames[_CBOR_WALKER_INLINE_STACK_SIZE];
  struct _cbor_ser_frame* frames = inline_frames;
  size_t capacity = _CBOR_WALKER_INLINE_STACK_SIZE;
  size_t depth = 0;
  // The container being serialized, and its next child
  struct _cbor_ser_frame top = {.item = NULL, .idx = 0, .breaks = 0};
  size_t child_count = 0;

  size_t written = 0;

  for (;;) {
    CBOR_ASSERT(cur != NULL);
    CBOR_ASSERT_VALID_TYPE(cur->type);

    size_t w;
    while (cur->type == CBOR_TYPE_TAG) {
      w = cbor_encode_tag(cur->metadata.tag_metadata.value, buffer + written,
                          buffer_size - written);
      if (w == 0) goto fail;
      written += w;
      cur = cur->metadata.tag_metadata.tagged_item;
      if (cur == NULL) goto fail;
      CBOR_ASSERT_VALID_TYPE(cur->type);
    }

    if (_cbor_is_container(cur)) {
      const size_t cur_child_count = _cbor_container_child_count(cur);
      const bool cur_is_definite = _cbor_container_is_definite(cur);
      if (cur_child_count == 1 && cur_is_definite) {
        // Like a tag, there is nothing to come back to
        w = cbor_encode_array_start(1, buffer + written, buffer_size - written);
        if (w == 0) goto fail;
        written += w;
        cur = _cbor_container_children(cur)[0];
        continue;
      }
      // Nothing to come back to after the last child
      const bool push = cur_child_count > 0 && top.idx < child_count;
      if (push && depth == capacity) {
        struct _cbor_ser_frame* grown = _cbor_grow_inline_stack(
            frames, inline_frames, sizeof(struct _cbor_ser_frame), depth,
            &capacity);
        if (grown == NULL) {
          // The result must not depend on allocations: cbor_serialize_alloc
          // relies on it matching cbor_serialized_size. Recurse instead, see
          // cbor_structurally_equal.
          w = _cbor_serialize_iter(cur, buffer + written,
                                   buffer_size - written);
          if (w == 0) goto fail;
          written += w;
          goto next_child;
        }
        frames = grown;
      }

      w = _cbor_serialize_container_start(cur, buffer + written,
                                          buffer_size - written);
      if (w == 0) goto fail;
      written += w;

      const size_t cur_breaks = cur_is_definite ? 0 : 1;
      if (cur_child_count > 0) {
        if (push) {
          frames[depth++] = top;
          top.breaks = 0;
        }
        top = (struct _cbor_ser_frame){
            .item = cur, .idx = 0, .breaks = top.breaks + cur_breaks};
        child_count = cur_child_count;
      } else if (cur_breaks > 0) {
        w = cbor_encode_break(buffer + written, buffer_size - written);
        if (w == 0) goto fail;
        written += w;
      }
    } else {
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

  next_child:
    if (top.idx == child_count) {
      for (; top.breaks > 0; top.breaks--) {
        w = cbor_encode_break(buffer + written, buffer_size - written);
        if (w == 0) goto fail;
        written += w;
      }
      if (depth == 0) goto done;
      // Only containers with children left are pushed
      top = frames[--depth];
      child_count = _cbor_container_child_count(top.item);
    }
    cur = _cbor_container_children(top.item)[top.idx++];
  }

fail:
  written = 0;
done:
  if (frames != inline_frames) {
    _cbor_free(frames);
  }
  return written;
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

/*
 * SPDX-FileCopyrightText: 2014-2026 Pavel Kalvoda <me@pavelkalvoda.com>
 * SPDX-License-Identifier: MIT
 */

#include <stdbool.h>
#include <string.h>

#include "cbor.h"
#include "cbor/internal/builder_callbacks.h"
#include "cbor/internal/loaders.h"
#include "cbor/internal/map_utils.h"
#include "cbor/internal/memory_utils.h"
#include "cbor/internal/walker.h"

cbor_item_t* cbor_load(cbor_data source, size_t source_size,
                       struct cbor_load_result* result) {
  /* Context stack */
  static struct cbor_callbacks callbacks = {
      .uint8 = &cbor_builder_uint8_callback,
      .uint16 = &cbor_builder_uint16_callback,
      .uint32 = &cbor_builder_uint32_callback,
      .uint64 = &cbor_builder_uint64_callback,

      .negint8 = &cbor_builder_negint8_callback,
      .negint16 = &cbor_builder_negint16_callback,
      .negint32 = &cbor_builder_negint32_callback,
      .negint64 = &cbor_builder_negint64_callback,

      .byte_string = &cbor_builder_byte_string_callback,
      .byte_string_start = &cbor_builder_byte_string_start_callback,

      .string = &cbor_builder_string_callback,
      .string_start = &cbor_builder_string_start_callback,

      .array_start = &cbor_builder_array_start_callback,
      .indef_array_start = &cbor_builder_indef_array_start_callback,

      .map_start = &cbor_builder_map_start_callback,
      .indef_map_start = &cbor_builder_indef_map_start_callback,

      .tag = &cbor_builder_tag_callback,

      .null = &cbor_builder_null_callback,
      .undefined = &cbor_builder_undefined_callback,
      .boolean = &cbor_builder_boolean_callback,
      .float2 = &cbor_builder_float2_callback,
      .float4 = &cbor_builder_float4_callback,
      .float8 = &cbor_builder_float8_callback,
      .indef_break = &cbor_builder_indef_break_callback,
      .simple_value = &cbor_builder_simple_value_callback};

  // Populate every field before the early return below; `result` is an out
  // parameter that callers are not expected to initialize themselves
  *result =
      (struct cbor_load_result){.read = 0, .error = {.code = CBOR_ERR_NONE}};

  if (source_size == 0) {
    result->error.code = CBOR_ERR_NODATA;
    return NULL;
  }
  struct _cbor_stack stack = _cbor_stack_init();

  /* Target for callbacks */
  struct _cbor_decoder_context context =
      (struct _cbor_decoder_context){.stack = &stack,
                                     .creation_failed = false,
                                     .syntax_error = false,
                                     .source_size = source_size,
                                     .read = &result->read};
  struct cbor_decoder_result decode_result;

  do {
    if (source_size > result->read) { /* Check for overflows */
      decode_result =
          cbor_stream_decode(source + result->read, source_size - result->read,
                             &callbacks, &context);
    } else {
      result->error = (struct cbor_error){.code = CBOR_ERR_NOTENOUGHDATA,
                                          .position = result->read};
      goto error;
    }

    switch (decode_result.status) {
      case CBOR_DECODER_FINISHED:
        /* Everything OK */
        {
          result->read += decode_result.read;
          break;
        }
      case CBOR_DECODER_NEDATA:
        /* Not enough data to complete the current item */
        {
          result->error.code = CBOR_ERR_NOTENOUGHDATA;
          goto error;
        }
      case CBOR_DECODER_ERROR:
        /* Reserved/malformed item */
        {
          result->error.code = CBOR_ERR_MALFORMATED;
          goto error;
        }
    }

    if (context.creation_failed) {
      /* Most likely unsuccessful allocation - our callback has failed */
      result->error.code = CBOR_ERR_MEMERROR;
      goto error;
    } else if (context.syntax_error) {
      result->error.code = CBOR_ERR_SYNTAXERROR;
      goto error;
    }
  } while (stack.size > 0);

  return context.root;

error:
  result->error.position = result->read;
  // debug_print("Failed with decoder error %d at %d\n", result->error.code,
  // result->error.position); cbor_describe(stack.top->item, stdout);
  /* Free the stack */
  while (stack.size > 0) {
    cbor_decref(&stack.top->item);
    _cbor_stack_pop(&stack);
  }
  return NULL;
}

static cbor_item_t* _cbor_copy_int(const cbor_item_t* item, bool negative) {
  CBOR_ASSERT(cbor_isa_uint(item) || cbor_isa_negint(item));
  CBOR_ASSERT(cbor_int_get_width(item) >= CBOR_INT_8 &&
              cbor_int_get_width(item) <= CBOR_INT_64);
  cbor_item_t* res = NULL;
  switch (cbor_int_get_width(item)) {
    case CBOR_INT_8:
      res = cbor_build_uint8(cbor_get_uint8(item));
      break;
    case CBOR_INT_16:
      res = cbor_build_uint16(cbor_get_uint16(item));
      break;
    case CBOR_INT_32:
      res = cbor_build_uint32(cbor_get_uint32(item));
      break;
    case CBOR_INT_64:
      res = cbor_build_uint64(cbor_get_uint64(item));
      break;
  }

  if (res == NULL) return NULL;
  if (negative) cbor_mark_negint(res);

  return res;
}

static cbor_item_t* _cbor_copy_float_ctrl(const cbor_item_t* item) {
  CBOR_ASSERT(cbor_isa_float_ctrl(item));
  CBOR_ASSERT(cbor_float_get_width(item) >= CBOR_FLOAT_0 &&
              cbor_float_get_width(item) <= CBOR_FLOAT_64);
  switch (cbor_float_get_width(item)) {
    case CBOR_FLOAT_0:
      return cbor_build_ctrl(cbor_ctrl_value(item));
    case CBOR_FLOAT_16:
      return cbor_build_float2(cbor_float_get_float2(item));
    case CBOR_FLOAT_32:
      return cbor_build_float4(cbor_float_get_float4(item));
    case CBOR_FLOAT_64:
      return cbor_build_float8(cbor_float_get_float8(item));
    default:  // LCOV_EXCL_START
      _CBOR_UNREACHABLE;
      return NULL;  // LCOV_EXCL_STOP
  }
}

// Copy a definite byte or text string
static cbor_item_t* _cbor_copy_definite_string(const cbor_item_t* item) {
  if (item->type == CBOR_TYPE_BYTESTRING) {
    CBOR_ASSERT(cbor_bytestring_is_definite(item));
    return cbor_build_bytestring(item->data,
                                 item->metadata.bytestring_metadata.length);
  }
  CBOR_ASSERT(cbor_string_is_definite(item));
  return cbor_build_stringn((const char*)item->data,
                            item->metadata.string_metadata.length);
}

// Copy an indefinite byte or text string chunk by chunk
static cbor_item_t* _cbor_copy_chunks(const cbor_item_t* item) {
  const bool is_bytes = cbor_isa_bytestring(item);
  const struct cbor_indefinite_string_data* data =
      (const struct cbor_indefinite_string_data*)item->data;
  cbor_item_t* res = is_bytes ? cbor_new_indefinite_bytestring()
                              : cbor_new_indefinite_string();
  if (res == NULL) return NULL;
  for (size_t i = 0; i < data->chunk_count; i++) {
    cbor_item_t* chunk = _cbor_copy_definite_string(data->chunks[i]);
    if (chunk == NULL) {
      cbor_decref(&res);
      return NULL;
    }
    bool added = is_bytes ? cbor_bytestring_add_chunk(res, chunk)
                          : cbor_string_add_chunk(res, chunk);
    cbor_decref(&chunk);
    if (!added) {
      cbor_decref(&res);
      return NULL;
    }
  }
  return res;
}

// Copy an indefinite byte or text string into a definite one
static cbor_item_t* _cbor_join_chunks(const cbor_item_t* item) {
  const bool is_bytes = cbor_isa_bytestring(item);
  const struct cbor_indefinite_string_data* data =
      (const struct cbor_indefinite_string_data*)item->data;

  size_t total_length = 0;
  for (size_t i = 0; i < data->chunk_count; i++) {
    size_t chunk_length = is_bytes ? cbor_bytestring_length(data->chunks[i])
                                   : cbor_string_length(data->chunks[i]);
    if (!_cbor_safe_to_add(total_length, chunk_length)) {
      return NULL;
    }
    total_length += chunk_length;
  }

  // malloc(0) may legitimately return NULL, so do not allocate when
  // the chunks are all empty; the handle will be NULL.
  unsigned char* combined_data = NULL;
  if (total_length > 0) {
    combined_data = _cbor_malloc(total_length);
    if (combined_data == NULL) {
      return NULL;
    }
  }

  size_t offset = 0;
  for (size_t i = 0; i < data->chunk_count; i++) {
    const cbor_item_t* chunk = data->chunks[i];
    size_t chunk_length =
        is_bytes ? cbor_bytestring_length(chunk) : cbor_string_length(chunk);
    // Empty chunks may have a NULL handle
    if (chunk_length > 0) {
      memcpy(combined_data + offset, chunk->data, chunk_length);
    }
    offset += chunk_length;
  }

  cbor_item_t* res =
      is_bytes ? cbor_new_definite_bytestring() : cbor_new_definite_string();
  if (res == NULL) {
    _cbor_free(combined_data);
    return NULL;
  }
  if (is_bytes) {
    cbor_bytestring_set_handle(res, combined_data, total_length);
  } else {
    cbor_string_set_handle(res, combined_data, total_length);
  }
  return res;
}

// Copy an item other than a tag. Arrays and maps are copied without their
// children.
static cbor_item_t* _cbor_copy_node(const cbor_item_t* item,
                                    bool make_definite) {
  CBOR_ASSERT_VALID_TYPE(item->type);
  switch (item->type) {
    case CBOR_TYPE_UINT:
      return _cbor_copy_int(item, false);
    case CBOR_TYPE_NEGINT:
      return _cbor_copy_int(item, true);
    case CBOR_TYPE_BYTESTRING:
    case CBOR_TYPE_STRING: {
      _cbor_dst_metadata type = item->type == CBOR_TYPE_BYTESTRING
                                    ? item->metadata.bytestring_metadata.type
                                    : item->metadata.string_metadata.type;
      if (type == _CBOR_METADATA_DEFINITE) {
        return _cbor_copy_definite_string(item);
      }
      return make_definite ? _cbor_join_chunks(item) : _cbor_copy_chunks(item);
    }
    case CBOR_TYPE_ARRAY:
      return make_definite || _cbor_container_is_definite(item)
                 ? cbor_new_definite_array(cbor_array_size(item))
                 : cbor_new_indefinite_array();
    case CBOR_TYPE_MAP:
      return make_definite || _cbor_container_is_definite(item)
                 ? cbor_new_definite_map(cbor_map_size(item))
                 : cbor_new_indefinite_map();
    case CBOR_TYPE_FLOAT_CTRL:
      return _cbor_copy_float_ctrl(item);
    default:  // LCOV_EXCL_START
      _CBOR_UNREACHABLE;
      return NULL;  // LCOV_EXCL_STOP
  }
}

struct _cbor_copy_frame {
  const cbor_item_t* src;
  cbor_item_t* dst;
  // Next child of src to copy
  size_t idx;
};

// Copies the tree top-down, attaching every new item to its parent right away.
// A failed copy is thus always a valid tree that is freed through its root.
static cbor_item_t* _cbor_copy_iter(const cbor_item_t* item,
                                    bool make_definite) {
  // Containers with children left to copy after the current one
  struct _cbor_copy_frame inline_frames[_CBOR_WALKER_INLINE_STACK_SIZE];
  struct _cbor_copy_frame* frames = inline_frames;
  size_t capacity = _CBOR_WALKER_INLINE_STACK_SIZE;
  size_t depth = 0;
  // The container being copied
  struct _cbor_copy_frame top = {.src = NULL, .dst = NULL, .idx = 0};
  size_t child_count = 0;
  bool is_map = false;

  cbor_item_t* root = NULL;
  // Innermost tag copied so far, if its tagged item is copied next
  cbor_item_t* tag = NULL;
  const cbor_item_t* cur = item;

  for (;;) {
    const bool cur_is_tag = cur->type == CBOR_TYPE_TAG;
    cbor_item_t* copy = cur_is_tag
                            ? cbor_new_tag(cur->metadata.tag_metadata.value)
                            : _cbor_copy_node(cur, make_definite);
    if (copy == NULL) goto fail;

    if (root == NULL) {
      root = copy;
    } else {
      bool attached = true;
      if (tag != NULL) {
        cbor_tag_set_item(tag, copy);
      } else if (!is_map) {
        attached = cbor_array_push(top.dst, copy);
      } else if (top.idx % 2 == 1) {
        // top.idx is already past the current child: this is a key
        attached = _cbor_map_add_key(top.dst, copy);
      } else {
        attached = _cbor_map_add_value(top.dst, copy);
      }
      if (!attached) {
        cbor_decref(&copy);
        goto fail;
      }
      copy->refcount--;  // Its parent holds the only reference now
    }

    tag = NULL;
    if (cur_is_tag) {
      cur = cur->metadata.tag_metadata.tagged_item;
      if (cur != NULL) {
        tag = copy;
        continue;
      }
    } else if (_cbor_is_container(cur) &&
               _cbor_container_child_count(cur) > 0) {
      // Nothing to come back to after the last child
      if (top.idx < child_count) {
        if (depth == capacity) {
          struct _cbor_copy_frame* grown = _cbor_grow_inline_stack(
              frames, inline_frames, sizeof(struct _cbor_copy_frame), depth,
              &capacity);
          if (grown == NULL) goto fail;
          frames = grown;
        }
        frames[depth++] = top;
      }
      top = (struct _cbor_copy_frame){.src = cur, .dst = copy, .idx = 0};
      child_count = _cbor_container_child_count(cur);
      is_map = cur->type == CBOR_TYPE_MAP;
    }

    if (top.idx == child_count) {
      if (depth == 0) goto done;
      // Only containers with children left are pushed
      top = frames[--depth];
      child_count = _cbor_container_child_count(top.src);
      is_map = top.src->type == CBOR_TYPE_MAP;
    }
    cur = _cbor_container_child(top.src, is_map, top.idx++);
  }

fail:
  if (root != NULL) cbor_decref(&root);  // Sets root to NULL
done:
  if (frames != inline_frames) {
    _cbor_free(frames);
  }
  return root;
}

cbor_item_t* cbor_copy(cbor_item_t* item) {
  return _cbor_copy_iter(item, false);
}

cbor_item_t* cbor_copy_definite(cbor_item_t* item) {
  return _cbor_copy_iter(item, true);
}

#if CBOR_PRETTY_PRINTER

#include <inttypes.h>
#include <limits.h>
#include <locale.h>
#include <wchar.h>

#define __STDC_FORMAT_MACROS

static int _pow(int b, int ex) {
  if (ex == 0) return 1;
  int res = b;
  while (--ex > 0) res *= b;
  return res;
}

static inline int _cbor_add_indent(int indent, int delta) {
  return indent > INT_MAX - delta ? INT_MAX : indent + delta;
}

static void _cbor_type_marquee(FILE* out, const char* label, int indent) {
  fprintf(out, "%*.*s[%s] ", indent, indent, " ", label);
}

// Writes `length` bytes of `data`, escaping C0 controls and DEL as `\xNN` and
// doubling `\` so escapes are unambiguous. Bytes above 0x7F are written
// verbatim (multibyte UTF-8 stays intact; C1 controls are not escaped).
static void _cbor_escaped_write(const unsigned char* data, size_t length,
                                FILE* out) {
  for (size_t i = 0; i < length; i++) {
    if (data[i] == '\\') {
      fprintf(out, "\\\\");
    } else if (data[i] < 0x20 || data[i] == 0x7F) {
      fprintf(out, "\\x%02x", (unsigned)data[i]);
    } else {
      fputc(data[i], out);
    }
  }
}

static void _cbor_describe_definite_bytestring(const cbor_item_t* item,
                                               FILE* out, int indent) {
  const int indent_offset = 4;
  _cbor_type_marquee(out, "CBOR_TYPE_BYTESTRING", indent);
  const unsigned char* data = cbor_bytestring_handle(item);
  fprintf(out, "Definite, Length: %zuB, Data:\n", cbor_bytestring_length(item));
  fprintf(out, "%*s", _cbor_add_indent(indent, indent_offset), " ");
  for (size_t i = 0; i < cbor_bytestring_length(item); i++) {
    fprintf(out, "%02x", (int)(data[i] & 0xff));
  }
  fprintf(out, "\n");
}

static void _cbor_describe_definite_string(const cbor_item_t* item, FILE* out,
                                           int indent) {
  const int indent_offset = 4;
  _cbor_type_marquee(out, "CBOR_TYPE_STRING", indent);
  fprintf(out, "Definite, Length: %zuB, Codepoints: %zu, Data:\n",
          cbor_string_length(item), cbor_string_codepoint_count(item));
  fprintf(out, "%*s", _cbor_add_indent(indent, indent_offset), " ");
  // Empty strings may have a NULL handle
  if (cbor_string_length(item) > 0) {
    _cbor_escaped_write(cbor_string_handle(item), cbor_string_length(item),
                        out);
  }
  fprintf(out, "\n");
}

struct _cbor_describe_frame {
  const cbor_item_t* item;
  size_t idx;
  int indent;
};

static void _cbor_nested_describe(const cbor_item_t* cur, FILE* out,
                                  int indent) {
  const int indent_offset = 4;
  struct _cbor_describe_frame inline_frames[_CBOR_WALKER_INLINE_STACK_SIZE];
  struct _cbor_describe_frame* frames = inline_frames;
  size_t capacity = _CBOR_WALKER_INLINE_STACK_SIZE;
  size_t depth = 0;

  for (;;) {
    while (cur->type == CBOR_TYPE_TAG) {
      _cbor_type_marquee(out, "CBOR_TYPE_TAG", indent);
      fprintf(out, "Value: %" PRIu64 "\n", cbor_tag_value(cur));
      cur = cur->metadata.tag_metadata.tagged_item;
      indent = _cbor_add_indent(indent, indent_offset);
      if (cur == NULL) {
        fprintf(out, "%*sNo tagged item\n", indent, " ");
        break;
      }
    }

    if (cur != NULL) {
      CBOR_ASSERT_VALID_TYPE(cur->type);
      switch (cur->type) {
        case CBOR_TYPE_UINT: {
          _cbor_type_marquee(out, "CBOR_TYPE_UINT", indent);
          fprintf(out, "Width: %dB, ", _pow(2, cbor_int_get_width(cur)));
          fprintf(out, "Value: %" PRIu64 "\n", cbor_get_int(cur));
          break;
        }
        case CBOR_TYPE_NEGINT: {
          _cbor_type_marquee(out, "CBOR_TYPE_NEGINT", indent);
          fprintf(out, "Width: %dB, ", _pow(2, cbor_int_get_width(cur)));
          fprintf(out, "Value: -%" PRIu64 " - 1\n", cbor_get_int(cur));
          break;
        }
        case CBOR_TYPE_BYTESTRING: {
          if (cbor_bytestring_is_indefinite(cur)) {
            _cbor_type_marquee(out, "CBOR_TYPE_BYTESTRING", indent);
            size_t count = cbor_bytestring_chunk_count(cur);
            fprintf(out, "Indefinite, Chunks: %zu, Chunk data:\n", count);
            cbor_item_t** chunks = cbor_bytestring_chunks_handle(cur);
            int chunk_indent = _cbor_add_indent(indent, indent_offset);
            for (size_t i = 0; i < count; i++) {
              CBOR_ASSERT(cbor_bytestring_is_definite(chunks[i]));
              _cbor_describe_definite_bytestring(chunks[i], out, chunk_indent);
            }
          } else {
            _cbor_describe_definite_bytestring(cur, out, indent);
          }
          break;
        }
        case CBOR_TYPE_STRING: {
          if (cbor_string_is_indefinite(cur)) {
            _cbor_type_marquee(out, "CBOR_TYPE_STRING", indent);
            size_t count = cbor_string_chunk_count(cur);
            fprintf(out, "Indefinite, Chunks: %zu, Chunk data:\n", count);
            cbor_item_t** chunks = cbor_string_chunks_handle(cur);
            int chunk_indent = _cbor_add_indent(indent, indent_offset);
            for (size_t i = 0; i < count; i++) {
              CBOR_ASSERT(cbor_string_is_definite(chunks[i]));
              _cbor_describe_definite_string(chunks[i], out, chunk_indent);
            }
          } else {
            _cbor_describe_definite_string(cur, out, indent);
          }
          break;
        }
        case CBOR_TYPE_ARRAY: {
          _cbor_type_marquee(out, "CBOR_TYPE_ARRAY", indent);
          size_t size = cbor_array_size(cur);
          if (cbor_array_is_definite(cur)) {
            fprintf(out, "Definite, Size: %zu, Contents:\n", size);
          } else {
            fprintf(out, "Indefinite, Size: %zu, Contents:\n", size);
          }
          if (size > 0) {
            cbor_item_t** items = cbor_array_handle(cur);
            int child_indent = _cbor_add_indent(indent, indent_offset);
            if (size == 1) {
              cur = items[0];
              indent = child_indent;
              continue;
            }
            if (depth == capacity) {
              struct _cbor_describe_frame* grown = _cbor_grow_inline_stack(
                  frames, inline_frames, sizeof(struct _cbor_describe_frame),
                  depth, &capacity);
              if (grown == NULL) {
                // OOM recursive fallback: cbor_describe returns void and has no
                // error channel, so rather than truncating output, recurse once
                // per child. Each recursive call starts with a fresh inline
                // stack of `_CBOR_WALKER_INLINE_STACK_SIZE` frames, bounding
                // native recursion to 1 C frame per chunk of nesting levels.
                for (size_t i = 0; i < size; i++) {
                  _cbor_nested_describe(items[i], out, child_indent);
                }
                break;
              }
              frames = grown;
            }
            frames[depth++] = (struct _cbor_describe_frame){
                .item = cur, .idx = 1, .indent = indent};
            cur = items[0];
            indent = child_indent;
            continue;
          }
          break;
        }
        case CBOR_TYPE_MAP: {
          _cbor_type_marquee(out, "CBOR_TYPE_MAP", indent);
          size_t size = cbor_map_size(cur);
          if (cbor_map_is_definite(cur)) {
            fprintf(out, "Definite, Size: %zu, Contents:\n", size);
          } else {
            fprintf(out, "Indefinite, Size: %zu, Contents:\n", size);
          }
          // TODO: Label and group keys and values
          if (size > 0) {
            struct cbor_pair* pairs = cbor_map_handle(cur);
            int entry_indent = _cbor_add_indent(indent, indent_offset);
            int child_indent = _cbor_add_indent(entry_indent, indent_offset);
            if (depth == capacity) {
              struct _cbor_describe_frame* grown = _cbor_grow_inline_stack(
                  frames, inline_frames, sizeof(struct _cbor_describe_frame),
                  depth, &capacity);
              if (grown == NULL) {
                // OOM recursive fallback: same chunked-recursion strategy as
                // arrays above so cbor_describe produces identical output even
                // when heap spillover fails.
                for (size_t i = 0; i < size; i++) {
                  fprintf(out, "%*sMap entry %zu\n", entry_indent, " ", i);
                  _cbor_nested_describe(pairs[i].key, out, child_indent);
                  _cbor_nested_describe(pairs[i].value, out, child_indent);
                }
                break;
              }
              frames = grown;
            }
            frames[depth++] = (struct _cbor_describe_frame){
                .item = cur, .idx = 1, .indent = indent};
            fprintf(out, "%*sMap entry %zu\n", entry_indent, " ", (size_t)0);
            cur = pairs[0].key;
            indent = child_indent;
            continue;
          }
          break;
        }
        case CBOR_TYPE_FLOAT_CTRL: {
          _cbor_type_marquee(out, "CBOR_TYPE_FLOAT_CTRL", indent);
          if (cbor_float_ctrl_is_ctrl(cur)) {
            if (cbor_is_bool(cur)) {
              fprintf(out, "Bool: %s\n", cbor_get_bool(cur) ? "true" : "false");
            } else if (cbor_is_undef(cur)) {
              fprintf(out, "Undefined\n");
            } else if (cbor_is_null(cur)) {
              fprintf(out, "Null\n");
            } else {
              fprintf(out, "Simple value: %d\n", cbor_ctrl_value(cur));
            }
          } else {
            fprintf(out, "Width: %dB, ", _pow(2, cbor_float_get_width(cur)));
            fprintf(out, "Value: %lf\n", cbor_float_get_float(cur));
          }
          break;
        }
        default:  // LCOV_EXCL_START
          _CBOR_UNREACHABLE;
          break;  // LCOV_EXCL_STOP
      }
    }

    if (depth == 0) {
      break;
    }
    struct _cbor_describe_frame* top = &frames[depth - 1];
    size_t idx = top->idx++;
    const bool is_map = top->item->type == CBOR_TYPE_MAP;
    cur = _cbor_container_child(top->item, is_map, idx);
    indent = _cbor_add_indent(top->indent, indent_offset);
    if (is_map) {
      if ((idx & 1) == 0) {
        fprintf(out, "%*sMap entry %zu\n", indent, " ", idx >> 1);
      }
      indent = _cbor_add_indent(indent, indent_offset);
    }
    if (idx + 1 == _cbor_container_child_count(top->item)) {
      depth--;
    }
  }

  if (frames != inline_frames) {
    _cbor_free(frames);
  }
}

void cbor_describe(cbor_item_t* item, FILE* out) {
  _cbor_nested_describe(item, out, 0);
}

#endif

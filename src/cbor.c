/*
 * SPDX-FileCopyrightText: 2014-2026 Pavel Kalvoda <me@pavelkalvoda.com>
 * SPDX-License-Identifier: MIT
 */

#include <stdbool.h>
#include <string.h>

#include "cbor.h"
#include "cbor/internal/builder_callbacks.h"
#include "cbor/internal/loaders.h"
#include "cbor/internal/memory_utils.h"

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

static cbor_item_t* _cbor_copy_bytestring(const cbor_item_t* item,
                                          bool make_definite) {
  if (cbor_bytestring_is_definite(item)) {
    return cbor_build_bytestring(cbor_bytestring_handle(item),
                                 cbor_bytestring_length(item));
  }
  size_t chunk_count = cbor_bytestring_chunk_count(item);
  cbor_item_t** chunks = cbor_bytestring_chunks_handle(item);
  if (!make_definite) {
    cbor_item_t* res = cbor_new_indefinite_bytestring();
    if (res == NULL) return NULL;
    for (size_t i = 0; i < chunk_count; i++) {
      CBOR_ASSERT(cbor_bytestring_is_definite(chunks[i]));
      cbor_item_t* chunk_copy = cbor_build_bytestring(
          cbor_bytestring_handle(chunks[i]), cbor_bytestring_length(chunks[i]));
      if (chunk_copy == NULL) {
        cbor_decref(&res);
        return NULL;
      }
      if (!cbor_bytestring_add_chunk(res, chunk_copy)) {
        cbor_decref(&chunk_copy);
        cbor_decref(&res);
        return NULL;
      }
      cbor_decref(&chunk_copy);
    }
    return res;
  }

  size_t total_length = 0;
  for (size_t i = 0; i < chunk_count; i++) {
    size_t chunk_length = cbor_bytestring_length(chunks[i]);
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
  for (size_t i = 0; i < chunk_count; i++) {
    size_t chunk_length = cbor_bytestring_length(chunks[i]);
    // Empty chunks may have a NULL handle
    if (chunk_length > 0) {
      memcpy(combined_data + offset, cbor_bytestring_handle(chunks[i]),
             chunk_length);
    }
    offset += chunk_length;
  }

  cbor_item_t* res = cbor_new_definite_bytestring();
  if (res == NULL) {
    _cbor_free(combined_data);
    return NULL;
  }
  cbor_bytestring_set_handle(res, combined_data, total_length);
  return res;
}

static cbor_item_t* _cbor_copy_string(const cbor_item_t* item,
                                      bool make_definite) {
  if (cbor_string_is_definite(item)) {
    return cbor_build_stringn((const char*)cbor_string_handle(item),
                              cbor_string_length(item));
  }
  size_t chunk_count = cbor_string_chunk_count(item);
  cbor_item_t** chunks = cbor_string_chunks_handle(item);
  if (!make_definite) {
    cbor_item_t* res = cbor_new_indefinite_string();
    if (res == NULL) return NULL;
    for (size_t i = 0; i < chunk_count; i++) {
      CBOR_ASSERT(cbor_string_is_definite(chunks[i]));
      cbor_item_t* chunk_copy =
          cbor_build_stringn((const char*)cbor_string_handle(chunks[i]),
                             cbor_string_length(chunks[i]));
      if (chunk_copy == NULL) {
        cbor_decref(&res);
        return NULL;
      }
      if (!cbor_string_add_chunk(res, chunk_copy)) {
        cbor_decref(&chunk_copy);
        cbor_decref(&res);
        return NULL;
      }
      cbor_decref(&chunk_copy);
    }
    return res;
  }

  size_t total_length = 0;
  for (size_t i = 0; i < chunk_count; i++) {
    size_t chunk_length = cbor_string_length(chunks[i]);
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
  for (size_t i = 0; i < chunk_count; i++) {
    size_t chunk_length = cbor_string_length(chunks[i]);
    // Empty chunks may have a NULL handle
    if (chunk_length > 0) {
      memcpy(combined_data + offset, cbor_string_handle(chunks[i]),
             chunk_length);
    }
    offset += chunk_length;
  }

  cbor_item_t* res = cbor_new_definite_string();
  if (res == NULL) {
    _cbor_free(combined_data);
    return NULL;
  }
  cbor_string_set_handle(res, combined_data, total_length);
  return res;
}

static inline const cbor_item_t* _cbor_container_child(
    const cbor_item_t* container, bool is_map, size_t idx) {
  if (is_map) {
    struct cbor_pair* pairs = cbor_map_handle(container);
    return (idx & 1) == 0 ? pairs[idx >> 1].key : pairs[idx >> 1].value;
  }
  return cbor_array_handle(container)[idx];
}

struct _cbor_copy_frame {
  const cbor_item_t* src;
  cbor_item_t* dst;
  cbor_item_t* pending_key;
  size_t idx;
};

static cbor_item_t* _cbor_copy_iter(const cbor_item_t* item,
                                    bool make_definite) {
  CBOR_ASSERT_VALID_TYPE(cbor_typeof(item));

  struct _cbor_copy_frame inline_frames[_CBOR_WALKER_INLINE_STACK_SIZE];
  struct _cbor_copy_frame* frames = inline_frames;
  size_t capacity = _CBOR_WALKER_INLINE_STACK_SIZE;
  size_t depth = 0;
  cbor_item_t* root = NULL;
  const cbor_item_t* cur = item;

  for (;;) {
    cbor_item_t* chain_head = NULL;
    cbor_item_t* chain_tail = NULL;

    while (cbor_typeof(cur) == CBOR_TYPE_TAG) {
      cbor_item_t* tag = cbor_new_tag(cbor_tag_value(cur));
      if (tag == NULL) {
        if (chain_head != NULL) {
          cbor_decref(&chain_head);
        }
        goto fail;
      }
      if (chain_head == NULL) {
        chain_head = tag;
      } else {
        cbor_tag_set_item(chain_tail, tag);
        cbor_intermediate_decref(tag);
      }
      chain_tail = tag;
      cur = cur->metadata.tag_metadata.tagged_item;
      if (cur == NULL) {
        break;
      }
    }

    cbor_item_t* node = NULL;
    bool descend = false;
    bool is_map = false;
    if (cur != NULL) {
      CBOR_ASSERT_VALID_TYPE(cbor_typeof(cur));
      switch (cbor_typeof(cur)) {
        case CBOR_TYPE_UINT:
          node = _cbor_copy_int(cur, false);
          break;
        case CBOR_TYPE_NEGINT:
          node = _cbor_copy_int(cur, true);
          break;
        case CBOR_TYPE_BYTESTRING:
          node = _cbor_copy_bytestring(cur, make_definite);
          break;
        case CBOR_TYPE_STRING:
          node = _cbor_copy_string(cur, make_definite);
          break;
        case CBOR_TYPE_ARRAY:
          node = (make_definite || cbor_array_is_definite(cur))
                     ? cbor_new_definite_array(cbor_array_size(cur))
                     : cbor_new_indefinite_array();
          descend = (cbor_array_size(cur) > 0);
          break;
        case CBOR_TYPE_MAP:
          node = (make_definite || cbor_map_is_definite(cur))
                     ? cbor_new_definite_map(cbor_map_size(cur))
                     : cbor_new_indefinite_map();
          descend = (cbor_map_size(cur) > 0);
          is_map = true;
          break;
        case CBOR_TYPE_FLOAT_CTRL:
          node = _cbor_copy_float_ctrl(cur);
          break;
        default:  // LCOV_EXCL_START
          _CBOR_UNREACHABLE;
          node = NULL;
          break;  // LCOV_EXCL_STOP
      }
      if (node == NULL) {
        if (chain_head != NULL) {
          cbor_decref(&chain_head);
        }
        goto fail;
      }
    }

    cbor_item_t* to_attach = node;
    if (chain_head != NULL) {
      if (node != NULL) {
        cbor_tag_set_item(chain_tail, node);
        cbor_intermediate_decref(node);
      }
      to_attach = chain_head;
    }

    if (depth == 0) {
      root = to_attach;
    } else {
      struct _cbor_copy_frame* parent = &frames[depth - 1];
      if (cbor_typeof(parent->src) == CBOR_TYPE_MAP) {
        if ((parent->idx & 1) == 0) {
          parent->pending_key = to_attach;
        } else {
          bool added = cbor_map_add(parent->dst, (struct cbor_pair){
                                                     .key = parent->pending_key,
                                                     .value = to_attach,
                                                 });
          cbor_decref(&to_attach);
          if (!added) {
            goto fail;
          }
          cbor_intermediate_decref(parent->pending_key);
          parent->pending_key = NULL;
        }
      } else {
        bool pushed = cbor_array_push(parent->dst, to_attach);
        cbor_decref(&to_attach);
        if (!pushed) {
          goto fail;
        }
      }
    }

    if (descend) {
      if (depth == capacity) {
        struct _cbor_copy_frame* grown = _cbor_grow_inline_stack(
            frames, inline_frames, sizeof(struct _cbor_copy_frame), depth,
            &capacity);
        if (grown == NULL) {
          // Unlike the read-only walkers, cbor_copy* already allocates and
          // reports OOM by returning NULL, so no recursive fallback is needed.
          goto fail;
        }
        frames = grown;
      }
      frames[depth++] = (struct _cbor_copy_frame){
          .src = cur, .dst = node, .pending_key = NULL, .idx = 0};
      cur = _cbor_container_child(cur, is_map, 0);
      continue;
    }

    bool has_next = false;
    while (depth > 0) {
      struct _cbor_copy_frame* top = &frames[depth - 1];
      bool top_is_map = (cbor_typeof(top->src) == CBOR_TYPE_MAP);
      size_t total =
          top_is_map ? cbor_map_size(top->src) * 2 : cbor_array_size(top->src);
      top->idx++;
      if (top->idx < total) {
        cur = _cbor_container_child(top->src, top_is_map, top->idx);
        has_next = true;
        break;
      }
      depth--;
    }
    if (!has_next) {
      break;
    }
  }

  if (frames != inline_frames) {
    _cbor_free(frames);
  }
  return root;

fail:
  for (size_t i = 0; i < depth; i++) {
    if (frames[i].pending_key != NULL) {
      cbor_decref(&frames[i].pending_key);
    }
  }
  if (root != NULL) {
    cbor_decref(&root);
  }
  if (frames != inline_frames) {
    _cbor_free(frames);
  }
  return NULL;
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
  if (indent > INT_MAX - delta) {
    return INT_MAX;
  }
  return indent + delta;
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
    while (cbor_typeof(cur) == CBOR_TYPE_TAG) {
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
      CBOR_ASSERT_VALID_TYPE(cbor_typeof(cur));
      switch (cbor_typeof(cur)) {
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
    if (cbor_typeof(top->item) == CBOR_TYPE_MAP) {
      size_t size = cbor_map_size(top->item);
      struct cbor_pair* pairs = cbor_map_handle(top->item);
      int entry_indent = _cbor_add_indent(top->indent, indent_offset);
      indent = _cbor_add_indent(entry_indent, indent_offset);
      if ((idx & 1) == 0) {
        fprintf(out, "%*sMap entry %zu\n", entry_indent, " ", idx >> 1);
        cur = pairs[idx >> 1].key;
      } else {
        cur = pairs[idx >> 1].value;
      }
      if (idx + 1 == size * 2) {
        depth--;
      }
    } else {
      size_t size = cbor_array_size(top->item);
      cur = cbor_array_handle(top->item)[idx];
      indent = _cbor_add_indent(top->indent, indent_offset);
      if (idx + 1 == size) {
        depth--;
      }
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

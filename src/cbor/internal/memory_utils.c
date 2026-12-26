/*
 * SPDX-FileCopyrightText: 2014-2026 Pavel Kalvoda <me@pavelkalvoda.com>
 * SPDX-License-Identifier: MIT
 */

#include "memory_utils.h"
#include "cbor/common.h"

// TODO: Consider builtins
// (https://gcc.gnu.org/onlinedocs/gcc/Integer-Overflow-Builtins.html)

/** Highest on bit position */
size_t _cbor_highest_bit(size_t number) {
  size_t bit = 0;
  while (number != 0) {
    bit++;
    number >>= 1;
  }

  return bit;
}

bool _cbor_safe_to_multiply(size_t a, size_t b) {
  if (a <= 1 || b <= 1) return true;
  return _cbor_highest_bit(a) + _cbor_highest_bit(b) <= sizeof(size_t) * 8;
}

bool _cbor_safe_to_add(size_t a, size_t b) {
  // Unsigned integer overflow doesn't constitute UB
  size_t sum = a + b;
  return sum >= a && sum >= b;
}

size_t _cbor_safe_signaling_add(size_t a, size_t b) {
  if (a == 0 || b == 0) return 0;
  if (_cbor_safe_to_add(a, b)) return a + b;
  return 0;
}

size_t _cbor_grown_capacity(size_t capacity, size_t limit) {
  if (capacity >= limit) return 0;
  // capacity < limit <= SIZE_MAX, so capacity + 1 cannot overflow

  // CBOR_BUFFER_GROWTH may be a decimal, so multiply in floating point. Only
  // products in [0, 2^(bits - 1)) are converted back: the bound is a power of
  // two, so it is exact as a double, and every value below it fits size_t.
  // Anything else (including NaN) saturates to limit.
  const double conversion_bound = (double)(SIZE_MAX / 2 + 1);
  double product = (double)capacity * CBOR_BUFFER_GROWTH;
  size_t grown = limit;
  if (product >= 0.0 && product < conversion_bound && (size_t)product < limit) {
    grown = (size_t)product;
  }
  // Always make progress, even if the factor rounds down to no growth
  if (grown <= capacity) grown = capacity + 1;
  return grown;
}

void* _cbor_alloc_multiple(size_t item_size, size_t item_count) {
  if (_cbor_safe_to_multiply(item_size, item_count)) {
    return _cbor_malloc(item_size * item_count);
  } else {
    return NULL;
  }
}

void* _cbor_realloc_multiple(void* pointer, size_t item_size,
                             size_t item_count) {
  if (_cbor_safe_to_multiply(item_size, item_count)) {
    return _cbor_realloc(pointer, item_size * item_count);
  } else {
    return NULL;
  }
}

void* _cbor_grow_inline_stack(void* data, const void* inline_buf,
                              size_t elem_size, size_t count,
                              size_t* capacity) {
  CBOR_ASSERT(elem_size > 0);
  size_t new_capacity = _cbor_grown_capacity(*capacity, SIZE_MAX / elem_size);
  if (new_capacity == 0) {
    return NULL;
  }
  void* new_data;
  if (data == inline_buf) {
    new_data = _cbor_alloc_multiple(elem_size, new_capacity);
    if (new_data == NULL) {
      return NULL;
    }
    if (count > 0) {
      memcpy(new_data, inline_buf, count * elem_size);
    }
  } else {
    new_data = _cbor_realloc_multiple(data, elem_size, new_capacity);
    if (new_data == NULL) {
      return NULL;
    }
  }
  *capacity = new_capacity;
  return new_data;
}

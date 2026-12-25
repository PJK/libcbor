/*
 * SPDX-FileCopyrightText: 2014-2026 Pavel Kalvoda <me@pavelkalvoda.com>
 * SPDX-License-Identifier: MIT
 */

#ifndef LIBCBOR_MEMORY_UTILS_H
#define LIBCBOR_MEMORY_UTILS_H

#include <stdbool.h>
#include <string.h>

#include "cbor/common.h"

/** Can `a` and `b` be multiplied without overflowing size_t? */
_CBOR_NODISCARD
bool _cbor_safe_to_multiply(size_t a, size_t b);

/** Can `a` and `b` be added without overflowing size_t? */
_CBOR_NODISCARD
bool _cbor_safe_to_add(size_t a, size_t b);

/** Adds `a` and `b`, propagating zeros and returning 0 on overflow. */
_CBOR_NODISCARD
size_t _cbor_safe_signaling_add(size_t a, size_t b);

/** Capacity to grow a full buffer to: `CBOR_BUFFER_GROWTH` times
 * \p capacity, but at least \p capacity + 1 and at most \p limit
 *
 * @return The new capacity, in (\p capacity, \p limit], or 0 if
 * \p capacity >= \p limit and the buffer cannot grow
 */
_CBOR_NODISCARD
size_t _cbor_grown_capacity(size_t capacity, size_t limit);

/** Overflow-proof contiguous array allocation
 *
 * @param item_size
 * @param item_count
 * @return Region of item_size * item_count bytes, or NULL if the total size
 * overflows size_t or the underlying allocator failed
 */
void* _cbor_alloc_multiple(size_t item_size, size_t item_count);

/** Overflow-proof contiguous array reallocation
 *
 * This implements the OpenBSD `reallocarray` functionality.
 *
 * @param pointer
 * @param item_size
 * @param item_count
 * @return Realloc'd of item_size * item_count bytes, or NULL if the total size
 * overflows size_t or the underlying allocator failed
 */
void* _cbor_realloc_multiple(void* pointer, size_t item_size,
                             size_t item_count);

/** Internal tuning constant (not public API): number of traversal frames kept
 * on the native C stack before spilling to the heap in iterative tree walkers
 * (`cbor_copy*`, `cbor_serialize*`, `cbor_serialized_size`,
 * `cbor_structurally_equal`, and `cbor_describe`).
 *
 * Higher values are more efficient for deeply nested structures (fewer heap
 * spills and shallower OOM-fallback recursion) at the cost of a larger per-call
 * C stack frame. Set via the `CBOR_WALKER_INLINE_STACK_SIZE` CMake option (or
 * `-D_CBOR_WALKER_INLINE_STACK_SIZE=N` outside CMake).
 */
#ifndef _CBOR_WALKER_INLINE_STACK_SIZE
#define _CBOR_WALKER_INLINE_STACK_SIZE 16
#endif
// Large buffers on the native stack would defeat the purpose of the walkers
#if _CBOR_WALKER_INLINE_STACK_SIZE < 1 || _CBOR_WALKER_INLINE_STACK_SIZE > 256
#error "_CBOR_WALKER_INLINE_STACK_SIZE must be between 1 and 256"
#endif

/** Grow an inline-backed stack buffer to the heap, or reallocate an existing
 * heap buffer.
 *
 * When \p data == \p inline_buf, allocates a new heap buffer of grown capacity
 * and copies \p count elements of size \p elem_size from \p inline_buf.
 * Otherwise reallocates \p data in place. Updates \p *capacity on success.
 *
 * @return Pointer to the grown buffer, or `NULL` on overflow or allocation
 * failure (leaving \p data and \p *capacity unchanged).
 */
_CBOR_NODISCARD CBOR_NO_EXPORT _CBOR_COLD void* _cbor_grow_inline_stack(
    void* data, const void* inline_buf, size_t elem_size, size_t count,
    size_t* capacity);

#endif  // LIBCBOR_MEMORY_UTILS_H

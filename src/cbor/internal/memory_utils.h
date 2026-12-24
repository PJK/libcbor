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

/** Default number of traversal frames kept on the native C stack before
 * spilling to the heap in iterative tree walkers (`cbor_copy*`,
 * `cbor_serialize*`, `cbor_serialized_size`, `cbor_structurally_equal`, and
 * `cbor_describe`).
 *
 * Trees whose pushed branching depth fits within this bound perform zero
 * traversal-stack heap allocations (tags, single-element arrays, and last-child
 * tail steps consume 0 frames, so `K` frames typically cover `K+1` to `2K+`
 * syntactic nesting levels). Deeper trees spill to the heap; if that allocation
 * fails in a read-only walker, it falls back to chunked recursion (one native C
 * call frame per `K` pushed levels).
 *
 * Tuning tradeoffs (where `K = _CBOR_WALKER_INLINE_STACK_SIZE`, frame size is
 * 16-32 B, and fixed per-call prologue/callee-saved overhead is ~70-140 B):
 * - Per-call C stack cost grows linearly (`O(K)`): `K=16` uses ~330-630 B per
 *   call vs. ~1.1-2.2 KB at `K=64` (paid on every non-leaf call, relevant for
 *   small-stack / RTOS threads).
 * - Spill threshold: values above typical payload nesting only benefit trees
 *   whose pushed depth falls strictly between the old and new `K`; shallower
 *   and much deeper trees run at the same speed.
 * - OOM-fallback stack scales as `(D / K) * (overhead + K * elem_size) =
 *   D * (overhead / K + elem_size)`: very small `K` (<= 4) lets `overhead / K`
 *   dominate and can exceed 128 KB at depth 2048, whereas increasing `K` past
 *   16 yields rapidly diminishing returns (~12 KB saved going 16 -> 64 at
 *   depth 2048, while tripling normal per-call stack usage).
 * - Heap growth alignment: powers of two (`8`, `16`, `32`, `64`) double cleanly
 *   under default `CBOR_BUFFER_GROWTH = 2` to `CBOR_MAX_STACK_SIZE` (2048);
 *   non-powers-of-two (e.g. `12`, `24`) overshoot to 3072 frames (+50% peak
 *   heap on max-depth spills).
 *
 * Override at compile time via `-D_CBOR_WALKER_INLINE_STACK_SIZE=N`.
 */
#ifndef _CBOR_WALKER_INLINE_STACK_SIZE
#define _CBOR_WALKER_INLINE_STACK_SIZE 16
#endif
#if _CBOR_WALKER_INLINE_STACK_SIZE < 1
#error "_CBOR_WALKER_INLINE_STACK_SIZE must be at least 1"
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

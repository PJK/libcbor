/*
 * SPDX-FileCopyrightText: 2014-2026 Pavel Kalvoda <me@pavelkalvoda.com>
 * SPDX-License-Identifier: MIT
 */

#ifndef LIBCBOR_WALKER_H
#define LIBCBOR_WALKER_H

#include "cbor/common.h"

/*
 * Uniform access to items for the iterative tree walkers. The children of a map
 * are its keys and values, interleaved. These read the item directly: they run
 * once per item, and calls to the exported accessors cannot be inlined in
 * shared builds.
 */

/** Is the item an array or a map? */
static inline bool _cbor_is_container(const cbor_item_t* item) {
  return item->type == CBOR_TYPE_ARRAY || item->type == CBOR_TYPE_MAP;
}

/** Is the array or map definite? */
static inline bool _cbor_container_is_definite(const cbor_item_t* container) {
  return container->type == CBOR_TYPE_MAP
             ? container->metadata.map_metadata.type == _CBOR_METADATA_DEFINITE
             : container->metadata.array_metadata.type ==
                   _CBOR_METADATA_DEFINITE;
}

/** Number of children of an array or map: twice the number of pairs for maps */
static inline size_t _cbor_container_child_count(const cbor_item_t* container) {
  return container->type == CBOR_TYPE_MAP
             ? container->metadata.map_metadata.end_ptr * 2
             : container->metadata.array_metadata.end_ptr;
}

// Fails to compile unless pairs can be read as consecutive keys and values
typedef char _cbor_pair_is_two_pointers
    [sizeof(struct cbor_pair) == 2 * sizeof(cbor_item_t*) ? 1 : -1];

/** Children of an array or map */
static inline cbor_item_t** _cbor_container_children(
    const cbor_item_t* container) {
  return (cbor_item_t**)container->data;
}

/** Length of a definite byte or text string */
static inline size_t _cbor_definite_string_length(const cbor_item_t* item) {
  return item->type == CBOR_TYPE_BYTESTRING
             ? item->metadata.bytestring_metadata.length
             : item->metadata.string_metadata.length;
}

#endif  // LIBCBOR_WALKER_H

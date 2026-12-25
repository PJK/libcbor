/*
 * SPDX-FileCopyrightText: 2014-2026 Pavel Kalvoda <me@pavelkalvoda.com>
 * SPDX-License-Identifier: MIT
 */

#ifndef LIBCBOR_WALKER_H
#define LIBCBOR_WALKER_H

#include "cbor/common.h"

/*
 * Uniform access to the children of arrays and maps for the iterative tree
 * walkers. The children of a map are its keys and values, interleaved. These
 * read the item directly: they run once per child, and calls to the exported
 * accessors cannot be inlined in shared builds.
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

/** Child of an array or map, without changing its reference count */
static inline const cbor_item_t* _cbor_container_child(
    const cbor_item_t* container, bool is_map, size_t idx) {
  if (is_map) {
    const struct cbor_pair* pairs = (const struct cbor_pair*)container->data;
    return (idx & 1) == 0 ? pairs[idx >> 1].key : pairs[idx >> 1].value;
  }
  return ((cbor_item_t* const*)container->data)[idx];
}

#endif  // LIBCBOR_WALKER_H

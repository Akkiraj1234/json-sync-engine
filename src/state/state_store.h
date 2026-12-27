#ifndef JSON_SYNC_STATE_STORE_H
#define JSON_SYNC_STATE_STORE_H

#include <stddef.h>

#include "json_sync/json_sync_error.h"
#include "json_sync/json_sync_types.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct json_sync_state_store json_sync_state_store;
typedef struct json_sync_state_entry json_sync_state_entry;

/*
 * A path is supplied as segments rather than a dotted string. This avoids
 * ambiguity when a JSON object key itself contains a dot or another separator.
 */
typedef struct json_sync_path_segment {
    const char *data;
    size_t length;
} json_sync_path_segment;

/* Create an empty key-value state store. */
json_sync_state_store *json_sync_state_store_create(void);

/* Destroy the trie, stored JSON values, and version buckets. */
void json_sync_state_store_destroy(json_sync_state_store *store);

/*
 * Insert or replace the JSON value at path.
 *
 * Each entry belongs to exactly one version bucket. Replacing an entry moves
 * its reference from the previous bucket to version. Values are stored as
 * their JSON-encoded bytes; validation/parsing is performed by the caller.
 * Version zero is reserved and is not accepted. Versions must be monotonic;
 * multiple entries may be assigned to the current version.
 */
json_sync_error_code json_sync_state_store_set(
    json_sync_state_store *store,
    const json_sync_path_segment *path,
    size_t path_length,
    const char *value_json,
    size_t value_length,
    json_sync_version_t version
);

/* Find an entry by its complete path. Returns NULL when no value exists there. */
const json_sync_state_entry *json_sync_state_store_find(
    const json_sync_state_store *store,
    const json_sync_path_segment *path,
    size_t path_length
);

/* Return the number of current entries whose latest version is > after_version. */
size_t json_sync_state_store_change_count_after(
    const json_sync_state_store *store,
    json_sync_version_t after_version
);

/*
 * Return the zero-based entry among all buckets newer than after_version.
 * Buckets are traversed in ascending version order. Entries within a bucket
 * retain insertion order. Returns NULL when index is out of range.
 */
const json_sync_state_entry *json_sync_state_store_change_after(
    const json_sync_state_store *store,
    json_sync_version_t after_version,
    size_t index
);

/* Accessors for an entry returned by find() or change_after(). */
const char *json_sync_state_entry_value_json(
    const json_sync_state_entry *entry,
    size_t *value_length
);
json_sync_version_t json_sync_state_entry_version(
    const json_sync_state_entry *entry
);
size_t json_sync_state_entry_path_length(const json_sync_state_entry *entry);
const char *json_sync_state_entry_path_segment(
    const json_sync_state_entry *entry,
    size_t index,
    size_t *segment_length
);

/* Highest version assigned to any entry, or zero for an empty store. */
json_sync_version_t json_sync_state_store_current_version(
    const json_sync_state_store *store
);

#ifdef __cplusplus
}
#endif

#endif /* JSON_SYNC_STATE_STORE_H */

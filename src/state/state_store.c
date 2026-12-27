#include "state_store.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef struct json_sync_version_bucket json_sync_version_bucket;
typedef struct json_sync_version_ref json_sync_version_ref;

struct json_sync_state_entry {
    char *segment;
    size_t segment_length;

    struct json_sync_state_entry *parent;
    struct json_sync_state_entry *first_child;
    struct json_sync_state_entry *next_sibling;

    char *value_json;
    size_t value_length;
    json_sync_version_t version;
    bool has_value;

    json_sync_version_ref *version_ref;
};

struct json_sync_version_ref {
    json_sync_state_entry *entry;
    json_sync_version_bucket *bucket;
    json_sync_version_ref *previous;
    json_sync_version_ref *next;
};

struct json_sync_version_bucket {
    json_sync_version_t version;
    size_t count;
    json_sync_version_ref *first;
    json_sync_version_ref *last;
    json_sync_version_bucket *previous;
    json_sync_version_bucket *next;
};

struct json_sync_state_store {
    json_sync_state_entry root;
    json_sync_version_bucket *first_bucket;
    json_sync_version_t current_version;
};

static char *copy_bytes(const char *source, size_t length)
{
    char *copy;

    if (length == SIZE_MAX) {
        return NULL;
    }

    copy = malloc(length + 1U);
    if (copy == NULL) {
        return NULL;
    }

    if (length > 0U) {
        memcpy(copy, source, length);
    }
    copy[length] = '\0';
    return copy;
}

static bool path_segment_valid(const json_sync_path_segment *segment)
{
    return segment != NULL && (segment->data != NULL || segment->length == 0U);
}

static json_sync_state_entry *find_child(
    const json_sync_state_entry *parent,
    const json_sync_path_segment *segment
)
{
    json_sync_state_entry *child = parent->first_child;

    while (child != NULL) {
        if (child->segment_length == segment->length &&
            (segment->length == 0U ||
             memcmp(child->segment, segment->data, segment->length) == 0)) {
            return child;
        }
        child = child->next_sibling;
    }

    return NULL;
}

static json_sync_state_entry *find_or_create_path(
    json_sync_state_store *store,
    const json_sync_path_segment *path,
    size_t path_length
)
{
    json_sync_state_entry *parent = &store->root;
    size_t index;

    for (index = 0U; index < path_length; ++index) {
        json_sync_state_entry *child = find_child(parent, &path[index]);

        if (child == NULL) {
            child = calloc(1U, sizeof(*child));
            if (child == NULL) {
                return NULL;
            }

            child->segment = copy_bytes(path[index].data, path[index].length);
            if (child->segment == NULL) {
                free(child);
                return NULL;
            }

            child->segment_length = path[index].length;
            child->parent = parent;
            child->next_sibling = parent->first_child;
            parent->first_child = child;
        }

        parent = child;
    }

    return parent;
}

static void free_entry_tree(json_sync_state_entry *entry)
{
    json_sync_state_entry *child = entry->first_child;

    while (child != NULL) {
        json_sync_state_entry *next = child->next_sibling;
        free_entry_tree(child);
        child = next;
    }

    free(entry->segment);
    free(entry->value_json);
    free(entry);
}

static json_sync_version_bucket *find_or_create_bucket(
    json_sync_state_store *store,
    json_sync_version_t version
)
{
    json_sync_version_bucket *current = store->first_bucket;
    json_sync_version_bucket *previous = NULL;

    while (current != NULL && current->version < version) {
        previous = current;
        current = current->next;
    }

    if (current != NULL && current->version == version) {
        return current;
    }

    current = calloc(1U, sizeof(*current));
    if (current == NULL) {
        return NULL;
    }

    current->version = version;
    current->previous = previous;
    current->next = previous == NULL ? store->first_bucket : previous->next;

    if (current->previous != NULL) {
        current->previous->next = current;
    } else {
        store->first_bucket = current;
    }

    if (current->next != NULL) {
        current->next->previous = current;
    }

    return current;
}

static void unlink_bucket(
    json_sync_state_store *store,
    json_sync_version_bucket *bucket
)
{
    if (bucket->previous != NULL) {
        bucket->previous->next = bucket->next;
    } else {
        store->first_bucket = bucket->next;
    }

    if (bucket->next != NULL) {
        bucket->next->previous = bucket->previous;
    }

    free(bucket);
}

static void unlink_version_ref(
    json_sync_state_store *store,
    json_sync_version_ref *reference
)
{
    json_sync_version_bucket *bucket = reference->bucket;

    if (reference->previous != NULL) {
        reference->previous->next = reference->next;
    } else {
        bucket->first = reference->next;
    }

    if (reference->next != NULL) {
        reference->next->previous = reference->previous;
    } else {
        bucket->last = reference->previous;
    }

    --bucket->count;
    free(reference);

    if (bucket->count == 0U) {
        unlink_bucket(store, bucket);
    }
}

static void append_version_ref(
    json_sync_version_bucket *bucket,
    json_sync_version_ref *reference,
    json_sync_state_entry *entry
)
{
    reference->entry = entry;
    reference->bucket = bucket;
    reference->previous = bucket->last;
    reference->next = NULL;

    if (bucket->last != NULL) {
        bucket->last->next = reference;
    } else {
        bucket->first = reference;
    }

    bucket->last = reference;
    ++bucket->count;
}

json_sync_state_store *json_sync_state_store_create(void)
{
    return calloc(1U, sizeof(json_sync_state_store));
}

void json_sync_state_store_destroy(json_sync_state_store *store)
{
    json_sync_version_bucket *bucket;

    if (store == NULL) {
        return;
    }

    bucket = store->first_bucket;
    while (bucket != NULL) {
        json_sync_version_bucket *next_bucket = bucket->next;
        json_sync_version_ref *reference = bucket->first;

        while (reference != NULL) {
            json_sync_version_ref *next_reference = reference->next;
            free(reference);
            reference = next_reference;
        }

        free(bucket);
        bucket = next_bucket;
    }

    while (store->root.first_child != NULL) {
        json_sync_state_entry *child = store->root.first_child;
        store->root.first_child = child->next_sibling;
        free_entry_tree(child);
    }

    free(store);
}

json_sync_error_code json_sync_state_store_set(
    json_sync_state_store *store,
    const json_sync_path_segment *path,
    size_t path_length,
    const char *value_json,
    size_t value_length,
    json_sync_version_t version
)
{
    json_sync_state_entry *entry;
    json_sync_version_ref *new_reference;
    json_sync_version_bucket *new_bucket;
    char *new_value;
    size_t index;

    if (store == NULL || path == NULL || path_length == 0U ||
        value_json == NULL || value_length == 0U || version == 0U) {
        return JSON_SYNC_ERROR_INVALID_ARGUMENT;
    }

    if (version < store->current_version) {
        return JSON_SYNC_ERROR_VERSION_MISMATCH;
    }

    for (index = 0U; index < path_length; ++index) {
        if (!path_segment_valid(&path[index])) {
            return JSON_SYNC_ERROR_INVALID_ARGUMENT;
        }
    }

    new_value = copy_bytes(value_json, value_length);
    if (new_value == NULL) {
        return JSON_SYNC_ERROR_OUT_OF_MEMORY;
    }

    entry = find_or_create_path(store, path, path_length);
    if (entry == NULL) {
        free(new_value);
        return JSON_SYNC_ERROR_OUT_OF_MEMORY;
    }

    /* Repeated writes within one version replace the value, not the reference. */
    if (entry->has_value && entry->version == version) {
        free(entry->value_json);
        entry->value_json = new_value;
        entry->value_length = value_length;
        return JSON_SYNC_ERROR_NONE;
    }

    new_reference = calloc(1U, sizeof(*new_reference));
    if (new_reference == NULL) {
        free(new_value);
        return JSON_SYNC_ERROR_OUT_OF_MEMORY;
    }

    new_bucket = find_or_create_bucket(store, version);
    if (new_bucket == NULL) {
        free(new_reference);
        free(new_value);
        return JSON_SYNC_ERROR_OUT_OF_MEMORY;
    }

    if (entry->version_ref != NULL) {
        unlink_version_ref(store, entry->version_ref);
    }

    append_version_ref(new_bucket, new_reference, entry);
    entry->version_ref = new_reference;
    free(entry->value_json);
    entry->value_json = new_value;
    entry->value_length = value_length;
    entry->version = version;
    entry->has_value = true;

    if (version > store->current_version) {
        store->current_version = version;
    }

    return JSON_SYNC_ERROR_NONE;
}

const json_sync_state_entry *json_sync_state_store_find(
    const json_sync_state_store *store,
    const json_sync_path_segment *path,
    size_t path_length
)
{
    const json_sync_state_entry *current;
    size_t index;

    if (store == NULL || path == NULL || path_length == 0U) {
        return NULL;
    }

    current = &store->root;
    for (index = 0U; index < path_length; ++index) {
        if (!path_segment_valid(&path[index])) {
            return NULL;
        }
        current = find_child(current, &path[index]);
        if (current == NULL) {
            return NULL;
        }
    }

    return current->has_value ? current : NULL;
}

size_t json_sync_state_store_change_count_after(
    const json_sync_state_store *store,
    json_sync_version_t after_version
)
{
    const json_sync_version_bucket *bucket;
    size_t count = 0U;

    if (store == NULL) {
        return 0U;
    }

    bucket = store->first_bucket;
    while (bucket != NULL && bucket->version <= after_version) {
        bucket = bucket->next;
    }

    while (bucket != NULL) {
        if (SIZE_MAX - count < bucket->count) {
            return SIZE_MAX;
        }
        count += bucket->count;
        bucket = bucket->next;
    }

    return count;
}

const json_sync_state_entry *json_sync_state_store_change_after(
    const json_sync_state_store *store,
    json_sync_version_t after_version,
    size_t index
)
{
    const json_sync_version_bucket *bucket;

    if (store == NULL) {
        return NULL;
    }

    bucket = store->first_bucket;
    while (bucket != NULL && bucket->version <= after_version) {
        bucket = bucket->next;
    }

    while (bucket != NULL) {
        const json_sync_version_ref *reference;

        if (index >= bucket->count) {
            index -= bucket->count;
            bucket = bucket->next;
            continue;
        }

        reference = bucket->first;
        while (reference != NULL && index > 0U) {
            reference = reference->next;
            --index;
        }

        return reference == NULL ? NULL : reference->entry;
    }

    return NULL;
}

const char *json_sync_state_entry_value_json(
    const json_sync_state_entry *entry,
    size_t *value_length
)
{
    if (value_length != NULL) {
        *value_length = entry == NULL ? 0U : entry->value_length;
    }
    return entry == NULL ? NULL : entry->value_json;
}

json_sync_version_t json_sync_state_entry_version(
    const json_sync_state_entry *entry
)
{
    return entry == NULL ? 0U : entry->version;
}

size_t json_sync_state_entry_path_length(const json_sync_state_entry *entry)
{
    size_t length = 0U;

    while (entry != NULL && entry->parent != NULL) {
        ++length;
        entry = entry->parent;
    }

    return length;
}

const char *json_sync_state_entry_path_segment(
    const json_sync_state_entry *entry,
    size_t index,
    size_t *segment_length
)
{
    size_t depth = json_sync_state_entry_path_length(entry);
    size_t reverse_index;

    if (segment_length != NULL) {
        *segment_length = 0U;
    }

    if (entry == NULL || index >= depth) {
        return NULL;
    }

    for (reverse_index = depth - 1U; reverse_index > index; --reverse_index) {
        entry = entry->parent;
    }

    if (segment_length != NULL) {
        *segment_length = entry->segment_length;
    }
    return entry->segment;
}

json_sync_version_t json_sync_state_store_current_version(
    const json_sync_state_store *store
)
{
    return store == NULL ? 0U : store->current_version;
}

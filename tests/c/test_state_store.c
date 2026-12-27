#include <assert.h>
#include <stddef.h>
#include <string.h>

#include "state/state_store.h"

void test_state_store(void)
{
    json_sync_state_store *store = json_sync_state_store_create();
    const json_sync_path_segment akki_name[] = {
        {"users", 5U}, {"akki", 4U}, {"name", 4U}
    };
    const json_sync_path_segment jas_name[] = {
        {"users", 5U}, {"jas", 3U}, {"name", 4U}
    };
    const json_sync_state_entry *entry;
    size_t value_length;
    size_t segment_length;
    const char *value;

    assert(store != NULL);

    assert(json_sync_state_store_set(
        store, akki_name, 3U, "\"Akki\"", 6U, 1U
    ) == JSON_SYNC_ERROR_NONE);
    assert(json_sync_state_store_set(
        store, jas_name, 3U, "\"Jas\"", 5U, 1U
    ) == JSON_SYNC_ERROR_NONE);

    assert(json_sync_state_store_current_version(store) == 1U);
    assert(json_sync_state_store_change_count_after(store, 0U) == 2U);
    assert(json_sync_state_store_change_count_after(store, 1U) == 0U);
    assert(json_sync_state_store_change_after(store, 0U, 0U) != NULL);
    assert(json_sync_state_store_change_after(store, 0U, 1U) != NULL);
    assert(json_sync_state_store_change_after(store, 0U, 2U) == NULL);

    entry = json_sync_state_store_find(store, akki_name, 3U);
    assert(entry != NULL);
    assert(json_sync_state_entry_version(entry) == 1U);
    assert(json_sync_state_entry_path_length(entry) == 3U);
    assert(strcmp(json_sync_state_entry_path_segment(entry, 0U, NULL), "users") == 0);
    assert(strcmp(json_sync_state_entry_path_segment(entry, 1U, NULL), "akki") == 0);
    assert(strcmp(json_sync_state_entry_path_segment(entry, 2U, NULL), "name") == 0);

    /* Updating one key moves its only reference from v1 to v2. */
    assert(json_sync_state_store_set(
        store, jas_name, 3U, "340", 3U, 2U
    ) == JSON_SYNC_ERROR_NONE);

    assert(json_sync_state_store_change_count_after(store, 0U) == 2U);
    assert(json_sync_state_store_change_count_after(store, 1U) == 1U);
    assert(json_sync_state_store_change_count_after(store, 2U) == 0U);

    entry = json_sync_state_store_change_after(store, 1U, 0U);
    assert(entry != NULL);
    assert(json_sync_state_entry_version(entry) == 2U);
    assert(strcmp(json_sync_state_entry_path_segment(entry, 1U, NULL), "jas") == 0);
    value = json_sync_state_entry_value_json(entry, &value_length);
    assert(value != NULL && value_length == 3U);
    assert(memcmp(value, "340", 3U) == 0);

    /* A second write in the same version replaces the value, not the ref. */
    assert(json_sync_state_store_set(
        store, jas_name, 3U, "341", 3U, 2U
    ) == JSON_SYNC_ERROR_NONE);
    assert(json_sync_state_store_change_count_after(store, 1U) == 1U);

    entry = json_sync_state_store_find(store, jas_name, 3U);
    assert(entry != NULL);
    value = json_sync_state_entry_value_json(entry, &value_length);
    assert(value != NULL && value_length == 3U);
    assert(memcmp(value, "341", 3U) == 0);

    /* Identical leaf names under different parents remain distinct paths. */
    assert(json_sync_state_store_find(store, akki_name, 3U) != NULL);
    assert(json_sync_state_entry_path_segment(entry, 2U, &segment_length) != NULL);
    assert(segment_length == 4U);

    assert(json_sync_state_store_set(
        store, jas_name, 3U, "0", 1U, 0U
    ) == JSON_SYNC_ERROR_INVALID_ARGUMENT);
    assert(json_sync_state_store_set(
        store, akki_name, 3U, "\"stale\"", 7U, 1U
    ) == JSON_SYNC_ERROR_VERSION_MISMATCH);

    json_sync_state_store_destroy(store);
}

/*
 * White-box tests for V1Store.
 *
 * This test translation unit includes main.c so it can inspect private
 * structures and internal invariants. Keep this separate from public-API
 * tests, which should include only v1.h and link against the library.
 *
 * Build from the repository root:
 *   gcc -Wall -Wextra -Wpedantic -std=c11 -g \
 *       -Ithird_party/yyjson/src \
 *       tests/test_v1.c third_party/yyjson/src/yyjson.c -o test_v1
 *
 * Run:
 *   ./test_v1
 *
 * For memory/undefined-behavior checking (GCC or Clang):
 *   gcc -Wall -Wextra -Wpedantic -std=c11 -g \
 *       -fsanitize=address,undefined -fno-omit-frame-pointer \
 *       -Ithird_party/yyjson/src \
 *       tests/test_v1.c third_party/yyjson/src/yyjson.c -o test_v1_asan
 *   ./test_v1_asan
 */
#define V1_NO_MAIN
#include "../src/main.c"

static const char *active_test = "startup";

#define CHECK(condition) do {                                                \
    if (!(condition)) {                                                      \
        fprintf(stderr, "\nFAIL [%s] at %s:%d: %s\n",                    \
                active_test, __FILE__, __LINE__, #condition);                \
        exit(EXIT_FAILURE);                                                  \
    }                                                                        \
} while (0)

#define RUN_TEST(function) do {                                              \
    active_test = #function;                                                 \
    function();                                                              \
    printf("[PASS] %s\n", active_test);                                     \
} while (0)

static int is_json_object(const char *json)
{
    if (!json)
        return 0;

    yyjson_doc *doc = yyjson_read(json, strlen(json), 0);
    if (!doc)
        return 0;

    int valid = yyjson_is_obj(yyjson_doc_get_root(doc));
    yyjson_doc_free(doc);
    return valid;
}

static void expect_value(const V1Store *store, const char *path,
                         const char *expected)
{
    const char *actual = v1_get(store, path);

    if (!expected) {
        if (actual) {
            fprintf(stderr, "Path '%s': expected NULL, got '%s'\n",
                    path, actual);
            CHECK(actual == NULL);
        }
        return;
    }

    if (!actual || strcmp(actual, expected) != 0) {
        fprintf(stderr, "Path '%s': expected '%s', got '%s'\n",
                path, expected, actual ? actual : "NULL");
        CHECK(actual && strcmp(actual, expected) == 0);
    }
}

static void expect_decode(const V1Store *store, const char *since_version,
                          const char *expected)
{
    char *actual = v1_decode(store, since_version);

    int matches = actual && strcmp(actual, expected) == 0;
    if (!matches) {
        fprintf(stderr,
                "Decode since version '%s' mismatch.\nExpected: %s\nActual:   %s\n",
                since_version, expected, actual ? actual : "NULL");
        free(actual);
        CHECK(matches);
    }

    CHECK(is_json_object(actual));
    free(actual);
}

static void expect_decoded_string(const char *decoded_json, const char *key,
                                  const char *expected)
{
    yyjson_doc *doc = yyjson_read(decoded_json, strlen(decoded_json), 0);
    CHECK(doc != NULL);

    yyjson_val *root = yyjson_doc_get_root(doc);
    yyjson_val *value = yyjson_obj_get(root, key);

    CHECK(value != NULL);
    CHECK(yyjson_is_str(value));
    CHECK(strcmp(yyjson_get_str(value), expected) == 0);

    yyjson_doc_free(doc);
}

static size_t count_chunks(const V1Store *store)
{
    size_t count = 0;
    for (const Chunk *chunk = store->chunks; chunk; chunk = chunk->next)
        count++;
    return count;
}

static size_t count_reachable_nodes(const TrieNode *node)
{
    size_t count = 1;
    for (uint32_t i = 0; i < node->child_count; i++)
        count += count_reachable_nodes(node->children[i]);
    return count;
}

/* Verify the open-addressed index maps every child position exactly once. */
static void check_index_invariants(const TrieNode *parent)
{
    CHECK(parent != NULL);

    if (!parent->index_size) {
        CHECK(parent->index == NULL);
        CHECK(parent->child_count <= V1_LINEAR_LIMIT);
        return;
    }

    CHECK(parent->index != NULL);
    CHECK((parent->index_size & (parent->index_size - 1)) == 0);
    CHECK(parent->child_count > V1_LINEAR_LIMIT);
    CHECK(parent->child_count <= parent->index_size / 2);

    unsigned char *seen = calloc(parent->child_count, sizeof(*seen));
    CHECK(seen != NULL);

    uint32_t used = 0;
    uint32_t mask = parent->index_size - 1;

    for (uint32_t slot = 0; slot < parent->index_size; slot++) {
        uint32_t entry = parent->index[slot];
        if (!entry)
            continue;

        CHECK(entry <= parent->child_count);
        uint32_t position = entry - 1;
        CHECK(!seen[position]);
        seen[position] = 1;
        used++;

        const TrieNode *child = parent->children[position];
        CHECK(child != NULL);
        CHECK(child->parent == parent);

        /* Linear probing must reach this slot without crossing an empty slot. */
        uint32_t probe = child->hash & mask;
        uint32_t probes = 0;
        while (probe != slot && probes < parent->index_size) {
            CHECK(parent->index[probe] != 0);
            probe = (probe + 1) & mask;
            probes++;
        }
        CHECK(probe == slot);
    }

    CHECK(used == parent->child_count);

    for (uint32_t i = 0; i < parent->child_count; i++) {
        const TrieNode *child = parent->children[i];
        CHECK(child != NULL);
        CHECK(seen[i]);
        CHECK(child->parent == parent);
        CHECK(child->hash == hash_key(child->key, child->key_length));
        CHECK(find_child(parent, child->key, child->key_length,
                         child->hash) == child);
    }

    free(seen);
}

/* Check cross-node, value-buffer, version, and index invariants. */
static void check_store_invariants(const V1Store *store)
{
    CHECK(store != NULL);
    CHECK(store->root != NULL);
    CHECK(store->root->parent == NULL);

    size_t listed_nodes = 0;
    for (const TrieNode *node = store->nodes; node; node = node->all_next) {
        listed_nodes++;

        CHECK(node->max_version >= node->version);
        CHECK(node->child_count <= node->child_capacity);
        CHECK(node->child_count == 0 || node->children != NULL);

        if (node->has_value) {
            CHECK(node->value != NULL);
            CHECK(node->value_capacity >= strlen(node->value) + 1);
        }
        if (node->deleted)
            CHECK(node->has_value);
        if (node->value_on_heap)
            CHECK(node->value != NULL);

        check_index_invariants(node);

        for (uint32_t i = 0; i < node->child_count; i++) {
            const TrieNode *child = node->children[i];
            CHECK(child->parent == node);
            CHECK(node->max_version >= child->max_version);
            CHECK(child->key_length == strlen(child->key));
            CHECK(child->hash == hash_key(child->key, child->key_length));
        }
    }

    CHECK(listed_nodes == count_reachable_nodes(store->root));
}

static void test_initial_json_loading(void)
{
    const char *json =
        "{"
        "\"text\":\"hello\","
        "\"escaped\":\"line\\nnext\","
        "\"number\":42,"
        "\"decimal\":3.5,"
        "\"enabled\":true,"
        "\"disabled\":false,"
        "\"nothing\":null,"
        "\"nested\":{\"value\":\"inside\"},"
        "\"items\":[\"zero\",1,false,{\"name\":\"four\"}]"
        "}";

    V1Store *store = v1_create(json, "4");
    CHECK(store != NULL);

    /* Initial JSON scalar values are retained as serialized JSON fragments. */
    expect_value(store, "text", "\"hello\"");
    expect_value(store, "escaped", "\"line\\nnext\"");
    expect_value(store, "number", "42");
    expect_value(store, "decimal", "3.5");
    expect_value(store, "enabled", "true");
    expect_value(store, "disabled", "false");
    expect_value(store, "nothing", "null");
    expect_value(store, "nested.value", "\"inside\"");
    expect_value(store, "items.0", "\"zero\"");
    expect_value(store, "items.1", "1");
    expect_value(store, "items.2", "false");
    expect_value(store, "items.3.name", "\"four\"");

    char *decoded = v1_decode(store, "3");
    CHECK(decoded != NULL);
    CHECK(is_json_object(decoded));
    expect_decoded_string(decoded, "text", "hello");
    expect_decoded_string(decoded, "escaped", "line\nnext");
    free(decoded);

    expect_decode(store, "4", "{}");
    check_store_invariants(store);
    v1_destroy(store);
}

static void test_crud_and_readdition(void)
{
    V1Store *store = v1_create(
        "{\"profile\":{\"name\":\"Ada\",\"age\":30}}", "1");
    CHECK(store != NULL);

    expect_value(store, "profile.name", "\"Ada\"");
    expect_value(store, "profile.age", "30");
    expect_value(store, "profile.phone", NULL);

    /* Update an existing value and add a previously missing value. */
    CHECK(v1_update(store, "profile.name", "\"Grace\"", "2"));
    CHECK(v1_add(store, "profile.phone", "\"12345\"", "3"));
    expect_value(store, "profile.name", "\"Grace\"");
    expect_value(store, "profile.phone", "\"12345\"");

    /* An add must not overwrite an existing, non-deleted value. */
    CHECK(!v1_add(store, "profile.name", "\"Overwritten\"", "3"));
    expect_value(store, "profile.name", "\"Grace\"");

    /* Missing paths cannot be updated or deleted. */
    CHECK(!v1_update(store, "profile.missing", "1", "4"));
    CHECK(!v1_delete(store, "profile.missing", "4"));
    expect_value(store, "profile.missing", NULL);

    /* Delete is visible as NULL in the decoded change set. */
    CHECK(v1_delete(store, "profile.age", "4"));
    CHECK(!v1_delete(store, "profile.age", "5"));
    CHECK(!v1_update(store, "profile.age", "31", "5"));
    expect_value(store, "profile.age", NULL);
    expect_decode(store, "3", "{\"profile.age\":null}");

    /* A deleted path may be added again, then updated normally. */
    CHECK(v1_add(store, "profile.age", "31", "5"));
    CHECK(v1_update(store, "profile.age", "32", "6"));
    CHECK(v1_delete(store, "profile.phone", "7"));

    expect_value(store, "profile.age", "32");
    expect_value(store, "profile.phone", NULL);
    expect_decode(store, "4",
                  "{\"profile.age\":32,\"profile.phone\":null}");
    expect_decode(store, "7", "{}");

    check_store_invariants(store);
    v1_destroy(store);
}

static void test_version_boundaries_and_subtree_pruning(void)
{
    V1Store *store = v1_create(
        "{\"a\":{\"b\":1,\"c\":2},\"d\":{\"e\":3}}", "1");
    CHECK(store != NULL);

    CHECK(v1_update(store, "a.c", "8", "9"));
    /* A lower version on a different leaf must not lower ancestor max_version. */
    CHECK(v1_update(store, "a.b", "6", "3"));

    TrieNode *a = find_path(store, "a");
    TrieNode *d = find_path(store, "d");
    CHECK(a != NULL && d != NULL);
    CHECK(a->max_version == 9);
    CHECK(d->max_version == 1);

    expect_decode(store, "8", "{\"a.c\":8}");
    expect_decode(store, "9", "{}");

    v1_destroy(store);

    /* Version zero is valid; decode uses a strict greater-than comparison. */
    store = v1_create("{}", "0");
    CHECK(store != NULL);
    CHECK(v1_add(store, "zero", "0", "0"));
    expect_value(store, "zero", "0");
    expect_decode(store, "0", "{}");
    v1_destroy(store);

    /* The largest uint64 version is accepted without wrapping. */
    store = v1_create("{}", "1");
    CHECK(store != NULL);
    CHECK(v1_add(store, "max", "1", "18446744073709551615"));
    expect_decode(store, "18446744073709551614", "{\"max\":1}");
    expect_decode(store, "18446744073709551615", "{}");
    v1_destroy(store);
}

static void test_hash_index_growth_and_collisions(void)
{
    V1Store *store = v1_create("{}", "1");
    CHECK(store != NULL);

    char path[64];

    /* The first eight children use linear lookup. */
    for (int i = 0; i < V1_LINEAR_LIMIT; i++) {
        snprintf(path, sizeof(path), "h.small%d", i);
        CHECK(v1_add(store, path, "1", "1"));
    }

    TrieNode *h = find_path(store, "h");
    CHECK(h != NULL);
    CHECK(h->child_count == V1_LINEAR_LIMIT);
    CHECK(h->index_size == 0);

    /* The ninth child crosses the threshold and creates the hash index. */
    CHECK(v1_add(store, "h.threshold", "2", "1"));
    CHECK(h->index_size >= 2 * h->child_count);

    /* These distinct strings are a known 32-bit FNV-1a collision pair. */
    CHECK(hash_key("costarring", 10) == hash_key("liquid", 6));
    CHECK(v1_add(store, "h.costarring", "3", "1"));
    CHECK(v1_add(store, "h.liquid", "4", "1"));
    expect_value(store, "h.costarring", "3");
    expect_value(store, "h.liquid", "4");

    /* Repeated insertions exercise several index-resize operations. */
    for (int i = 0; i < 5000; i++) {
        snprintf(path, sizeof(path), "h.key%d", i);
        CHECK(v1_add(store, path, "5", "1"));
    }

    for (int i = 0; i < 5000; i++) {
        snprintf(path, sizeof(path), "h.key%d", i);
        expect_value(store, path, "5");
    }

    CHECK(h->child_count == V1_LINEAR_LIMIT + 1 + 2 + 5000);
    check_index_invariants(h);
    check_store_invariants(store);
    v1_destroy(store);
}

static void test_arena_and_value_buffer_reuse(void)
{
    V1Store *store = v1_create("{\"a\":\"abcdef\"}", "1");
    CHECK(store != NULL);

    size_t big_size = (size_t)V1_CHUNK_SIZE * 2;
    char *huge = malloc(big_size);
    CHECK(huge != NULL);
    /* Keep the large value a valid JSON string fragment. */
    huge[0] = '"';
    memset(huge + 1, 'x', big_size - 3);
    huge[big_size - 2] = '"';
    huge[big_size - 1] = '\0';

    /* A value larger than the standard chunk gets a dedicated large chunk. */
    CHECK(v1_add(store, "huge", huge, "2"));
    CHECK(count_chunks(store) >= 2);
    CHECK(store->chunks->size >= big_size);
    expect_value(store, "huge", huge);

    /* Growing an existing arena-backed value moves it to the heap. */
    CHECK(v1_update(store, "a", huge, "3"));
    TrieNode *a = find_path(store, "a");
    CHECK(a != NULL);
    CHECK(a->value_on_heap);
    CHECK(a->value_capacity >= big_size);

    /* Shrinking reuses the existing allocation rather than replacing it. */
    char *old_buffer = a->value;
    size_t old_capacity = a->value_capacity;
    CHECK(v1_update(store, "a", "1", "4"));
    CHECK(a->value == old_buffer);
    CHECK(a->value_capacity == old_capacity);
    expect_value(store, "a", "1");

    /* The source may be the current value buffer itself. */
    CHECK(v1_update(store, "a", v1_get(store, "a"), "5"));
    expect_value(store, "a", "1");

    /* Overlapping source and destination ranges must be safe (memmove). */
    CHECK(v1_update(store, "a", "abcdef", "6"));
    CHECK(v1_update(store, "a", v1_get(store, "a") + 2, "7"));
    expect_value(store, "a", "cdef");

    /* Repeated changes between long and short values retain valid storage. */
    CHECK(v1_update(store, "a", "null", "8"));
    CHECK(v1_update(store, "a", "true", "9"));
    expect_value(store, "a", "true");

    /* The final change set remains valid JSON, including the large value. */
    char *decoded = v1_decode(store, "1");
    CHECK(decoded != NULL && is_json_object(decoded));
    yyjson_doc *doc = yyjson_read(decoded, strlen(decoded), 0);
    CHECK(doc != NULL);
    yyjson_val *large_value = yyjson_obj_get(
        yyjson_doc_get_root(doc), "huge");
    CHECK(large_value != NULL && yyjson_is_str(large_value));
    CHECK(strlen(yyjson_get_str(large_value)) == big_size - 3);
    yyjson_doc_free(doc);
    free(decoded);

    free(huge);
    check_store_invariants(store);
    v1_destroy(store);
}

static void test_invalid_paths_versions_and_arguments(void)
{
    V1Store *store = v1_create("{}", "1");
    CHECK(store != NULL);

    const char *invalid_paths[] = {
        "", ".", ".a", "a.", "a..b", "a..", "a\\", "a\\x", "a\\q",
        "valid.prefix..invalid"
    };

    for (size_t i = 0; i < sizeof(invalid_paths) / sizeof(invalid_paths[0]); i++) {
        CHECK(!v1_add(store, invalid_paths[i], "1", "2"));
        CHECK(v1_get(store, invalid_paths[i]) == NULL);
    }

    /* Full-path validation must happen before creating any partial nodes. */
    CHECK(store->root->child_count == 0);
    CHECK(find_path(store, "valid") == NULL);

    const char *invalid_versions[] = {
        "", "-1", "+1", " 1", "1 ", "1a",
        "18446744073709551616"
    };

    for (size_t i = 0; i < sizeof(invalid_versions) / sizeof(invalid_versions[0]); i++)
        CHECK(!v1_add(store, "version", "1", invalid_versions[i]));

    CHECK(find_path(store, "version") == NULL);

    CHECK(!v1_add(store, "null-value", NULL, "2"));
    CHECK(!v1_add(store, NULL, "1", "2"));
    CHECK(!v1_add(store, "x", "1", NULL));
    CHECK(!v1_update(store, NULL, "1", "2"));
    CHECK(!v1_update(store, "x", NULL, "2"));
    CHECK(!v1_delete(store, NULL, "2"));
    CHECK(v1_get(store, NULL) == NULL);
    CHECK(v1_decode(store, NULL) == NULL);
    CHECK(v1_decode(store, "-1") == NULL);

    CHECK(store->root->child_count == 0);
    check_store_invariants(store);
    v1_destroy(store);

    /* Invalid JSON documents and non-object roots must be rejected. */
    CHECK(v1_create(NULL, "1") == NULL);
    CHECK(v1_create("{}", NULL) == NULL);
    CHECK(v1_create("{broken", "1") == NULL);
    CHECK(v1_create("[]", "1") == NULL);
    CHECK(v1_create("42", "1") == NULL);
    CHECK(v1_create("null", "1") == NULL);
    CHECK(v1_create("{\"\":1}", "1") == NULL);
    CHECK(v1_create("{\"a\\u0000b\":1}", "1") == NULL);
    CHECK(v1_create("{\"a\":1,\"a\":2}", "1") == NULL);

    /* Null-safe cleanup and diagnostics are part of the public API contract. */
    v1_print(NULL);
    v1_destroy(NULL);
}

static void test_path_depth_boundaries(void)
{
    char path[2 * V1_MAX_DEPTH + 8] = "a";

    for (int i = 1; i < V1_MAX_DEPTH; i++)
        strcat(path, ".a");

    V1Store *store = v1_create("{}", "1");
    CHECK(store != NULL);

    /* Exactly V1_MAX_DEPTH path segments are accepted. */
    CHECK(v1_add(store, path, "1", "2"));
    expect_value(store, path, "1");

    char *decoded = v1_decode(store, "1");
    CHECK(decoded != NULL);
    CHECK(is_json_object(decoded));
    CHECK(strstr(decoded, path) != NULL);
    free(decoded);

    size_t nodes_before = count_reachable_nodes(store->root);
    strcat(path, ".a");

    /* One segment beyond the configured maximum is rejected without mutation. */
    CHECK(!v1_add(store, path, "2", "3"));
    CHECK(count_reachable_nodes(store->root) == nodes_before);

    check_store_invariants(store);
    v1_destroy(store);

    /* JSON loading is subject to the same maximum nesting depth. */
    char json[V1_MAX_DEPTH * 6 + 8];
    char json_path[2 * V1_MAX_DEPTH + 8] = "a";
    size_t used = 0;

    for (int i = 0; i < V1_MAX_DEPTH; i++) {
        memcpy(json + used, "{\"a\":", 5);
        used += 5;
        if (i > 0)
            strcat(json_path, ".a");
    }
    json[used++] = '0';
    for (int i = 0; i < V1_MAX_DEPTH; i++)
        json[used++] = '}';
    json[used] = '\0';

    store = v1_create(json, "1");
    CHECK(store != NULL);
    expect_value(store, json_path, "0");
    v1_destroy(store);

    /* A document with one additional nested object must be rejected. */
    used = 0;
    for (int i = 0; i < V1_MAX_DEPTH + 1; i++) {
        memcpy(json + used, "{\"a\":", 5);
        used += 5;
    }
    json[used++] = '0';
    for (int i = 0; i < V1_MAX_DEPTH + 1; i++)
        json[used++] = '}';
    json[used] = '\0';

    CHECK(v1_create(json, "1") == NULL);
}

static void test_literal_and_escaped_keys(void)
{
    V1Store *store = v1_create(
        "{\"user.name\":1,\"user\":{\"name\":2},"
        "\"q\\\"k\":3,\"b\\\\k\":4,\"caf\\u00e9\":5}", "1");
    CHECK(store != NULL);

    /* Literal dots and nested paths must remain distinguishable. */
    expect_value(store, "user\\.name", "1");
    expect_value(store, "user.name", "2");
    expect_value(store, "q\"k", "3");
    expect_value(store, "b\\\\k", "4");
    expect_value(store, "caf\xc3\xa9", "5");

    expect_decode(store, "0",
        "{\"user\\\\.name\":1,\"user.name\":2,"
        "\"q\\\"k\":3,\"b\\\\\\\\k\":4,\"caf\xc3\xa9\":5}");

    /* Escaped segments larger than the stack buffer exercise heap decoding. */
    char long_path[1024] = "x\\.";
    memset(long_path + 3, 'y', 500);
    long_path[503] = '\0';

    CHECK(v1_add(store, long_path, "6", "2"));
    expect_value(store, long_path, "6");

    char *decoded = v1_decode(store, "1");
    CHECK(decoded != NULL);
    CHECK(is_json_object(decoded));
    CHECK(strstr(decoded, "x\\\\.yyyy") != NULL);
    free(decoded);

    check_store_invariants(store);
    v1_destroy(store);
}

static void test_public_api_null_safety(void)
{
    CHECK(!v1_add(NULL, "a", "1", "1"));
    CHECK(!v1_update(NULL, "a", "1", "1"));
    CHECK(!v1_delete(NULL, "a", "1"));
    CHECK(v1_get(NULL, "a") == NULL);
    CHECK(v1_decode(NULL, "1") == NULL);

    /* Repeated destruction should only be performed on a live pointer once. */
    V1Store *store = v1_create("{}", "1");
    CHECK(store != NULL);
    v1_destroy(store);
}

int main(void)
{
    RUN_TEST(test_initial_json_loading);
    RUN_TEST(test_crud_and_readdition);
    RUN_TEST(test_version_boundaries_and_subtree_pruning);
    RUN_TEST(test_hash_index_growth_and_collisions);
    RUN_TEST(test_arena_and_value_buffer_reuse);
    RUN_TEST(test_invalid_paths_versions_and_arguments);
    RUN_TEST(test_path_depth_boundaries);
    RUN_TEST(test_literal_and_escaped_keys);
    RUN_TEST(test_public_api_null_safety);

    puts("\nAll V1 white-box tests passed.");
    return EXIT_SUCCESS;
}

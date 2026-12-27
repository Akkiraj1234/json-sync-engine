#include "v1.h"

#include <yyjson.h>

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>

/* Maximum segments in a path. Bounds recursion on hostile input. */
#define V1_MAX_DEPTH 256
/* Nodes with more children than this get a hash index. */
#define V1_LINEAR_LIMIT 8
#define V1_CHUNK_SIZE (64 * 1024)
/* Escaped path segments longer than this are unescaped on the heap. */
#define V1_SEGMENT_STACK 128

#define V1_ALIGN _Alignof(max_align_t)
_Static_assert((V1_ALIGN & (V1_ALIGN - 1)) == 0,
               "alignment must be a power of two");

/* ==============================
   Data structures
   ============================== */

typedef struct TrieNode
{
    struct TrieNode *parent;
    struct TrieNode *all_next;   /* every node, for cheap destroy */

    struct TrieNode **children;  /* insertion order */
    uint32_t *index;             /* hash slot -> child position + 1 */
    uint32_t child_count;
    uint32_t child_capacity;
    uint32_t index_size;         /* 0 or a power of two */

    uint32_t hash;
    size_t key_length;

    char *value;
    size_t value_capacity;

    uint64_t version;
    uint64_t max_version;        /* newest version in this subtree */

    unsigned char has_value;
    unsigned char deleted;
    unsigned char value_on_heap;

    char key[];
} TrieNode;

typedef struct Chunk
{
    struct Chunk *next;
    size_t used;
    size_t size;
    max_align_t data[];
} Chunk;

struct V1Store
{
    TrieNode *root;
    TrieNode *nodes;
    Chunk *chunks;
};

/* ==============================
   Arena
   ============================== */

static void *arena_alloc(V1Store *store, size_t size)
{
    /* Covers both the rounding below and the chunk header. */
    if (size > SIZE_MAX - sizeof(Chunk) - V1_ALIGN)
        return NULL;

    size = (size + V1_ALIGN - 1) & ~(V1_ALIGN - 1);

    Chunk *chunk = store->chunks;

    if (!chunk || chunk->size - chunk->used < size)
    {
        size_t capacity = size > V1_CHUNK_SIZE ? size : V1_CHUNK_SIZE;

        chunk = malloc(sizeof(Chunk) + capacity);

        if (!chunk)
            return NULL;

        chunk->used = 0;
        chunk->size = capacity;
        chunk->next = store->chunks;
        store->chunks = chunk;
    }

    void *memory = (char *)chunk->data + chunk->used;
    chunk->used += size;

    return memory;
}

/* ==============================
   Helpers
   ============================== */

static int parse_version(const char *version, uint64_t *result)
{
    if (!version || !*version)
        return 0;

    for (const char *p = version; *p; p++)
    {
        if (*p < '0' || *p > '9')
            return 0;
    }

    errno = 0;

    char *end;
    unsigned long long number = strtoull(version, &end, 10);

    if (errno == ERANGE || end == version || *end != '\0' ||
        number > UINT64_MAX)
        return 0;

    *result = number;

    return 1;
}

static uint32_t hash_key(const char *key, size_t length)
{
    uint32_t hash = 2166136261u; /* FNV-1a */

    for (size_t i = 0; i < length; i++)
    {
        hash ^= (unsigned char)key[i];
        hash *= 16777619u;
    }

    return hash;
}

/* ==============================
   Trie operations
   ============================== */

static int key_equals(const TrieNode *node, const char *key,
                      size_t length, uint32_t hash)
{
    return node->hash == hash &&
           node->key_length == length &&
           memcmp(node->key, key, length) == 0;
}

static TrieNode *find_child(const TrieNode *parent, const char *key,
                            size_t length, uint32_t hash)
{
    if (!parent->index_size)
    {
        for (uint32_t i = 0; i < parent->child_count; i++)
        {
            if (key_equals(parent->children[i], key, length, hash))
                return parent->children[i];
        }

        return NULL;
    }

    uint32_t mask = parent->index_size - 1;

    for (uint32_t slot = hash & mask;
         parent->index[slot];
         slot = (slot + 1) & mask)
    {
        TrieNode *child = parent->children[parent->index[slot] - 1];

        if (key_equals(child, key, length, hash))
            return child;
    }

    return NULL;
}

static void index_insert(uint32_t *index, uint32_t size,
                         uint32_t hash, uint32_t position)
{
    uint32_t mask = size - 1;
    uint32_t slot = hash & mask;

    while (index[slot])
        slot = (slot + 1) & mask;

    index[slot] = position + 1;
}

/* Make room for one more child, so that linking it cannot fail. */
static int reserve_child(TrieNode *parent)
{
    if (parent->child_count >= UINT32_MAX / 8)
        return 0; /* also keeps needed * 2 from wrapping */

    uint32_t needed = parent->child_count + 1;

    if (needed > parent->child_capacity)
    {
        if (parent->child_capacity > UINT32_MAX / 2)
            return 0;

        uint32_t capacity = parent->child_capacity
            ? parent->child_capacity * 2 : 4;

#if SIZE_MAX <= UINT32_MAX /* only 32-bit size_t can overflow here */
        if (capacity > SIZE_MAX / sizeof(*parent->children))
            return 0;
#endif

        TrieNode **children = realloc(
            parent->children, capacity * sizeof(*children));

        if (!children)
            return 0;

        parent->children = children;
        parent->child_capacity = capacity;
    }

    /* Keep the index at most half full. */
    if (needed > V1_LINEAR_LIMIT && needed * 2 > parent->index_size)
    {
        if (parent->index_size > UINT32_MAX / 2)
            return 0;

        uint32_t size = parent->index_size
            ? parent->index_size * 2 : 32;

        uint32_t *index = calloc(size, sizeof(*index));

        if (!index)
            return 0;

        for (uint32_t i = 0; i < parent->child_count; i++)
            index_insert(index, size, parent->children[i]->hash, i);

        free(parent->index);
        parent->index = index;
        parent->index_size = size;
    }

    return 1;
}

static TrieNode *create_node(V1Store *store, TrieNode *parent,
                             const char *key, size_t length,
                             uint32_t hash)
{
    if (parent && !reserve_child(parent))
        return NULL;

    TrieNode *node = arena_alloc(store, sizeof(TrieNode) + length + 1);

    if (!node)
        return NULL;

    memset(node, 0, sizeof(TrieNode));
    memcpy(node->key, key, length);
    node->key[length] = '\0';

    node->key_length = length;
    node->hash = hash;
    node->parent = parent;

    node->all_next = store->nodes;
    store->nodes = node;

    if (parent)
    {
        uint32_t position = parent->child_count++;

        parent->children[position] = node;

        if (parent->index_size)
            index_insert(parent->index, parent->index_size,
                         hash, position);
    }

    return node;
}

/*
 * Path syntax: '.' separates segments. Inside a segment, "\\." is a
 * literal dot and "\\\\" is a literal backslash.
 *
 * Returns the end of the segment ('.' or NUL), or NULL if the segment is
 * empty or has a bad escape. Hash and length are of the unescaped key.
 */
static const char *scan_segment(const char *p, size_t *length,
                                uint32_t *hash, int *escaped)
{
    uint32_t h = 2166136261u;
    size_t n = 0;

    *escaped = 0;

    for (; *p && *p != '.'; p++, n++)
    {
        if (*p == '\\')
        {
            p++;

            if (*p != '.' && *p != '\\')
                return NULL;

            *escaped = 1;
        }

        h ^= (unsigned char)*p;
        h *= 16777619u;
    }

    if (!n)
        return NULL;

    *length = n;
    *hash = h;

    return p;
}

/* The key bytes of a scanned segment. `*heap` must be freed. */
static const char *segment_key(const char *start, size_t length,
                               int escaped, char *stack, char **heap)
{
    *heap = NULL;

    if (!escaped)
        return start;

    char *key = stack;

    if (length > V1_SEGMENT_STACK && !(key = *heap = malloc(length)))
        return NULL;

    for (size_t i = 0; i < length; i++)
    {
        if (*start == '\\')
            start++;

        key[i] = *start++;
    }

    return key;
}

/* Walk an existing path in one pass. */
static TrieNode *find_path(const V1Store *store, const char *path)
{
    TrieNode *current = store->root;

    for (;;)
    {
        size_t length;
        uint32_t hash;
        int escaped;
        const char *end = scan_segment(path, &length, &hash, &escaped);

        if (!end)
            return NULL;

        char stack[V1_SEGMENT_STACK];
        char *heap;
        const char *key = segment_key(path, length, escaped, stack, &heap);

        if (!key)
            return NULL;

        current = find_child(current, key, length, hash);
        free(heap);

        if (!current || !*end)
            return current;

        path = end + 1;
    }
}

static TrieNode *get_child(V1Store *store, TrieNode *parent,
                           const char *key, size_t length)
{
    uint32_t hash = hash_key(key, length);

    TrieNode *child = find_child(parent, key, length, hash);

    return child ? child : create_node(store, parent, key, length, hash);
}

/* Find a path, creating what is missing. */
static TrieNode *create_path(V1Store *store, const char *path)
{
    size_t length;
    uint32_t hash;
    int escaped;
    size_t segments = 0;

    /* Validate first, so a bad path creates nothing. */
    for (const char *p = path;;)
    {
        const char *end = scan_segment(p, &length, &hash, &escaped);

        if (!end || ++segments > V1_MAX_DEPTH)
            return NULL;

        if (!*end)
            break;

        p = end + 1;
    }

    TrieNode *node = store->root;

    for (;;)
    {
        const char *end = scan_segment(path, &length, &hash, &escaped);
        char stack[V1_SEGMENT_STACK];
        char *heap;
        const char *key = segment_key(path, length, escaped, stack, &heap);

        if (!key)
            return NULL;

        node = get_child(store, node, key, length);
        free(heap);

        if (!node || !*end)
            return node;

        path = end + 1;
    }
}

static void touch(TrieNode *node, uint64_t version)
{
    node->version = version;

    /* An ancestor that is already this new has newer ancestors too. */
    for (; node && node->max_version < version; node = node->parent)
        node->max_version = version;
}

static int set_node_value(V1Store *store, TrieNode *node,
                          const char *value, uint64_t version)
{
    size_t size = strlen(value) + 1;

    if (size <= node->value_capacity)
    {
        /* memmove: value may be the result of v1_get on this node */
        memmove(node->value, value, size);
    }
    else
    {
        int heap = node->value != NULL;
        char *buffer = heap ? malloc(size) : arena_alloc(store, size);

        if (!buffer)
            return 0;

        memcpy(buffer, value, size);

        if (node->value_on_heap)
            free(node->value);

        node->value = buffer;
        node->value_capacity = size;
        node->value_on_heap = (unsigned char)heap;
    }

    node->has_value = 1;
    node->deleted = 0;

    touch(node, version);

    return 1;
}

/* ==============================
   Add / Update / Delete / Get
   ============================== */

int v1_add(V1Store *store, const char *path,
           const char *value, const char *version)
{
    uint64_t number;

    if (!store || !path || !value || !parse_version(version, &number))
        return 0;

    TrieNode *node = create_path(store, path);

    if (!node || (node->has_value && !node->deleted))
        return 0;

    return set_node_value(store, node, value, number);
}

int v1_update(V1Store *store, const char *path,
              const char *value, const char *version)
{
    uint64_t number;

    if (!store || !path || !value || !parse_version(version, &number))
        return 0;

    TrieNode *node = find_path(store, path);

    if (!node || !node->has_value || node->deleted)
        return 0;

    return set_node_value(store, node, value, number);
}

int v1_delete(V1Store *store, const char *path, const char *version)
{
    uint64_t number;

    if (!store || !path || !parse_version(version, &number))
        return 0;

    TrieNode *node = find_path(store, path);

    if (!node || !node->has_value || node->deleted)
        return 0;

    /* The buffer is kept for reuse if the path is added again. */
    node->deleted = 1;

    touch(node, number);

    return 1;
}

const char *v1_get(const V1Store *store, const char *path)
{
    if (!store || !path)
        return NULL;

    const TrieNode *node = find_path(store, path);

    if (!node || !node->has_value || node->deleted)
        return NULL;

    return node->value;
}

/* ==============================
   JSON loading
   ============================== */

static int load_value(V1Store *store, TrieNode *node, yyjson_val *value,
                      size_t depth, uint64_t version);

/* Objects and arrays build straight into the trie: no path strings. */
static int load_object(V1Store *store, TrieNode *node, yyjson_val *object,
                       size_t depth, uint64_t version)
{
    yyjson_obj_iter iter = yyjson_obj_iter_with(object);
    yyjson_val *key;

    while ((key = yyjson_obj_iter_next(&iter)))
    {
        const char *name = yyjson_get_str(key);

        /* Keys are literal. Empty keys and embedded NULs are rejected. */
        if (!name || !*name || depth >= V1_MAX_DEPTH ||
            strlen(name) != yyjson_get_len(key))
            return 0;

        TrieNode *child = get_child(store, node, name, strlen(name));

        if (!child ||
            !load_value(store, child, yyjson_obj_iter_get_val(key),
                        depth + 1, version))
            return 0;
    }

    return 1;
}

static int load_array(V1Store *store, TrieNode *node, yyjson_val *array,
                      size_t depth, uint64_t version)
{
    yyjson_arr_iter iter = yyjson_arr_iter_with(array);
    yyjson_val *value;
    size_t index = 0;

    if (depth >= V1_MAX_DEPTH)
        return yyjson_arr_iter_next(&iter) == NULL;

    while ((value = yyjson_arr_iter_next(&iter)))
    {
        char key[32];
        int length = snprintf(key, sizeof(key), "%zu", index++);

        TrieNode *child = get_child(store, node, key, (size_t)length);

        if (!child ||
            !load_value(store, child, value, depth + 1, version))
            return 0;
    }

    return 1;
}

static int load_value(V1Store *store, TrieNode *node, yyjson_val *value,
                      size_t depth, uint64_t version)
{
    if (yyjson_is_obj(value))
        return load_object(store, node, value, depth, version);

    if (yyjson_is_arr(value))
        return load_array(store, node, value, depth, version);

    if (node->has_value) /* duplicate key */
        return 0;

    if (yyjson_is_bool(value))
        return set_node_value(
            store, node, yyjson_get_bool(value) ? "true" : "false",
            version);

    if (yyjson_is_null(value))
        return set_node_value(store, node, "null", version);

    char *serialized = yyjson_val_write(value, 0, NULL);

    if (!serialized)
        return 0;

    int result = set_node_value(store, node, serialized, version);

    free(serialized);

    return result;
}

V1Store *v1_create(const char *json, const char *version)
{
    uint64_t number;

    if (!json || !parse_version(version, &number))
        return NULL;

    yyjson_doc *doc = yyjson_read(json, strlen(json), 0);

    if (!doc)
        return NULL;

    yyjson_val *root = yyjson_doc_get_root(doc);
    V1Store *store = NULL;

    if (yyjson_is_obj(root) && (store = calloc(1, sizeof(V1Store))))
    {
        store->root = create_node(store, NULL, "", 0, 0);

        if (!store->root ||
            !load_object(store, store->root, root, 0, number))
        {
            v1_destroy(store);
            store = NULL;
        }
    }

    yyjson_doc_free(doc);

    return store;
}

/* ==============================
   String buffer
   ============================== */

typedef struct
{
    char *data;
    size_t length;
    size_t capacity;
} StringBuffer;

static int buffer_append(StringBuffer *buffer, const char *text,
                         size_t length)
{
    if (length >= SIZE_MAX / 2 - buffer->length)
        return 0;

    size_t required = buffer->length + length + 1;

    if (required > buffer->capacity)
    {
        size_t capacity = buffer->capacity ? buffer->capacity : 128;

        while (capacity < required)
            capacity *= 2;

        char *data = realloc(buffer->data, capacity);

        if (!data)
            return 0;

        buffer->data = data;
        buffer->capacity = capacity;
    }

    memcpy(buffer->data + buffer->length, text, length);
    buffer->length += length;
    buffer->data[buffer->length] = '\0';

    return 1;
}

/* Escape a path for use as a JSON key, copying safe runs in one go. */
static int buffer_append_string(StringBuffer *buffer, const char *text,
                                size_t length)
{
    size_t run = 0;

    if (!buffer_append(buffer, "\"", 1))
        return 0;

    for (size_t i = 0; i < length; i++)
    {
        unsigned char c = (unsigned char)text[i];

        if (c >= 0x20 && c != '"' && c != '\\')
            continue;

        char escaped[7];

        switch (c)
        {
        case '"':  strcpy(escaped, "\\\""); break;
        case '\\': strcpy(escaped, "\\\\"); break;
        case '\b': strcpy(escaped, "\\b"); break;
        case '\f': strcpy(escaped, "\\f"); break;
        case '\n': strcpy(escaped, "\\n"); break;
        case '\r': strcpy(escaped, "\\r"); break;
        case '\t': strcpy(escaped, "\\t"); break;
        default:   snprintf(escaped, sizeof(escaped), "\\u%04x", c);
        }

        if (!buffer_append(buffer, text + run, i - run) ||
            !buffer_append(buffer, escaped, strlen(escaped)))
            return 0;

        run = i + 1;
    }

    return buffer_append(buffer, text + run, length - run) &&
           buffer_append(buffer, "\"", 1);
}

/* Append a key to a path, escaping it so the path can be fed back in. */
static int push_key(StringBuffer *path, const TrieNode *node)
{
    if (path->length && !buffer_append(path, ".", 1))
        return 0;

    for (size_t i = 0; i < node->key_length; i++)
    {
        char c = node->key[i];

        if ((c == '.' || c == '\\') && !buffer_append(path, "\\", 1))
            return 0;

        if (!buffer_append(path, &c, 1))
            return 0;
    }

    return 1;
}

/* ==============================
   Print
   ============================== */

static void print_trie(const TrieNode *node, StringBuffer *path)
{
    for (uint32_t i = 0; i < node->child_count; i++)
    {
        const TrieNode *child = node->children[i];
        size_t old_length = path->length;

        if (!push_key(path, child))
            return;

        if (child->has_value)
            printf("  %s = %s (version %llu)\n",
                   path->data,
                   child->deleted ? "<DELETED>" : child->value,
                   (unsigned long long)child->version);

        print_trie(child, path);

        path->length = old_length;
        path->data[old_length] = '\0';
    }
}

void v1_print(const V1Store *store)
{
    if (!store)
        return;

    StringBuffer path = {0};

    printf("\nTrie contents:\n");

    print_trie(store->root, &path);

    free(path.data);
}

/* ==============================
   Decoder
   ============================== */

static int append_changes(const TrieNode *node, StringBuffer *path,
                          uint64_t since, StringBuffer *output)
{
    for (uint32_t i = 0; i < node->child_count; i++)
    {
        const TrieNode *child = node->children[i];

        /* Nothing newer anywhere below: skip the whole subtree. */
        if (child->max_version <= since)
            continue;

        size_t old_length = path->length;

        if (!push_key(path, child))
            return 0;

        if (child->has_value && child->version > since)
        {
            const char *value = child->deleted ? "null" : child->value;

            if ((output->length > 1 && !buffer_append(output, ",", 1)) ||
                !buffer_append_string(output, path->data, path->length) ||
                !buffer_append(output, ":", 1) ||
                !buffer_append(output, value, strlen(value)))
                return 0;
        }

        if (!append_changes(child, path, since, output))
            return 0;

        path->length = old_length;
        path->data[old_length] = '\0';
    }

    return 1;
}

char *v1_decode(const V1Store *store, const char *since_version)
{
    uint64_t since;

    if (!store || !parse_version(since_version, &since))
        return NULL;

    StringBuffer output = {0};
    StringBuffer path = {0};

    int ok = buffer_append(&output, "{", 1) &&
             append_changes(store->root, &path, since, &output) &&
             buffer_append(&output, "}", 1);

    free(path.data);

    if (!ok)
    {
        free(output.data);
        return NULL;
    }

    return output.data;
}

/* ==============================
   Destroy
   ============================== */

void v1_destroy(V1Store *store)
{
    if (!store)
        return;

    for (TrieNode *node = store->nodes; node; node = node->all_next)
    {
        free(node->children);
        free(node->index);

        if (node->value_on_heap)
            free(node->value);
    }

    Chunk *chunk = store->chunks;

    while (chunk)
    {
        Chunk *next = chunk->next;
        free(chunk);
        chunk = next;
    }

    free(store);
}

#ifndef V1_NO_MAIN

/* ==============================
   Test helpers
   ============================== */

static void test_get(
    const V1Store *store,
    const char *path
)
{
    const char *value = v1_get(store, path);

    printf(
        "%-45s = %s\n",
        path,
        value ? value : "NULL"
    );
}

static void test_decode(
    const V1Store *store,
    const char *version
)
{
    printf("\nChanges since version %s:\n", version);

    char *result = v1_decode(store, version);

    if (!result)
    {
        printf("Decode failed.\n");
        return;
    }

    printf("%s\n", result);

    free(result);
}

/* ==============================
   Main tests
   ============================== */
int main(void)
{
    const char *json =
        "{"
        "  \"user\": {"
        "    \"name\": \"Akki\","
        "    \"age\": 22,"
        "    \"email\": \"akki@example.com\","
        "    \"address\": {"
        "      \"city\": \"Jaipur\","
        "      \"state\": \"Rajasthan\","
        "      \"country\": \"India\""
        "    },"
        "    \"settings\": {"
        "      \"theme\": \"dark\","
        "      \"notifications\": true"
        "    }"
        "  },"
        "  \"admin\": {"
        "    \"name\": \"John\","
        "    \"role\": \"administrator\""
        "  },"
        "  \"users\": ["
        "    {\"name\": \"Alice\", \"active\": true},"
        "    {\"name\": \"Bob\", \"active\": false}"
        "  ],"
        "  \"tags\": [\"c\", \"cpp\", \"python\"],"
        "  \"matrix\": [[1, 2], [3, 4]],"
        "  \"project\": {"
        "    \"name\": \"JSON Sync Engine\","
        "    \"version\": \"1.0.0\","
        "    \"status\": \"development\""
        "  }"
        "}";

    V1Store *store = v1_create(json, "1");

    if (!store)
    {
        printf("Failed to create store.\n");
        return 1;
    }

    printf("\n========== INITIAL STATE ==========\n");

    v1_print(store);

    printf("\n========== INITIAL GET TESTS ==========\n");

    test_get(store, "user.name");
    test_get(store, "user.address.city");
    test_get(store, "admin.name");
    test_get(store, "users.0.name");
    test_get(store, "users.1.active");
    test_get(store, "tags.1");
    test_get(store, "matrix.1.0");
    test_get(store, "project.name");
    test_get(store, "user.phone");

    printf("\n========== UPDATE TESTS ==========\n");

    v1_update(store, "user.name", "\"Akhand\"", "2");
    v1_update(store, "user.age", "23", "2");
    v1_update(store, "user.address.city", "\"Mumbai\"", "3");
    v1_update(store, "admin.role", "\"superadmin\"", "3");
    v1_update(store, "project.status", "\"production\"", "4");

    v1_update(store, "users.0.name", "\"Alice Updated\"", "5");
    v1_update(store, "tags.0", "\"c11\"", "5");
    v1_update(store, "matrix.1.0", "99", "6");

    printf("\n========== ADD TESTS ==========\n");

    v1_add(store, "user.phone", "\"9876543210\"", "7");
    v1_add(store, "user.address.pincode", "\"302001\"", "7");
    v1_add(store, "users.2.name", "\"Mira\"", "8");
    v1_add(store, "tags.3", "\"rust\"", "8");
    v1_add(store, "project.author", "\"Akki\"", "9");

    printf("\n========== DELETE TESTS ==========\n");

    v1_delete(store, "admin.name", "10");
    v1_delete(store, "tags.1", "10");
    v1_delete(store, "users.1.active", "11");
    v1_delete(store, "project.version", "11");

    printf("\n========== REPEATED UPDATE TEST ==========\n");

    v1_update(store, "user.name", "\"Akki Raj\"", "12");
    v1_update(store, "user.name", "\"Final Name\"", "13");

    printf("\n========== FINAL GET TESTS ==========\n");

    test_get(store, "user.name");
    test_get(store, "user.age");
    test_get(store, "user.phone");
    test_get(store, "admin.name");

    test_get(store, "users.0.name");
    test_get(store, "users.1.name");
    test_get(store, "users.1.active");
    test_get(store, "users.2.name");

    test_get(store, "tags.0");
    test_get(store, "tags.1");
    test_get(store, "tags.3");

    test_get(store, "matrix.1.0");
    test_get(store, "project.author");

    printf("\n========== FINAL TRIE ==========\n");

    v1_print(store);

    printf("\n========== DECODE TESTS ==========\n");

    test_decode(store, "1");
    test_decode(store, "5");
    test_decode(store, "10");
    test_decode(store, "13");

    v1_destroy(store);

    return 0;
}

#endif
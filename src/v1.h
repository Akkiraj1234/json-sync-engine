#ifndef V1_H
#define V1_H

typedef struct V1Store V1Store;

/*
 * Paths use '.' between segments: "user.address.city", "users.0.name".
 * A literal dot in a key is written "\." and a backslash "\\"
 * (double them again inside a C string). v1_decode and v1_print emit
 * paths in the same form.
 */

V1Store *v1_create(const char *json, const char *version);

int v1_add(V1Store *store, const char *path,
           const char *value, const char *version);

int v1_update(V1Store *store, const char *path,
              const char *value, const char *version);

int v1_delete(V1Store *store, const char *path,
              const char *version);

/* Valid until this path is next written, or the store is destroyed. */
const char *v1_get(const V1Store *store, const char *path);

void v1_print(const V1Store *store);

void v1_destroy(V1Store *store);

/* Flat {path: value} object; null means deleted. Caller frees. */
char *v1_decode(
    const V1Store *store,
    const char *since_version
);

#endif
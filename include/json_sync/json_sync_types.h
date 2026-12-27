#ifndef JSON_SYNC_TYPES_H
#define JSON_SYNC_TYPES_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Public handles are opaque. Their layouts remain private to the library. */
typedef struct json_sync json_sync;
typedef struct json_sync_decoder json_sync_decoder;

/* Version numbers are monotonically increasing within one synchronization history. */
typedef uint64_t json_sync_version_t;

#ifdef __cplusplus
}
#endif

#endif /* JSON_SYNC_TYPES_H */

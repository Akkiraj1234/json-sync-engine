#ifndef JSON_SYNC_H
#define JSON_SYNC_H

#include "json_sync_error.h"
#include "json_sync_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Build-system smoke-test API. This is not the synchronization API. */
const char *json_sync_version(void);

#ifdef __cplusplus
}
#endif

#endif /* JSON_SYNC_H */

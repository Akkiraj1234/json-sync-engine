#include "json_sync/json_sync.h"

#ifndef JSON_SYNC_VERSION_STRING
#define JSON_SYNC_VERSION_STRING "0.1.0"
#endif

const char *json_sync_version(void)
{
    return JSON_SYNC_VERSION_STRING;
}

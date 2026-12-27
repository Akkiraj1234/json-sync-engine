#include "json_sync/json_sync.h"
#include <yyjson.h>

#ifndef JSON_SYNC_VERSION_STRING
#error "JSON_SYNC_VERSION_STRING must be defined by the build system"
#endif

const char *json_sync_version(void)
{
    return JSON_SYNC_VERSION_STRING;
}


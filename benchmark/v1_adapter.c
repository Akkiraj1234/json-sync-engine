
#include "v1_adapter.h"

#include <stdio.h>
#include <stdlib.h>

V1Adapter *v1_adapter_create(const char *json, const char *version)
{
    (void)version;

    V1Adapter *adapter = malloc(sizeof(*adapter));
    if (!adapter)
        return NULL;

    adapter->store = v1_create(json, "1");

    if (!adapter->store) {
        fprintf(stderr, "V1 creation failed.\n");
        fprintf(stderr, "Input JSON (first 500 chars): %.500s\n", json);
        free(adapter);
        return NULL;
    }

    if (!adapter->store) {
        free(adapter);
        return NULL;
    }

    return adapter;
}

void v1_adapter_update(V1Adapter *adapter, const char *path,
                       const char *value, const char *version)
{
    if (v1_update(adapter->store, path, value, version) == 0)
        fprintf(stderr, "V1 update failed: %s\n", path);
}

void v1_adapter_add(V1Adapter *adapter, const char *path,
                    const char *value, const char *version)
{
    if (v1_add(adapter->store, path, value, version) == 0)
        fprintf(stderr, "V1 add failed: %s\n", path);
}

void v1_adapter_delete(V1Adapter *adapter, const char *path,
                       const char *version)
{
    if (v1_delete(adapter->store, path, version) == 0)
        fprintf(stderr, "V1 delete failed: %s\n", path);
}


const char *v1_adapter_get(V1Adapter *adapter, const char *path)
{
    return v1_get(adapter->store, path);
}

char *v1_adapter_decode(V1Adapter *adapter, const char *version)
{
    return v1_decode(adapter->store, version);
}

void v1_adapter_destroy(V1Adapter *adapter)
{
    if (!adapter)
        return;

    v1_destroy(adapter->store);
    free(adapter);
}

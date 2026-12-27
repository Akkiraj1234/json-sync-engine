
#ifndef V1_ADAPTER_H
#define V1_ADAPTER_H

#include "../src/v1.h"

typedef struct {
    V1Store *store;
} V1Adapter;

V1Adapter *v1_adapter_create(const char *json, const char *version);

void v1_adapter_update(
    V1Adapter *adapter,
    const char *path,
    const char *value,
    const char *version
);

void v1_adapter_add(
    V1Adapter *adapter,
    const char *path,
    const char *value,
    const char *version
);

void v1_adapter_delete(
    V1Adapter *adapter,
    const char *path,
    const char *version
);

const char *v1_adapter_get(V1Adapter *adapter, const char *path);

char *v1_adapter_decode(V1Adapter *adapter, const char *version);

void v1_adapter_destroy(V1Adapter *adapter);

#endif

#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "json_sync/json_sync.h"

int main(void)
{
    const char *version = json_sync_version();

    assert(version != NULL);
    assert(strlen(version) > 0U);

    (void)printf("json-sync-engine native smoke test: version %s\n", version);
    return 0;
}

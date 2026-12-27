#ifndef JSON_SYNC_ERROR_H
#define JSON_SYNC_ERROR_H

#ifdef __cplusplus
extern "C" {
#endif

typedef enum json_sync_error_code {
    JSON_SYNC_ERROR_NONE = 0,
    JSON_SYNC_ERROR_INVALID_ARGUMENT,
    JSON_SYNC_ERROR_OUT_OF_MEMORY,
    JSON_SYNC_ERROR_NOT_FOUND,
    JSON_SYNC_ERROR_ALREADY_EXISTS,
    JSON_SYNC_ERROR_INVALID_JSON,
    JSON_SYNC_ERROR_VERSION_MISMATCH,
    JSON_SYNC_ERROR_CORRUPTED_DATA,
    JSON_SYNC_ERROR_INTERNAL
} json_sync_error_code;

/* Draft error container; ownership and message lifetime will be specified later. */
typedef struct json_sync_error {
    json_sync_error_code code;
    const char *message;
} json_sync_error;

#ifdef __cplusplus
}
#endif

#endif /* JSON_SYNC_ERROR_H */

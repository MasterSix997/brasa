#ifndef BRASA_ERROR_DETAIL_STORAGE_H
#define BRASA_ERROR_DETAIL_STORAGE_H

#include <stdint.h>

typedef struct brasa_error_data {
    const void* domain;
    uint32_t code;
    uint32_t line;
    const char* file;
    const char* function;
    void* details;
} brasa_error_data;

/// @brief Owns an optional failure. Zero initialization means success.
/// Reset each owned failure before discarding it or unloading its creator or domain module.
/// @note Thread safety: concurrent reads are allowed. Mutation requires exclusive access.
typedef struct brasa_error {
    union {
        // Zero initialization activates this value. Copies preserve its member lifetimes.
        brasa_error_data data;
        void* opaque[5];
    };
} brasa_error;

#endif

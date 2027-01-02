#ifndef MOJO8_TYPES_H
#define MOJO8_TYPES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define MOJO8_VERSION_MAJOR 0
#define MOJO8_VERSION_MINOR 1
#define MOJO8_VERSION_PATCH 1

/*
 * Linkage of the public functions. Define MOJO8_STATIC to compile the implementation into a single
 * translation unit without exporting anything, or MOJO8_API to supply your own specifiers.
 */
#ifndef MOJO8_API
#  if defined(MOJO8_STATIC)
#    if defined(__GNUC__) || defined(__clang__)
#      define MOJO8_API __attribute__((unused)) static
#    else
#      define MOJO8_API static
#    endif
#  elif defined(_WIN32)
#    if defined(MOJO8_BUILDING_SHARED)
#      define MOJO8_API __declspec(dllexport)
#    elif defined(MOJO8_USING_SHARED)
#      define MOJO8_API __declspec(dllimport)
#    else
#      define MOJO8_API
#    endif
#  elif defined(__GNUC__) || defined(__clang__)
#    if defined(MOJO8_BUILDING_SHARED)
#      define MOJO8_API __attribute__((visibility("default")))
#    else
#      define MOJO8_API
#    endif
#  else
#    define MOJO8_API
#  endif
#endif

typedef enum mojo8_status {
    MOJO8_OK = 0,
    MOJO8_ERR_INVALID_ARG = -1,
    MOJO8_ERR_INVALID_CONFIG = -2,
    MOJO8_ERR_OUT_OF_MEMORY = -3,
    MOJO8_ERR_BUFFER_TOO_SMALL = -4,
    MOJO8_ERR_OUT_OF_RANGE = -5,
    MOJO8_ERR_INVALID_STATE = -6,       /* Serialized state is corrupted. */
    MOJO8_ERR_UNSUPPORTED_VERSION = -7, /* Serialized state has an unknown format version. */
    MOJO8_ERR_CONFIG_MISMATCH = -8      /* Serialized state belongs to a different config. */
} mojo8_status_t;

typedef void* (*mojo8_alloc_fn)(size_t size, void* user_data);
typedef void (*mojo8_free_fn)(void* ptr, void* user_data);

/*
 * Supply both callbacks or neither. Like malloc, `alloc` must return storage aligned for
 * max_align_t or NULL on failure. MOJO-8 releases each allocation with the matching `free`.
 */
typedef struct mojo8_allocator {
    mojo8_alloc_fn alloc;
    mojo8_free_fn free;
    void* user_data;
} mojo8_allocator_t;

typedef struct mojo8_context mojo8_context_t;

#ifdef __cplusplus
}
#endif

#endif /* MOJO8_TYPES_H */

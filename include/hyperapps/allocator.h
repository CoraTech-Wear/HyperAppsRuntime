#ifndef HYPERAPPS_ALLOCATOR_H
#define HYPERAPPS_ALLOCATOR_H
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef void *(*ha_alloc_fn)(void *user_data, size_t size);
typedef void (*ha_free_fn)(void *user_data, void *ptr);
typedef struct ha_allocator {
  size_t struct_size;
  void *user_data;
  ha_alloc_fn alloc;
  ha_free_fn free;
} ha_allocator_t;
#ifdef __cplusplus
}
#endif
#endif

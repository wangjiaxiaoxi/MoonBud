#include "esp_err.h"

#ifdef XZ_TEST_WSS_TRACE
#define MALLOC_CAP_INTERNAL 4u
size_t heap_caps_get_free_size(unsigned);
size_t heap_caps_get_largest_free_block(unsigned);
#endif

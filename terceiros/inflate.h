#include <stddef.h>
#include <stdint.h>

/* How many bytes came out, or -1. *used: how many went in. */
long inflate_raw(const uint8_t *src, size_t len, size_t *used, uint8_t *dst, size_t cap, size_t window);

#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
// The art is read straight from flash for every picture. The boot loader leaves flash in dual mode; this switches the
// cache to quad mode, which moves twice the data a clock. Nothing is written to the chip: `probe`, any data in flash, is
// read again and compared, and if one bit differs (a chip that has quad mode locked) dual mode comes back.
// Returns whether quad mode is on. Call once, early, before other tasks run.
bool fast_flash(const void *probe);
// While one line of the cache is read, the next one is already fetched: good for art, which is read from front to back.
void read_ahead(const void *start, size_t size);

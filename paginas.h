/* Where a place of the game's is in the console's physical memory. From firmware 8.40 on the kernel lets mdbg read a game but
   not write to it; ps5debug-NG, MemDBG and AniketosHEN write as this does. A wrong step here restarts the console, so nothing
   is taken for granted, and testes/menu_teste.c walks made-up tables. Whoever includes this has
   `bool kernel_get(uint64_t at, void *to, size_t len)`. SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum { PRESENT = 1, WRITABLE = 2, USERS = 4, LARGE = 0x80 };
#define GUARDED     (1ul << 58)            /* 14.00 on: touching it this way restarts the console */
#define FRAME_BITS  0x000ffffffffff000ul
#define MOST_MEMORY 0x1000000000ul

/* A process's vmspace has, side by side, where the kernel sees its top table and where that is in physical memory: the
   difference is where the kernel sees all of the memory. False when the two can't be those. */
static bool
tables(uint64_t seen, uint64_t root, uint64_t *all) {
  *all = seen - root;
  return root && !(root & 0xfff) && root < MOST_MEMORY && seen >> 47 == 0x1ffff && *all >> 47 == 0x1ffff && !(*all & 0xffffffff);
}

/* 0 when it isn't there, or isn't for the process itself to write: such a page may be shared with the rest of the system.
   `entry`: the last one looked at, for the log. */
static uint64_t
physical(uint64_t all, uint64_t root, uint64_t at, size_t len, uint64_t *entry) {
  uint64_t table = root, e = 0;
  *entry = 0;
  if(at >> 47 || (at & 0xfff) + len > 0x1000) return 0;
  for(int shift = 39; shift >= 12; shift -= 9) {
    if(!table || table >= MOST_MEMORY || !kernel_get(all + table + (at >> shift & 511) * 8, &e, sizeof(e))) return 0;
    *entry = e;
    if(!(e & PRESENT)) return 0;
    table = e & FRAME_BITS;
    if(shift == 39 || (shift > 12 && !(e & LARGE))) continue;
    uint64_t within = (1ul << shift) - 1, place = (table & ~within) + (at & within);
    return e & WRITABLE && e & USERS && !(e & GUARDED) && place + len <= MOST_MEMORY ? place : 0;
  }
  return 0;
}

/* Which of the console's processes is the game: what doesn't touch the console, so that testes/menu_teste.c can check it.
   SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdbool.h>
#include <stddef.h>
#include <string.h>

/* The ID (PPSA01234, CUSA01234) somewhere in what the console says of a process: its place there is not the same in every version. */
static bool
title_in(const void *info, size_t len, char out[10]) {
  const char *p = info;
  *out = 0;
  for(size_t i = 0; i + 9 <= len; i++) {
    size_t n = 0;
    while(n < 9 && (n < 4 ? p[i + n] >= 'A' && p[i + n] <= 'Z' : p[i + n] >= '0' && p[i + n] <= '9')) n++;
    if(n < 9) continue;
    memcpy(out, p + i, 9);
    out[9] = 0;
    return true;
  }
  return false;
}

/* How much it looks like the game, 0 when it can't be: the app in front counts most, then the name games' programs have, then
   an ID. No one of them is needed, as the console may not say; the system's own apps never are, nor ours (PPSA97242 to 97244). */
static int
rating(bool front, bool eboot, const char *title) {
  return !strncmp(title, "NPXS", 4) || !strncmp(title, "PPSA9724", 8) ? 0 : 4 * front + 2 * eboot + (*title != 0);
}

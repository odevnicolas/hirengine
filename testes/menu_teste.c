/* menu.h alone: any button at any time, with any answer of the service, and what is drawn stays within bounds.
   SPDX-License-Identifier: GPL-3.0-or-later */
#include "../menu.h"
#include "../escolher.h"
#include <assert.h>

/* Made-up physical memory, for paginas.h. */
#define ALL 0xffff800000000000ul
static uint64_t memory[0x6000 / 8];
static bool
kernel_get(uint64_t at, void *to, size_t len) {
  assert(at >= ALL && at - ALL + len <= sizeof(memory));   /* looking anywhere else could restart the console */
  memcpy(to, (char *)memory + (at - ALL), len);
  return true;
}
#include "../paginas.h"

static void
pages(void) {
  uint64_t all, e, at = 3ul << 39 | 5ul << 30 | 7ul << 21 | 9ul << 12 | 0x120;
  assert(tables(ALL + 0x1000, 0x1000, &all) && all == ALL && !tables(ALL + 0x1000, 0, &all) && !tables(ALL + 0x1008, 0x1008, &all) && !tables(0x7000, 0x1000, &all));
  memory[0x1000 / 8 + 3] = 0x2000 | 7;
  memory[0x2000 / 8 + 5] = 0x3000 | 7;
  memory[0x3000 / 8 + 7] = 0x4000 | 7;
  uint64_t *last = &memory[0x4000 / 8 + 9];
  *last = 0x80000000123450e7ul;   /* bit 7 is not "large" down here */
  assert(physical(ALL, 0x1000, at, 8, &e) == 0x12345120 && e == *last);
  assert(!physical(ALL, 0x1000, at + 0xedc, 8, &e) && !physical(ALL, 0x1000, at + 0x1000, 8, &e) && !physical(ALL, 0x1000, at + (1ul << 39), 8, &e) && !physical(ALL, 0x1000, at | 1ul << 63, 8, &e));
  *last = 0x12345065;                assert(!physical(ALL, 0x1000, at, 8, &e));   /* to be read only */
  *last = 0x12345063;                assert(!physical(ALL, 0x1000, at, 8, &e));   /* the kernel's */
  *last = 0x12345067 | GUARDED;      assert(!physical(ALL, 0x1000, at, 8, &e));
  *last = 0x1012345067;              assert(!physical(ALL, 0x1000, at, 8, &e));   /* past the end of the memory */
  memory[0x3000 / 8 + 7] = 0x401000e7; assert(physical(ALL, 0x1000, at, 8, &e) == 0x40000000 + (at & 0x1fffff));
  memory[0x2000 / 8 + 5] = 0x800000e7; assert(physical(ALL, 0x1000, at, 8, &e) == 0x80000000 + (at & 0x3fffffff));
  memory[0x2000 / 8 + 5] = 0x2000000000 | 7; assert(!physical(ALL, 0x1000, at, 8, &e));
}

int
main(void) {
  static menu_t m;
  static page_t page;
  static const uint32_t buttons[] = {UP, DOWN, DOWN, DOWN, LEFT, RIGHT, CROSS, CROSS, CROSS, CIRCLE, SQUARE, TRIANGLE, OPTIONS};
  static char text[40000];
  int asks = 0, seen = 0, most = 0;
  m.type = -1;
  pages();
  char title[10], info[64] = {0};
  assert(!title_in(info, sizeof(info), title) && !*title);
  memcpy(info + 55, "PPSA01234", 9);
  assert(title_in(info, sizeof(info), title) && !strcmp(title, "PPSA01234") && !title_in(info, 63, title));
  assert(rating(true, true, "PPSA01234") > rating(true, false, "PPSA01234") && rating(true, false, "") > rating(false, true, "CUSA01234"));
  assert(rating(false, true, "CUSA01234") > rating(false, true, "") && rating(false, true, "") && !rating(true, true, "NPXS40000") && !rating(true, true, "PPSA97244") && !rating(false, false, ""));
  srand(3);
  for(int i = 0; i < 400000; i++) {
    if(rand() % 12 == 0) {
      int n = 0, hits = rand() % 3 ? rand() % 6 : rand() % 101, cheats = rand() % 3 ? rand() % 4 : rand() % 65, pid = rand() % 40 ? 5 : rand() % 3;
      n += sprintf(text + n, "J\t%d\t1\t%s\nB\t%d\t%d\t%d\t%d\t%d\n", pid, rand() % 2 ? "Um jogo" : "", rand() % 6 == 0, rand() % 101, rand() % 3, hits ? hits : rand() % 9999999, rand() % 2);
      if(rand() % 9 == 0) n += sprintf(text + n, "E\t%0300d\nA\tção\n?\n\n\t\t\n", 7);
      for(int k = 0; k < hits; k++) n += sprintf(text + n, "R\t%d\t%x\t%d\t%d\t%d\n", rand() % 8 - 1, rand(), rand(), rand(), rand() % 2);
      for(int k = 0; k < cheats; k++) n += sprintf(text + n, "C\t%d\t1\t%d\t%d\t%d\t-\t%x\t%s %d\n", rand() % 6, rand() % 2, rand() % 2, rand() % 999, rand(), cheat_names[k % CHEAT_NAMES], k);
      menu_read(&m, text);
    }
    menu_press(&m, buttons[rand() % (sizeof(buttons) / sizeof(*buttons))]);
    m.plain = i & 1024;
    menu_draw(&m, &page);
    seen |= 1 << m.screen;
    if(page.n > most) most = page.n;
    assert(page.n < MOST_BOXES && page.n > 12 && strlen(m.draft) < 25);
    for(int b = 0; b < page.n; b++) {
      const box_t *x = &page.box[b];
      assert(x->w > 0 && x->h > 0 && x->icon < ICONS);
      assert((x->x >= MX && x->x + x->w <= MX + MW && x->y >= MY && x->y + x->h <= HELP_Y) || (x->x > MX + MW && x->x + x->w <= RIGHT_EDGE && x->y >= HELP_Y && x->y + x->h <= HELP_Y + 52));
      assert(x->back || (x->icon && !m.plain) || x->size == SMALL || x->size == TEXT || x->size == BIG);
    }
    if(*m.ask) {
      char what[16];
      asks++;
      assert(sscanf(m.ask, "%15s", what) == 1 && !strchr(m.ask, '\n'));
      *m.ask = 0;
    }
    if(m.close) menu_opened(&m);
  }
  assert(asks > 1000 && seen == (1 << SCREENS) - 1);
  printf("menu alone: ok, %d boxes at most\n", most);
}

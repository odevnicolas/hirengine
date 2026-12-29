/* The menu over the game, laid out as GTA's mod menus: what it shows and what each button does. Nothing of the console in
   here: modulo.c brings the buttons, draws the boxes and takes what is asked to cheats.c, whose answers (tell_state) are read
   here. SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "icones.h"

/* The DualSense's buttons, as libScePad has them. */
enum { L3 = 2, R3 = 4, OPTIONS = 8, UP = 0x10, RIGHT = 0x20, DOWN = 0x40, LEFT = 0x80, TRIANGLE = 0x1000, CIRCLE = 0x2000, CROSS = 0x4000, SQUARE = 0x8000 };

#define X(name) I_##name,
enum { NO_ICON, ICONS_LIST(X) ICONS };
#undef X

/* ---- what the service said ---- */

enum { HITS_SHOWN = 100, CHEATS = 64, TYPES = 6 };
typedef struct { int type, fixed; unsigned long long at; char now[32], before[32]; } found_t;
typedef struct { int type, fixed, live, on; unsigned long long at; char text[32], now[32], name[64]; } kept_t;

enum { HOME, SEARCH, FOUND, LIST, CHEAT, NAMES, DIGITS, SCREENS };

typedef struct {
  int pid, readable, running, percent, steps, can_undo;
  long found;
  char game[128], said[200], error[200];   /* error: goes away with the next button */
  found_t hits[HITS_SHOWN];
  kept_t cheats[CHEATS];
  int hit_count, cheat_count;

  int screen, from[SCREENS];    /* what is open, and where each goes back to */
  int row[SCREENS], first;      /* the cursor of each; the row at the top of the open one */
  int cheat;                    /* the one open in CHEAT, NAMES and DIGITS */
  int key;                      /* the cursor on the number pad, by threes */
  int how, type;                /* as the service has them; type -1: any */
  bool for_cheat;               /* the number being typed is for `cheat`, not the value to look for */
  char value[32], draft[32];    /* the value to look for, the one being typed */
  bool fresh;                   /* the next digit takes the place of all of `draft` */
  bool close, lost, plain;      /* lost: the service doesn't answer; plain: there are no pictures */
  char ask[200];                /* a line for the service, taken by modulo.c */
} menu_t;

static const char *const type_names[TYPES] = {"Byte", "2 Bytes", "4 Bytes", "8 Bytes", "Float", "Double"};
static const char *const hows[] = {"Valor exato", "Aumentou", "Diminuiu", "Mudou", "Não mudou"};
static const char *const cheat_names[] = {"Dinheiro", "Vida", "Munição", "Energia", "Experiência", "Pontos", "Itens", "Tempo", "Outro"};
static const int cheat_icons[] = {I_dinheiro, I_vida, I_municao, I_energia, I_experiencia, I_pontos, I_itens, I_tempo, I_outro};
enum { HOWS = sizeof(hows) / sizeof(*hows), CHEAT_NAMES = sizeof(cheat_names) / sizeof(*cheat_names) };

/* Up to the next tab, which is stepped over. */
static void
field(const char **p, char *out, size_t cap) {
  size_t n = strcspn(*p, "\t"), part = n < cap ? n : cap - 1;
  memcpy(out, *p, part);
  while(part && n >= cap && ((unsigned char)out[part - 1] & 0xc0) == 0x80) part--;   /* (not in the middle of a letter) */
  out[part] = 0;
  *p += n + ((*p)[n] == '\t');
}

static long
whole(const char **p) {
  char text[24];
  field(p, text, sizeof(text));
  return strtol(text, NULL, 10);
}

static unsigned long long
address(const char **p) {
  char text[24];
  field(p, text, sizeof(text));
  return strtoull(text, NULL, 16);
}

static void
open_screen(menu_t *m, int screen) {
  m->from[screen] = m->screen;
  if(screen != LIST) m->row[screen] = 0;
  m->screen = screen;
}

static void go_back(menu_t *m) { m->screen = m->from[m->screen]; }

static void
menu_read(menu_t *m, const char *text) {
  char line[600];
  int steps = m->steps, was_running = m->running, pid = m->pid, cheats = m->cheat_count;
  m->hit_count = m->cheat_count = 0;
  *m->said = 0;
  m->lost = false;
  while(*text) {
    size_t n = strcspn(text, "\n"), part = n < sizeof(line) ? n : sizeof(line) - 1;
    memcpy(line, text, part);
    line[part] = 0;
    text += n + (text[n] == '\n');
    const char *p = line[0] && line[1] ? line + 2 : "";
    if(*line == 'J') {
      m->pid = (int)whole(&p);
      m->readable = (int)whole(&p);
      field(&p, m->game, sizeof(m->game));
    } else if(*line == 'B') {
      m->running = (int)whole(&p);
      m->percent = (int)whole(&p);
      m->steps = (int)whole(&p);
      m->found = whole(&p);
      m->can_undo = (int)whole(&p);
    } else if(*line == 'A') field(&p, m->said, sizeof(m->said));
    else if(*line == 'E') field(&p, m->error, sizeof(m->error));
    else if(*line == 'R' && m->hit_count < HITS_SHOWN) {
      found_t *h = &m->hits[m->hit_count];
      h->type = (int)whole(&p);
      h->at = address(&p);
      field(&p, h->now, sizeof(h->now));
      field(&p, h->before, sizeof(h->before));
      h->fixed = (int)whole(&p);
      m->hit_count += h->type >= 0 && h->type < TYPES;
    } else if(*line == 'C' && m->cheat_count < CHEATS) {
      kept_t *c = &m->cheats[m->cheat_count];
      c->type = (int)whole(&p);
      c->fixed = (int)whole(&p);
      c->live = (int)whole(&p);
      c->on = (int)whole(&p);
      field(&p, c->text, sizeof(c->text));
      field(&p, c->now, sizeof(c->now));
      c->at = address(&p);
      field(&p, c->name, sizeof(c->name));
      m->cheat_count += c->type >= 0 && c->type < TYPES;
    }
  }
  if(!m->steps) m->how = 0;
  if(m->pid != pid) {   /* another game: nothing being done still means anything */
    m->screen = HOME;
    memset(m->row, 0, sizeof(m->row));
    *m->value = 0;
  } else if((m->running != was_running || m->steps != steps) && (m->screen == SEARCH || m->screen == FOUND || (m->screen == DIGITS && !m->for_cheat))) {
    /* Where one goes next: few left, to them; else to the value, or to the search when it needs none. */
    m->screen = SEARCH;
    m->from[SEARCH] = HOME;
    m->row[SEARCH] = m->running || !m->steps ? 0 : m->how ? 2 : 1;
    if(!m->running && m->steps > steps && m->found && m->found <= 5) open_screen(m, FOUND);
  } else if(m->cheat_count > cheats && m->screen == FOUND) {   /* the one just put there: to be named, changed and turned on */
    m->cheat = m->row[LIST] = m->cheat_count - 1;
    open_screen(m, CHEAT);
  } else if(m->cheat_count < cheats && (m->screen == CHEAT || m->screen == NAMES || (m->screen == DIGITS && m->for_cheat))) {
    m->screen = LIST;   /* deleted, or put in the place of a lost one: no longer the same number */
    m->from[LIST] = HOME;
  }
  if(m->cheat >= m->cheat_count) m->cheat = m->cheat_count ? m->cheat_count - 1 : 0;
}

/* ---- the rows of each screen ---- */

enum { NOTHING, TO_SEARCH, TO_FOUND, TO_LIST, HOW, VALUE, TYPE, START, UNDO, CLEAR, STOP, A_HIT, A_CHEAT, ACTIVE, CHANGE, TO_NAMES, DELETE, A_NAME };
enum { NO_MARK, OPENS, CHOICE, UNTICKED, TICKED };
typedef struct {
  int act, icon, mark;
  bool off;                /* can't be used now */
  char label[80], value[96];
  uint32_t ink, value_ink;
} item_t;

static int
rows_of(const menu_t *m, const int **acts) {
  static const int home[] = {TO_SEARCH, TO_FOUND, TO_LIST}, first[] = {VALUE, TYPE, START}, next[] = {HOW, VALUE, START, TO_FOUND, UNDO, CLEAR}, stop[] = {STOP},
                   cheat[] = {ACTIVE, CHANGE, TO_NAMES, DELETE}, hit[] = {A_HIT}, kept[] = {A_CHEAT}, name[] = {A_NAME};
#define ROWS(list) (*acts = list, (int)(sizeof(list) / sizeof(*list)))
  switch(m->screen) {
    case HOME: return ROWS(home);
    case SEARCH: return m->running ? ROWS(stop) : m->steps ? ROWS(next) : ROWS(first);
    case CHEAT: return ROWS(cheat);
    case FOUND: return *acts = hit, m->hit_count;
    case LIST: return *acts = kept, m->cheat_count;
    case NAMES: return *acts = name, CHEAT_NAMES;
  }
#undef ROWS
  return 0;
}

/* The cursor brought within what there is. */
static int
settle(menu_t *m) {
  const int *acts;
  int n = rows_of(m, &acts), *row = &m->row[m->screen];
  if(*row >= n) *row = n - 1;
  if(*row < 0) *row = 0;
  return n;
}

static int
icon_of(const char *name) {
  for(int i = 0; i < CHEAT_NAMES; i++) if(!strncmp(name, cheat_names[i], strlen(cheat_names[i]))) return cheat_icons[i];
  return I_outro;
}

/* 1234567 as 1.234.567 */
static const char *
dotted(long n, char out[32]) {
  char plain[24];
  int len = snprintf(plain, sizeof(plain), "%ld", n), o = 0;
  for(int i = 0; i < len; i++) {
    if(i && (len - i) % 3 == 0) out[o++] = '.';
    out[o++] = plain[i];
  }
  out[o] = 0;
  return out;
}

#define WHITE 0xffffffffu
#define SOFT  0xb4bcc8ffu
#define DIM   0x6f7884ffu
#define GREEN 0x63e08bffu
#define RED   0xff7a6bffu

static item_t
item_at(const menu_t *m, int row) {
  const int *acts;
  int n = rows_of(m, &acts);
  item_t it = {.act = row >= n ? NOTHING : m->screen == FOUND || m->screen == LIST || m->screen == NAMES ? *acts : acts[row], .ink = WHITE, .value_ink = WHITE};
  char number[32];
#define SET(field, ...) snprintf(it.field, sizeof(it.field), __VA_ARGS__)
#define ROW(picture, sign, text) (it.icon = picture, it.mark = sign, SET(label, "%s", text))
  switch(it.act) {
    case TO_SEARCH:
      ROW(I_buscar, OPENS, "Buscar valor");
      if(m->running) SET(value, "%d%%", m->percent);
      break;
    case TO_FOUND:
      ROW(I_achados, OPENS, "Resultados");
      if(m->steps) SET(value, "%s", dotted(m->found, number));
      it.off = !m->hit_count;
      break;
    case TO_LIST:
      ROW(I_cheats, OPENS, "Meus cheats");
      SET(value, "%d", m->cheat_count);
      break;
    case HOW:
      ROW(I_filtrar, CHOICE, "Tipo de busca");
      SET(value, "%s", hows[m->how]);
      break;
    case VALUE:
      ROW(I_teclado, NO_MARK, "Valor");
      it.off = m->how != 0;
      SET(value, "%s", m->how ? "não precisa" : *m->value ? m->value : "digitar");
      break;
    case TYPE:
      ROW(I_tipo, CHOICE, "Tipo de valor");
      SET(value, "%s", m->type < 0 ? "Automático" : type_names[m->type]);
      break;
    case START:
      ROW(I_buscar, NO_MARK, m->steps ? "Próxima busca" : "Buscar");
      it.off = m->steps && !m->found;
      break;
    case UNDO:
      ROW(I_desfazer, NO_MARK, "Desfazer busca");
      it.off = !m->can_undo;
      break;
    case CLEAR: ROW(I_limpar, NO_MARK, "Nova busca"); break;
    case STOP:
      ROW(I_parar, NO_MARK, "Parar busca");
      SET(value, "%d%%", m->percent);
      break;
    case A_HIT: {
      const found_t *h = &m->hits[row];
      it.ink = h->fixed ? GREEN : WHITE;
      SET(label, "%llX", h->at);
      if(strcmp(h->now, h->before)) {
        it.value_ink = RED;
        SET(value, "%s  (era %s)", h->now, h->before);
      } else SET(value, "%s", h->now);
      break;
    }
    case A_CHEAT: {
      const kept_t *c = &m->cheats[row];
      ROW(icon_of(c->name), c->on ? TICKED : UNTICKED, c->name);
      it.off = !c->live;
      SET(value, "%s", c->live ? c->now : "procurar de novo");
      break;
    }
    case ACTIVE:
      ROW(I_ligar, m->cheats[m->cheat].on ? TICKED : UNTICKED, "Ativo");
      it.off = !m->cheats[m->cheat].live;
      break;
    case CHANGE: {
      const kept_t *c = &m->cheats[m->cheat];
      ROW(I_lapis, NO_MARK, "Mudar valor");
      it.off = !c->live;
      if(c->live && !c->on && strcmp(c->text, "-") && strcmp(c->text, c->now)) SET(value, "%s  (ativo: %s)", c->now, c->text);
      else SET(value, "%s", c->live ? c->now : "-");
      break;
    }
    case TO_NAMES: ROW(I_etiqueta, OPENS, "Mudar nome"); break;
    case DELETE: ROW(I_lixeira, NO_MARK, "Excluir"); break;
    case A_NAME: ROW(cheat_icons[row], NO_MARK, cheat_names[row]); break;
  }
#undef ROW
#undef SET
  return it;
}

/* ---- the buttons ---- */

static void
type_number(menu_t *m, bool for_cheat, const char *start) {
  m->for_cheat = for_cheat;
  open_screen(m, DIGITS);
  m->key = 4;   /* the 5, in the middle */
  m->fresh = true;
  snprintf(m->draft, sizeof(m->draft), "%s", strcmp(start, "-") ? start : "");
  for(char *p = m->draft; *p; p++) if(*p == '.') *p = ',';
  if(strpbrk(m->draft, "eEnN")) *m->draft = 0;   /* (1e+20, nan: not typed with these keys) */
}

static void
number_done(menu_t *m) {
  if(!strpbrk(m->draft, "0123456789")) {
    snprintf(m->error, sizeof(m->error), "Digite um número.");
    return;
  }
  go_back(m);
  if(m->for_cheat) snprintf(m->ask, sizeof(m->ask), "valor %d %s", m->cheat, m->draft);
  else {
    snprintf(m->value, sizeof(m->value), "%s", m->draft);
    m->row[SEARCH] = 2;   /* what comes next: START */
  }
}

static const char *const keys[] = {"1", "2", "3", "4", "5", "6", "7", "8", "9", "-", "0", ",", "Apagar", "OK", "OK"};

static void
press_key(menu_t *m, int key) {
  size_t n = strlen(m->draft);
  char c = *keys[key];
  if(key >= 13) number_done(m);
  else if(key == 12) m->draft[m->fresh || !n ? 0 : n - 1] = 0;
  else if(c == '-' && !m->fresh && *m->draft == '-') memmove(m->draft, m->draft + 1, n);
  else {
    if(m->fresh) n = *m->draft = 0;
    if(n >= 20 || (c == ',' && strchr(m->draft, ','))) return;
    if(c == '-') {
      memmove(m->draft + 1, m->draft, n + 1);
      *m->draft = '-';
    } else memcpy(m->draft + n, (char[2]){c, 0}, 2);
  }
  if(key < 13) m->fresh = false;
}

static void
press_digits(menu_t *m, uint32_t button) {
  int row = m->key / 3, column = m->key % 3;
  if(button == UP) row = (row + 4) % 5;
  if(button == DOWN) row = (row + 1) % 5;
  if(button == LEFT) column = row == 4 && column ? 0 : (column + 2) % 3;
  if(button == RIGHT) column = row == 4 && column ? 0 : (column + 1) % 3;
  m->key = row * 3 + column;
  if(button == CROSS) press_key(m, m->key);
  if(button == SQUARE) press_key(m, 12);
  if(button == OPTIONS) number_done(m);
  if(button == CIRCLE) go_back(m);
}

static void
start_search(menu_t *m) {
  if(!m->how && !*m->value) type_number(m, false, "");
  else if(!m->steps) snprintf(m->ask, sizeof(m->ask), "buscar %d %s", m->type, m->value);
  else if(!m->found) snprintf(m->error, sizeof(m->error), "Não sobrou nenhum valor. Desfaça a busca ou comece uma nova.");
  else snprintf(m->ask, sizeof(m->ask), "filtrar %d %s", m->how, m->value);
}

static void
menu_press(menu_t *m, uint32_t button) {
  int n = settle(m), *row = &m->row[m->screen];
  *m->error = 0;
  if(m->screen == DIGITS) {
    press_digits(m, button);
    return;
  }
  if(button == CIRCLE) {
    if(m->screen == HOME) m->close = true;
    else go_back(m);
    return;
  }
  if(!m->pid || m->lost || !n) return;
  item_t it = item_at(m, *row);
  int step = button == RIGHT || button == CROSS ? 1 : -1;
  if(button == UP) *row = (*row + n - 1) % n;
  if(button == DOWN) *row = (*row + 1) % n;
  if((button == LEFT || button == RIGHT) && (m->screen == FOUND || m->screen == LIST)) {   /* a page at a time */
    *row += step * 10;
    settle(m);
  }
  if(button == OPTIONS && m->screen == SEARCH && !m->running) start_search(m);
  if(it.mark == CHOICE && (button == LEFT || button == RIGHT || button == CROSS)) {
    if(it.act == HOW) m->how = (m->how + HOWS + step) % HOWS;
    else m->type = (m->type + 1 + TYPES + 1 + step) % (TYPES + 1) - 1;
    return;
  }
  if(m->screen == LIST && (button == SQUARE || button == TRIANGLE)) {
    m->cheat = *row;
    if(button == TRIANGLE) open_screen(m, CHEAT);
    else if(!it.off) type_number(m, true, m->cheats[*row].now);
  }
  if(button != CROSS) return;
  if(it.act == A_CHEAT || it.act == ACTIVE) {   /* (a lost one too: the service says why it can't be) */
    int i = it.act == ACTIVE ? m->cheat : *row;
    snprintf(m->ask, sizeof(m->ask), m->cheats[i].on ? "desligar %d" : "ligar %d", i);
  } else if(!it.off) switch(it.act) {
    case TO_SEARCH: open_screen(m, SEARCH); break;
    case TO_FOUND: open_screen(m, FOUND); break;
    case TO_LIST: open_screen(m, LIST); break;
    case VALUE: type_number(m, false, m->value); break;
    case START: start_search(m); break;
    case UNDO: snprintf(m->ask, sizeof(m->ask), "voltar"); break;
    case CLEAR: snprintf(m->ask, sizeof(m->ask), "limpar"); break;
    case STOP: snprintf(m->ask, sizeof(m->ask), "parar"); break;
    case A_HIT: snprintf(m->ask, sizeof(m->ask), "adicionar %llx %d", m->hits[*row].at, m->hits[*row].type); break;
    case CHANGE: type_number(m, true, m->cheats[m->cheat].now); break;
    case TO_NAMES: open_screen(m, NAMES); break;
    case DELETE: snprintf(m->ask, sizeof(m->ask), "apagar %d", m->cheat); break;
    case A_NAME:
      snprintf(m->ask, sizeof(m->ask), "nome %d %s", m->cheat, cheat_names[*row]);
      go_back(m);
      break;
  }
}

/* The menu comes up again: where it was, but for a number half typed. */
static void
menu_opened(menu_t *m) {
  m->close = false;
  *m->error = 0;
  if(m->screen == DIGITS) go_back(m);
}

/* ---- what is drawn, on a screen of 1920 by 1080 ---- */

typedef struct {
  int x, y, w, h, size, align;   /* size: of the letters, four different ones at most (set_font); align: 0 left, 1 centre, 2 right */
  int icon;                      /* instead of a colour or a text */
  uint32_t back, ink;            /* red, green, blue, how solid; back 0: a text, or a picture seen through `ink` */
  char text[200];
} box_t;
enum { MOST_BOXES = 140 };
typedef struct { box_t box[MOST_BOXES]; int n; } page_t;

enum { MX = 64, MY = 52, MW = 680, BANNER = MW / 4, TITLE = 46, LINE = 50, LINES = 10, FOOT = 46, PAD = 18, SMALL = 20, TEXT = 24, BIG = 32,
       RIGHT_EDGE = 1920 - 64, HELP_Y = 1080 - 52 - 52 };
#define BLACK  0x000000f2u
#define SHADE  0x080b10d2u
#define ACCENT 0x0099ffffu

static box_t *
new_box(page_t *p, int x, int y, int w, int h) {
  static box_t none;
  box_t *b = p->n < MOST_BOXES ? &p->box[p->n++] : &none;
  *b = (box_t){.x = x, .y = y, .w = w, .h = h};
  return b;
}

static void fill(page_t *p, int x, int y, int w, int h, uint32_t colour) { new_box(p, x, y, w, h)->back = colour; }

__attribute__((format(printf, 9, 10))) static void
write_in(page_t *p, int x, int y, int w, int h, int size, int align, uint32_t ink, const char *format, ...) {
  box_t *b = new_box(p, x, y, w, h);
  va_list ap;
  b->size = size;
  b->align = align;
  b->ink = ink;
  va_start(ap, format);
  vsnprintf(b->text, sizeof(b->text), format, ap);
  va_end(ap);
}

/* A picture in the middle of a height; `otherwise`: what is written in its place when there are no pictures. */
static void
picture(const menu_t *m, page_t *p, int x, int y, int h, int size, int icon, uint32_t ink, const char *otherwise) {
  if(!m->plain) {
    box_t *b = new_box(p, x, y + (h - size) / 2, size, size);
    b->icon = icon;
    b->ink = ink;
  } else if(otherwise) write_in(p, x - 6, y, size + 12, h, TEXT, 1, ink, "%s", otherwise);
}

static int
letters_of(const char *text) {
  int n = 0;
  for(; *text; text++) n += ((unsigned char)*text & 0xc0) != 0x80;
  return n;
}

/* As GTA has its titles; the letters with accents that Portuguese has go by the same step. */
static void
in_capitals(char *text) {
  for(unsigned char *p = (unsigned char *)text; *p; p++) {
    if(*p >= 'a' && *p <= 'z') *p -= 32;
    else if(*p == 0xc3 && p[1] >= 0xa0 && p[1] <= 0xbe) *++p -= 32;
  }
}

/* A long text on lines of its own: at most `lines` of about `most` letters. */
static int
paragraph(page_t *p, int x, int y, int w, int most, int lines, uint32_t ink, const char *text) {
  while(*text && lines--) {
    size_t n = strlen(text), cut = 0, letters = 0, i = 0;
    for(; i < n && letters <= (size_t)most; i++) {
      if(text[i] == ' ') cut = i;
      letters += ((unsigned char)text[i] & 0xc0) != 0x80;
    }
    if(i == n && letters <= (size_t)most) cut = n;
    if(!cut || !lines) cut = n;
    write_in(p, x, y, w, 28, SMALL, 0, ink, "%.*s", (int)cut, text);
    text += cut + (text[cut] == ' ');
    y += 28;
  }
  return y;
}

/* A row; `y` is its top. */
static void
draw_row(const menu_t *m, page_t *p, int y, const item_t *it, bool here) {
  uint32_t ink = it->off ? (here ? 0xffffffa0u : DIM) : here ? WHITE : it->ink, value_ink = it->off || here ? ink : it->act == A_HIT ? it->value_ink : SOFT;
  int x = MX + PAD, right = MX + MW - PAD;
  if(here) fill(p, MX, y, MW, LINE, ACCENT);
  if(it->icon && !m->plain) {
    picture(m, p, x, y, LINE, 28, it->icon, ink, NULL);
    x += 44;
  }
  if(it->mark == TICKED || it->mark == UNTICKED) {
    right -= 28;
    fill(p, right, y + 11, 28, 28, ink);
    fill(p, right + 3, y + 14, 22, 22, it->mark == TICKED ? (here ? 0x003a63ffu : ACCENT) : here ? ACCENT : 0x10141aff);
    if(it->mark == TICKED) picture(m, p, right + 4, y, LINE, 20, I_certo, WHITE, "x");
    right -= 14;
  } else if(it->mark == OPENS) {
    right -= 18;
    write_in(p, right, y, 18, LINE, TEXT, 2, ink, "»");
    right -= 12;
  }
  int wide = letters_of(it->label) * 15 + 12;   /* what the label needs, more or less: the value has the rest */
  write_in(p, x, y, wide < right - x ? wide : right - x, LINE, TEXT, 0, ink, "%s", it->label);
  if(*it->value && x + wide < right) write_in(p, x + wide, y, right - x - wide, LINE, TEXT, 2, value_ink, it->mark == CHOICE && here ? "<  %s  >" : "%s", it->value);
}

static void
draw_digits(const menu_t *m, page_t *p, int y) {
  int gap = 8, wide = (MW - 2 * PAD - 2 * gap) / 3;
  fill(p, MX + PAD, y + 12, MW - 2 * PAD, 62, 0x000000ff);
  fill(p, MX + PAD, y + 72, MW - 2 * PAD, 3, ACCENT);
  if(m->fresh && *m->draft) fill(p, MX + PAD + 8, y + 20, MW - 2 * PAD - 16, 44, 0x0099ff60);   /* selected: the first key takes its place */
  write_in(p, MX + PAD + 16, y + 12, MW - 2 * PAD - 32, 60, BIG, 2, WHITE, "%s", m->draft);
  for(int i = 0; i < 14; i++) {
    int x = MX + PAD + i % 3 * (wide + gap), ky = y + 88 + i / 3 * (60 + gap), w = i == 13 ? 2 * wide + gap : wide;
    fill(p, x, ky, w, 60, i == m->key || (i == 13 && m->key == 14) ? ACCENT : 0x1c232dffu);
    if(i == 12 && !m->plain) picture(m, p, x + w / 2 - 17, ky, 60, 34, I_apagar, WHITE, NULL);
    else write_in(p, x, ky, w, 60, i == 12 ? TEXT : BIG, 1, WHITE, "%s", keys[i]);
  }
}

/* What to do now, or what went wrong: true for that. */
static bool
say_what(const menu_t *m, char *text, size_t cap) {
  item_t it = item_at(m, m->row[m->screen]);
  const char *say = "";
  char number[32];
  if(m->lost) say = "O hirEngine não responde. Abra o app dele em Mídia para ligar de novo.";
  else if(*m->error || *m->said) say = *m->error ? m->error : m->said;
  else if(m->pid && !m->readable) say = "O PS5 não deixou ler a memória deste jogo.";
  if(*say) {
    snprintf(text, cap, "%s", say);
    return true;
  }
  if(!m->pid) say = "Procurando o jogo aberto… Se ele não aparecer em 10 segundos, veja /user/data/hirengine/log.txt";
  else if(m->running) say = "Procurando… Pode voltar ao jogo enquanto isso.";
  else if(m->screen == DIGITS) say = m->for_cheat ? "O valor que você quer no jogo." : m->steps ? "O valor de agora, como aparece no jogo." : "O número que aparece no jogo, como dinheiro ou munição.";
  else if(m->screen == SEARCH && m->steps && !m->found) say = "Nenhum valor encontrado. Desfaça a busca ou comece uma nova.";
  else if(m->screen == SEARCH && m->steps && it.act != HOW && it.act != UNDO && it.act != CLEAR) {
    snprintf(text, cap, m->found > 5 ? "%s valores. Faça o número mudar no jogo, digite o novo e escolha Próxima busca." : "Só %s! Abra Resultados e escolha um para mudar.", dotted(m->found, number));
    return false;
  } else switch(it.act) {
    case NOTHING: say = m->screen == LIST ? "Nenhum cheat ainda. Busque um valor e escolha um resultado." : "Nenhum resultado."; break;
    case TO_SEARCH: say = "Ache dinheiro, vida, munição ou qualquer número do jogo."; break;
    case TO_FOUND: say = it.off ? "Faça uma busca primeiro." : "O que a última busca encontrou."; break;
    case TO_LIST: say = "Ligue, desligue e mude os valores que você achou."; break;
    case HOW: say = "Sem saber o número, escolha se ele aumentou, diminuiu, mudou ou não mudou desde a última busca."; break;
    case VALUE: say = "O número que aparece no jogo."; break;
    case TYPE: say = "Deixe em Automático se não souber."; break;
    case START: say = "Procura esse número na memória do jogo."; break;
    case UNDO: say = "Volta aos resultados de antes da última busca."; break;
    case CLEAR: say = "Esquece estes resultados e começa do zero. Os seus cheats ficam."; break;
    case A_HIT: say = m->hits[m->row[FOUND]].fixed ? "Endereço verde: continua valendo quando o jogo reinicia." : "Escolha para mudar. Quando o jogo reiniciar, será preciso procurar de novo."; break;
    case A_CHEAT: say = it.off ? "O jogo reiniciou e esse valor mudou de lugar. Procure de novo e dê o mesmo nome." : "Ligado, o valor fica congelado no jogo."; break;
    case ACTIVE: say = "Congela o valor: o jogo não consegue mais mudar."; break;
    case CHANGE: say = "Muda o valor no jogo agora."; break;
    case TO_NAMES: say = "Para reconhecer depois. Dê o mesmo nome a um valor achado de novo e ele toma o lugar do antigo."; break;
    case DELETE: say = "Tira este cheat da lista."; break;
    case A_NAME: say = "Escolha um nome."; break;
  }
  snprintf(text, cap, "%s", say);
  return false;
}

/* What the buttons do, in the corner of the screen where GTA has it. */
static void
draw_help(const menu_t *m, page_t *p) {
  item_t it = item_at(m, m->row[m->screen]);
  struct { int icon; const char *sign, *does; } help[5];
  int n = 0, wide = 14;
#define HELP(i, s, d) (help[n].icon = i, help[n].sign = s, help[n++].does = d)
  if(m->pid && !m->lost) {
    if(m->screen == DIGITS) HELP(I_options, "≡", "OK"), HELP(I_quadrado, "□", "Apagar");
    if(m->screen == SEARCH && !m->running) HELP(I_options, "≡", m->steps ? "Próxima busca" : "Buscar");
    if(it.act == A_CHEAT) HELP(I_triangulo, "△", "Opções"), HELP(I_quadrado, "□", "Mudar valor");
    if(it.act != NOTHING || m->screen == DIGITS) HELP(I_cruz, "×", it.mark == TICKED ? "Desligar" : it.mark == UNTICKED ? "Ligar" : "Selecionar");
  }
  HELP(I_circulo, "○", m->screen == HOME ? "Fechar" : "Voltar");
#undef HELP
  for(int i = 0; i < n; i++) wide += letters_of(help[i].does) * 12 + 60;
  fill(p, RIGHT_EDGE - wide, HELP_Y, wide, 52, SHADE);
  for(int i = 0, x = RIGHT_EDGE - wide + 14; i < n; i++) {
    int text = letters_of(help[i].does) * 12 + 8;
    write_in(p, x, HELP_Y, text, 52, SMALL, 2, WHITE, "%s", help[i].does);
    picture(m, p, x + text + 8, HELP_Y, 52, 30, help[i].icon, WHITE, help[i].sign);
    x += text + 52;
  }
}

static void
menu_draw(menu_t *m, page_t *p) {
  static const char *const titles[SCREENS] = {"Menu principal", "Buscar valor", "Resultados", "Meus cheats", "", "Escolha um nome", ""};
  int n = settle(m), y = MY, row = m->row[m->screen], lines = n < LINES ? n : LINES;
  char title[80], text[300];
  p->n = 0;

  fill(p, MX, y, MW, BANNER, m->plain ? ACCENT : 0x000000ff);
  if(m->plain) write_in(p, MX, y, MW, BANNER, BIG, 1, WHITE, "hirEngine");
  else {
    box_t *b = new_box(p, MX, y, MW, BANNER);
    b->icon = I_banner;
    b->ink = WHITE;
  }
  y += BANNER;

  snprintf(title, sizeof(title), "%s", m->screen == CHEAT ? m->cheats[m->cheat].name : m->screen == DIGITS ? (m->for_cheat ? "Mudar valor" : "Valor") : titles[m->screen]);
  in_capitals(title);
  fill(p, MX, y, MW, TITLE, BLACK);
  write_in(p, MX + PAD, y, MW - 180, TITLE, SMALL, 0, ACCENT, "%s", title);
  if(n) write_in(p, MX + MW - 160, y, 160 - PAD, TITLE, SMALL, 2, WHITE, "%d / %d", row + 1, n);
  if(m->running) fill(p, MX, y + TITLE - 4, MW * (m->percent < 1 ? 1 : m->percent > 100 ? 100 : m->percent) / 100, 4, ACCENT);
  y += TITLE;

  if(m->screen == DIGITS) {
    int h = 88 + 5 * 68 + 4;
    fill(p, MX, y, MW, h, SHADE);
    draw_digits(m, p, y);
    y += h;
  } else {
    if(row < m->first) m->first = row;
    if(row >= m->first + LINES) m->first = row - LINES + 1;
    if(m->first > n - lines) m->first = n - lines;
    if(m->first < 0) m->first = 0;
    fill(p, MX, y, MW, (lines ? lines : 1) * LINE, SHADE);
    if(!n) write_in(p, MX + PAD, y, MW - 2 * PAD, LINE, TEXT, 0, DIM, "Nada por aqui ainda");
    for(int i = 0; i < lines; i++) {
      item_t it = item_at(m, m->first + i);
      draw_row(m, p, y + i * LINE, &it, m->first + i == row);
    }
    if(n > LINES) {   /* how far down the list is */
      int h = lines * LINE, bar = h * lines / n > 24 ? h * lines / n : 24;
      fill(p, MX + MW - 5, y + (h - bar) * m->first / (n - lines), 5, bar, 0xffffff90);
    }
    y += (lines ? lines : 1) * LINE;
  }

  fill(p, MX, y, MW, FOOT, BLACK);
  picture(m, p, MX + PAD - 4, y, FOOT, 38, I_logo, WHITE, NULL);
  write_in(p, MX + (m->plain ? PAD : 62), y, MW - 130, FOOT, SMALL, 0, SOFT, "%s", m->pid ? m->game : "Jogo não encontrado");
  picture(m, p, MX + MW - PAD - 24, y, FOOT, 24, I_setas, WHITE, NULL);
  y += FOOT + 10;

  bool bad = say_what(m, text, sizeof(text));
  int h = paragraph(p, MX + 68, y + 14, MW - 68 - PAD, 54, 3, WHITE, text) + 11 - y;
  fill(p, MX, y, MW, h, SHADE);
  fill(p, MX, y, MW, 3, bad ? 0xffc62effu : ACCENT);
  picture(m, p, MX + PAD - 2, y + 2, h, 34, bad ? I_aviso : I_info, WHITE, NULL);
  draw_help(m, p);
}

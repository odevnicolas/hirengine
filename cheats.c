/* hirEngine.elf: sent to an ELF loader (port 9021) with the console on. Finds values in the running game's memory,
   changes them and keeps them. The menu over the game is modulo.c, which this program puts in the home screen's process
   (entrar.h) and which asks for everything through a socket that only the console itself reaches. For offline games.
   SPDX-License-Identifier: GPL-3.0-or-later

   The game's memory is only touched through the console's own debug call (mdbg), and only where the game itself may read
   and write and not run code. From firmware 14.00 the hypervisor guards some code pages: reading those through the
   kernel's direct map, the quicker way other tools use, resets the console at once; mdbg answers with an error
   (ps5debug-NG 1.3.4 and 1.3.5, GPL-3.0, found that). How to list a game's memory is from AniketosHEN's memdbg notes
   (GPL-3.0); the console's set-up is Veyra Manager's. */

#include <arpa/inet.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <netinet/in.h>
#include <pthread.h>
#include <signal.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

#include "icones.h"

#define BEFORE "/user/data/veyra-cheats"   /* the same program under its first name */
#ifndef WORK   /* (testes/teste.py has its own) */
#define WORK "/user/data/hirengine"
#endif
#ifndef MOST_HITS   /* 16 bytes each, on the console's disk */
#define MOST_HITS (32l << 20)
#endif
#define LOG   WORK "/log.txt"
#define HITS  WORK "/busca.bin"
#define UNDO  WORK "/busca-antes.bin"
#define NEXT  WORK "/busca-nova.bin"
#define TRAIL WORK "/lendo.txt"    /* where a search is reading: still there at the next start if the console went down */
enum { PORT = 8098, MANAGER_PORT = 8097 /* Veyra Manager */, SHOWN = 100, MOST_CHEATS = 64, BLOCK = 1 << 20 };

typedef struct { uint64_t start, end; } range_t;
typedef struct { int pid; char title[16], name[128], version[24]; } game_t;

static volatile sig_atomic_t quitting;
static volatile int menu_is;   /* 0 on its way, 1 ready, 2 it could not be, 3 waits for the game to be closed: for the app */
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER, writing = PTHREAD_MUTEX_INITIALIZER;

static double
seconds(void) {
  struct timespec t;
  clock_gettime(CLOCK_MONOTONIC, &t);
  return (double)t.tv_sec + (double)t.tv_nsec / 1e9;
}

__attribute__((format(printf, 1, 2))) static void
note(const char *format, ...) {
  static double begin;
  static int lines;
  pthread_mutex_lock(&writing);
  if(!begin) {
    begin = seconds();
    rename(LOG, WORK "/log-anterior.txt");
  }
  FILE *f = lines < 5000 ? fopen(LOG, lines++ ? "a" : "w") : NULL;
  if(f) {
    va_list ap;
    fprintf(f, "[%7.1f] ", seconds() - begin);
    va_start(ap, format);
    vfprintf(f, format, ap);
    va_end(ap);
    fputc('\n', f);
    fclose(f);
  }
  pthread_mutex_unlock(&writing);
}

/* The big pieces come straight from the system. */
static void *
big_new(size_t size) {
  size_t whole = (size + 16 + 0x3fff) & ~(size_t)0x3fff;
  size_t *p = mmap(NULL, whole, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
  if(p == MAP_FAILED) return NULL;
  *p = whole;
  return p + 2;
}

static void
big_free(void *p) {
  if(p) munmap((size_t *)p - 2, ((size_t *)p)[-2]);
}

static int
start_thread(pthread_t *t, void *(*run)(void *), void *arg) {
  pthread_attr_t a;
  pthread_attr_init(&a);
  pthread_attr_setstacksize(&a, 1 << 20);
  int rc = pthread_create(t, &a, run, arg);
  pthread_attr_destroy(&a);
  return rc;
}

/* ---- the console: who is the game, where its data is, reading it and writing to it ---- */

static const char *refused;   /* why the last poke() that failed did */
#ifdef __PROSPERO__
#include "console_ps5.h"
#else
#include "testes/console_pc.h"
#endif

/* Whether all of it is the game's data, now. */
static bool
is_data(int pid, uint64_t at, size_t size) {
  range_t *map = NULL;
  int n = data_of(pid, &map);
  bool found = false;
  for(int i = 0; i < n && !found; i++) found = at >= map[i].start && at < map[i].end && size <= map[i].end - at;
  big_free(map);
  return found;
}

/* ---- values ---- */

enum { U8, I16, I32, I64, F32, F64, TYPES };
static const uint8_t size_of[TYPES] = {1, 2, 4, 8, 4, 8};
#define AUTO (1u << I32 | 1u << F32 | 1u << F64)   /* what games mostly keep numbers in */

typedef struct { double number, margin; int64_t whole; bool is_whole; } target_t;

/* A number as typed, with a point or a comma. A fraction is looked for as shown on the screen: 100 is also 99.6 or 100.4. */
static bool
typed(const char *text, target_t *t) {
  char copy[32], *end;
  if(!*text || strlen(text) >= sizeof(copy)) return false;
  strcpy(copy, text);
  char *point = strpbrk(copy, ".,");
  if(point) *point = '.';
  if(strspn(copy, "-0123456789.") != strlen(copy)) return false;
  t->number = strtod(copy, &end);
  if(*end || end == copy || !isfinite(t->number)) return false;
  t->margin = 1;
  for(const char *p = point ? point + 1 : ""; *p; p++) t->margin /= 10;
  errno = 0;
  t->whole = strtoll(copy, &end, 10);
  t->is_whole = !*end && end != copy && !errno;
  return true;
}

static double
as_float(int type, uint64_t raw) {
  float f;
  double d;
  uint32_t low = (uint32_t)raw;
  memcpy(&f, &low, 4);
  memcpy(&d, &raw, 8);
  return type == F32 ? (double)f : d;
}

static int64_t
as_whole(int type, uint64_t raw) {
  return type == U8 ? (int64_t)(uint8_t)raw : type == I16 ? (int16_t)raw : type == I32 ? (int32_t)raw : (int64_t)raw;
}

/* The bytes of a typed number in a type; false when it doesn't fit. */
static bool
raw_of(int type, const target_t *t, uint64_t *raw) {
  static const int64_t least[] = {-128, -32768, INT32_MIN, INT64_MIN}, most[] = {255, 65535, UINT32_MAX, INT64_MAX};
  *raw = 0;
  if(type == F32) {
    float f = (float)t->number;
    memcpy(raw, &f, 4);
    return isfinite(f);
  }
  if(type == F64) {
    memcpy(raw, &t->number, 8);
    return true;
  }
  if(!t->is_whole || t->whole < least[type] || t->whole > most[type]) return false;
  memcpy(raw, &t->whole, size_of[type]);
  return true;
}

static bool
matches(int type, uint64_t raw, const target_t *t) {
  uint64_t want;
  if(type >= F32) return fabs(as_float(type, raw) - t->number) < t->margin;
  return raw_of(type, t, &want) && raw == want;
}

enum { EQUAL, MORE, LESS, CHANGED, SAME, HOWS };

static bool
keeps(int how, int type, uint64_t now, uint64_t before, const target_t *t) {
  if(how == EQUAL) return matches(type, now, t);
  if(how == CHANGED) return now != before;
  if(how == SAME) return now == before;
  if(type >= F32) return how == MORE ? as_float(type, now) > as_float(type, before) : as_float(type, now) < as_float(type, before);
  return how == MORE ? as_whole(type, now) > as_whole(type, before) : as_whole(type, now) < as_whole(type, before);
}

static void
shown(int type, uint64_t raw, char out[32]) {
  if(type >= F32) snprintf(out, 32, type == F32 ? "%.7g" : "%.10g", as_float(type, raw));
  else snprintf(out, 32, "%lld", (long long)as_whole(type, raw));
}

/* ---- the search: what was found is a file, in the order of the memory ---- */

typedef struct { uint64_t at, value; } hit_t;   /* at: the address, its type in the top byte */
#define PLACE(at) ((at) & 0xffffffffffffffull)
typedef struct { int pid, how; unsigned types; bool first; target_t target; } job_t;

static game_t game;               /* these under `lock` */
static uint64_t base;             /* where the game's own program starts */
static bool running, readable;
static long found, found_before = -1;   /* -1: nothing to go back to */
static int steps;
static hit_t top[SHOWN];
static bool top_fixed[SHOWN];   /* in the game's own program: still there after the game restarts */
static char said[200];
static volatile bool stop;
static uint64_t done, total;      /* (atomics) */

typedef struct { FILE *out; long count; const char *error; } sink_t;

static void
keep(sink_t *s, uint64_t at, int type, uint64_t value) {
  hit_t h = {at | (uint64_t)type << 56, value};
  if(s->error) return;
  if(s->count >= MOST_HITS) s->error = "Too many results. Search for a less common number (avoid 0 and 1).";
  else if(fwrite(&h, sizeof(h), 1, s->out) != 1) s->error = "There is no free space on the PS5 for the search.";
  else s->count++;
}

static void
look(sink_t *s, const job_t *j, const uint64_t *want, unsigned types, uint64_t at, const uint8_t *data, size_t size) {
  double low = j->target.number - j->target.margin, high = j->target.number + j->target.margin;
  for(size_t i = 0; i + 8 <= size && !s->error; i += 8) {
    uint64_t v;
    memcpy(&v, data + i, 8);
    if(types & 1u << F64) {
      double d;
      memcpy(&d, &v, 8);
      if(d > low && d < high) keep(s, at + i, F64, v);
    }
    if(types & 1u << I64 && v == want[I64]) keep(s, at + i, I64, v);
    if(types & (1u << I32 | 1u << F32)) for(int k = 0; k < 8; k += 4) {
      uint32_t w = (uint32_t)(v >> k * 8);
      float f;
      memcpy(&f, &w, 4);
      if(types & 1u << I32 && w == (uint32_t)want[I32]) keep(s, at + i + k, I32, w);
      if(types & 1u << F32 && (double)f > low && (double)f < high) keep(s, at + i + k, F32, w);
    }
    if(types & 1u << I16) for(int k = 0; k < 8; k += 2) if((uint16_t)(v >> k * 8) == (uint16_t)want[I16]) keep(s, at + i + k, I16, (uint16_t)(v >> k * 8));
    if(types & 1u << U8) for(int k = 0; k < 8; k++) if((uint8_t)(v >> k * 8) == (uint8_t)want[U8]) keep(s, at + i + k, U8, (uint8_t)(v >> k * 8));
  }
}

/* ponytail: one thread, reading at what mdbg gives (some 450 MB/s was measured by others); two or three if that is slow. */
/* After a read that failed: with the game closed all the others would fail too, one by one. */
static bool
game_ended(sink_t *s, int pid) {
  if(!kill(pid, 0) || errno != ESRCH) return false;
  s->error = "The game closed.";
  return true;
}

static void
look_everywhere(sink_t *s, const job_t *j, uint8_t *block) {
  range_t *map = NULL;
  int n = data_of(j->pid, &map);
  uint64_t want[TYPES], all = 0, missing = 0;
  unsigned types = j->types;
  for(int t = 0; t < TYPES; t++) if(!raw_of(t, &j->target, &want[t])) types &= ~(1u << t);
  for(int i = 0; i < n; i++) all += map[i].end - map[i].start;
  __atomic_store_n(&total, all, __ATOMIC_RELAXED);
  if(n <= 0) s->error = "The PS5 didn't show this game's memory.";
  else if(!types) s->error = "That number doesn't fit the chosen type.";
  double begin = seconds();
  as_reader(true);
  for(int i = 0; i < n && !stop && !s->error; i++) {
    FILE *trail = fopen(TRAIL, "w");
    if(trail) {
      fprintf(trail, "%s %llx-%llx\n", game.title, (unsigned long long)map[i].start, (unsigned long long)map[i].end);
      fflush(trail);
      fsync(fileno(trail));
      fclose(trail);
    }
    for(uint64_t at = map[i].start; at < map[i].end && !stop && !s->error; at += BLOCK) {
      size_t size = map[i].end - at < BLOCK ? (size_t)(map[i].end - at) : BLOCK;
      if(peek(j->pid, at, block, size) == size) look(s, j, want, types, at, block, size);
      else if(!game_ended(s, j->pid)) for(size_t p = 0; p < size && !stop; p += PAGE) {   /* pages the game set aside and never used */
        size_t part = size - p < PAGE ? size - p : PAGE;
        if(peek(j->pid, at + p, block, part) == part) look(s, j, want, types, at + p, block, part);
        else missing += part;
      }
      __atomic_add_fetch(&done, size, __ATOMIC_RELAXED);
    }
  }
  as_reader(false);
  unlink(TRAIL);
  double took = seconds() - begin;
  note("search: %d ranges, %llu MB, %llu MB not there, %.1f s (%.0f MB/s)", n, (unsigned long long)all >> 20, (unsigned long long)missing >> 20,
       took, (double)((all - missing) >> 20) / (took > 0.001 ? took : 0.001));
  big_free(map);
}

static void
look_again(sink_t *s, const job_t *j, uint8_t *block, char *room) {
  FILE *in = fopen(HITS, "rb");
  hit_t h;
  uint64_t page = 1;
  size_t got = 0;
  if(!in) {
    s->error = "The last search was lost. Start again.";
    return;
  }
  setvbuf(in, room, _IOFBF, BLOCK);
  as_reader(true);
  while(!stop && !s->error && fread(&h, sizeof(h), 1, in) == 1) {
    uint64_t at = PLACE(h.at), raw = 0;
    int type = (int)(h.at >> 56);
    if(page != (at & ~(uint64_t)(PAGE - 1))) got = peek(j->pid, page = at & ~(uint64_t)(PAGE - 1), block, PAGE);
    __atomic_add_fetch(&done, 1, __ATOMIC_RELAXED);
    if(at - page + size_of[type] > got) {   /* the game let go of it */
      if(!got && game_ended(s, j->pid)) break;
      continue;
    }
    memcpy(&raw, block + (at - page), size_of[type]);
    if(keeps(j->how, type, raw, h.value, &j->target)) keep(s, at, type, raw);
  }
  as_reader(false);
  if(ferror(in)) s->error = "Couldn't read the last search.";
  fclose(in);
}

/* The first ones found, for the menu. Under `lock`. */
static void
read_top(void) {
  FILE *f = found ? fopen(HITS, "rb") : NULL;
  memset(top, 0, sizeof(top));
  if(!f) return;
  if(!fread(top, sizeof(hit_t), SHOWN, f)) found = 0;
  fclose(f);
  for(int i = 0; i < SHOWN && i < found; i++) top_fixed[i] = base && in_program(game.pid, base, PLACE(top[i].at));
}

static void
forget(void) {
  unlink(HITS);
  unlink(UNDO);
  found = steps = 0;
  found_before = -1;
}

static void *
search(void *arg) {
  job_t j = *(job_t *)arg;
  sink_t s = {.out = fopen(NEXT, "wb")};
  uint8_t *block = big_new(3 * BLOCK);   /* for the game's memory, and for each file */
  free(arg);
  if(!s.out || !block) s.error = "Couldn't start the search. Is there free space on the PS5?";
  else {
    setvbuf(s.out, (char *)block + BLOCK, _IOFBF, BLOCK);
    if(j.first) look_everywhere(&s, &j, block);
    else look_again(&s, &j, block, (char *)block + 2 * BLOCK);
  }
  if(s.out && fclose(s.out) && !s.error) s.error = "There is no free space on the PS5 for the search.";
  big_free(block);
  pthread_mutex_lock(&lock);
  if(s.error || stop) {
    unlink(NEXT);
    snprintf(said, sizeof(said), "%s", s.error ? s.error : "Search cancelled.");
  } else {
    if(j.first) forget();
    else {
      rename(HITS, UNDO);
      found_before = found;
    }
    rename(NEXT, HITS);
    found = s.count;
    steps++;
    read_top();
  }
  note("%s: %ld found%s%s", j.first ? "first" : "next", s.count, s.error ? ", " : stop ? ", stopped" : "", s.error ? s.error : "");
  running = false;
  pthread_mutex_unlock(&lock);
  return NULL;
}

/* ---- the cheats kept for each game ---- */

typedef struct {
  char name[64], text[32];   /* text: the value to keep, as typed; "-": whatever it is when turned on */
  int type, failed;
  bool fixed;     /* in the game's own program: at is counted from its start, and good after the game restarts */
  bool live, on;
  uint64_t at, raw;
} cheat_t;
#define NO_NAME "No name"
static cheat_t cheats[MOST_CHEATS];   /* under `lock` */
static int cheat_count;

static uint64_t cheat_at(const cheat_t *c) { return c->fixed ? base + c->at : c->at; }

static void
cheats_file(char *out, size_t cap) {
  char version[sizeof(game.version)];
  snprintf(version, sizeof(version), "%s", game.version);
  for(char *p = version; *p; p++) if(!strchr("0123456789.", *p)) *p = '_';
  snprintf(out, cap, WORK "/%s%s%s.txt", game.title, *version ? "_" : "", version);
}

static bool
save_cheats(void) {
  char path[256], fresh[260];
  cheats_file(path, sizeof(path));
  snprintf(fresh, sizeof(fresh), "%s.n", path);
  FILE *f = fopen(fresh, "w");
  if(!f) return false;
  for(int i = 0; i < cheat_count; i++) {
    const cheat_t *c = &cheats[i];
    fprintf(f, "%d\t%d\t%llx\t%s\t%s\n", c->type, c->fixed, (unsigned long long)c->at, c->text, c->name);
  }
  bool bad = ferror(f);
  if(fclose(f) || bad || rename(fresh, path)) {
    unlink(fresh);
    return false;
  }
  return true;
}

/* Names and commas saved by the first versions, which were in Portuguese. */
static void
in_english(cheat_t *c) {
  static const char *const names[][2] = {{"Dinheiro", "Money"}, {"Vida", "Health"}, {"Munição", "Ammo"}, {"Energia", "Energy"}, {"Experiência", "Experience"},
    {"Pontos", "Points"}, {"Itens", "Items"}, {"Tempo", "Time"}, {"Outro", "Other"}, {"Sem nome", NO_NAME}, {"Sem descrição", NO_NAME}};
  char rest[sizeof(c->name)];
  for(size_t i = 0; i < sizeof(names) / sizeof(*names); i++) if(!strncmp(c->name, names[i][0], strlen(names[i][0]))) {
    snprintf(rest, sizeof(rest), "%s", c->name + strlen(names[i][0]));   /* ("Vida 2") */
    if(*rest && *rest != ' ') continue;
    snprintf(c->name, sizeof(c->name), "%s%.40s", names[i][1], rest);
    break;
  }
  char *comma = strchr(c->text, ',');
  if(comma) *comma = '.';
}

static void
read_cheats(void) {
  char path[256], line[256];
  cheat_count = 0;
  if(!game.pid) return;
  cheats_file(path, sizeof(path));
  FILE *f = fopen(path, "r");
  while(f && cheat_count < MOST_CHEATS && fgets(line, sizeof(line), f)) {
    cheat_t c = {0};
    unsigned long long at;
    int fixed;
    target_t t;
    if(sscanf(line, "%d\t%d\t%llx\t%31[^\t]\t%63[^\n]", &c.type, &fixed, &at, c.text, c.name) != 5) continue;
    if(c.type < 0 || c.type >= TYPES || (strcmp(c.text, "-") && (!typed(c.text, &t) || !raw_of(c.type, &t, &c.raw)))) continue;
    in_english(&c);
    c.at = at;
    c.fixed = fixed;
    c.live = fixed && base && is_data(game.pid, base + at, size_of[c.type]);
    cheats[cheat_count++] = c;
  }
  if(f) fclose(f);
}

/* Follows the game that is open and keeps the values that are on. */
static void *
keeper(void *unused) {
  int missed = 0;
  for(unsigned tick = 0; !quitting; tick++, usleep(50 * 1000)) {
    game_t now = {0};
    bool look_now = tick % 40 == 0 && !running;   /* (a search ends by itself when the game does) */
    if(look_now) game_open(&now);
    pthread_mutex_lock(&lock);
    if(look_now && now.pid == game.pid) missed = 0;
    else if(look_now && (now.pid || ++missed > 2)) {   /* one failed look is not the end of the game */
      if(!running) {
        missed = 0;
        game = now;
        forget();
        *said = 0;
        readable = false;
        base = game.pid ? program_of(game.pid) : 0;
        read_cheats();
        if(game.pid) {
          range_t *map = NULL;
          uint8_t some[16];
          int n = data_of(game.pid, &map), can = 0;
          uint64_t all = 0;
          for(int i = 0; i < n; i++) all += map[i].end - map[i].start;
          for(int i = 0; i < n && can < 8; i++) can += peek(game.pid, map[i].start, some, sizeof(some)) == sizeof(some);
          readable = can > 0;
          big_free(map);
          note("game: %s \"%s\" %s, process %d, program at %llx, %d ranges, %llu MB, reading %s (%d)", game.title, game.name, game.version, game.pid,
               (unsigned long long)base, n, (unsigned long long)all >> 20, readable ? "works" : "FAILED", errno);
        } else note("game: none");
      }
    }
    for(int i = 0; i < cheat_count && game.pid; i++) {
      cheat_t *c = &cheats[i];
      if(!c->on) continue;
      uint64_t is = 0;   /* (written only when it changed) */
      if(peek(game.pid, cheat_at(c), &is, size_of[c->type]) == size_of[c->type] && !memcmp(&is, &c->raw, size_of[c->type])) c->failed = 0;
      else if(poke(game.pid, cheat_at(c), &c->raw, size_of[c->type])) c->failed = 0;
      else if(++c->failed > 5) {
        note("cheat \"%s\": can't write %llx any more: %s", c->name, (unsigned long long)cheat_at(c), refused ? refused : "failed");
        c->on = c->live = false;
      }
    }
    pthread_mutex_unlock(&lock);
  }
  return unused;
}

/* ---- what the menu asks: a line in, lines out ---- */

typedef struct { char data[32768]; size_t n; } text_t;

__attribute__((format(printf, 2, 3))) static void
add(text_t *t, const char *format, ...) {
  va_list ap;
  va_start(ap, format);
  int n = vsnprintf(t->data + t->n, sizeof(t->data) - t->n, format, ap);
  va_end(ap);
  if(n > 0 && t->n + (size_t)n < sizeof(t->data)) t->n += (size_t)n;
}

/* menu.h reads it. */
static void
tell_state(text_t *t) {
  uint64_t whole = __atomic_load_n(&total, __ATOMIC_RELAXED), part = __atomic_load_n(&done, __ATOMIC_RELAXED);
  add(t, "M\t%d\n", menu_is);
  add(t, "J\t%d\t%d\t%s\n", game.pid, readable, game.name);
  add(t, "B\t%d\t%d\t%d\t%ld\t%d\n", running, whole ? (int)(part >= whole ? 100 : part * 100 / whole) : 0, steps, found, found_before >= 0);
  if(*said) add(t, "A\t%s\n", said);
  if(!game.pid) return;
  as_reader(true);
  for(int i = 0; i < SHOWN && i < found && !running; i++) {
    uint64_t raw = 0, at = PLACE(top[i].at);
    int type = (int)(top[i].at >> 56);
    char text[32] = "-", before[32];
    if(peek(game.pid, at, &raw, size_of[type]) == size_of[type]) shown(type, raw, text);
    shown(type, top[i].value, before);
    add(t, "R\t%d\t%llx\t%s\t%s\t%d\n", type, (unsigned long long)at, text, before, top_fixed[i]);
  }
  for(int i = 0; i < cheat_count; i++) {
    const cheat_t *c = &cheats[i];
    uint64_t raw = 0;
    char text[32] = "-";
    if(c->live && peek(game.pid, cheat_at(c), &raw, size_of[c->type]) == size_of[c->type]) shown(c->type, raw, text);
    add(t, "C\t%d\t%d\t%d\t%d\t%s\t%s\t%llx\t%s\n", c->type, c->fixed, c->live, c->on, c->text, text, (unsigned long long)c->at, c->name);
  }
  as_reader(false);
}

static const char *
begin_search(const job_t *job) {
  pthread_t thread;
  job_t *copy = malloc(sizeof(*copy));
  if(!copy) return "Out of memory.";
  *copy = *job;
  copy->pid = game.pid;
  stop = false;
  *said = 0;
  __atomic_store_n(&done, 0, __ATOMIC_RELAXED);
  __atomic_store_n(&total, (uint64_t)found, __ATOMIC_RELAXED);
  running = true;
  if(start_thread(&thread, search, copy)) {
    free(copy);
    running = false;
    return "Couldn't start the search.";
  }
  pthread_detach(thread);
  return NULL;
}

static const char *
change(uint64_t at, int type, uint64_t raw) {
  uint64_t now = 0;
  if(!is_data(game.pid, at, size_of[type])) return "The game no longer uses this address. Search again.";
  static char why[96];
  refused = NULL;
  bool wrote = poke(game.pid, at, &raw, size_of[type]);
  note("write %llx type %d: %s", (unsigned long long)at, type, wrote ? "ok" : refused ? refused : "failed");
  snprintf(why, sizeof(why), "The PS5 didn't let this value be changed (%s).", wrote ? "it didn't stay" : refused ? refused : "error");
  if(!wrote || peek(game.pid, at, &now, size_of[type]) != size_of[type]) return why;
  return NULL;
}

#include "terceiros/inflate.c"
#include "instalar.h"
#include "entrar.h"

/* What was asked, done under `lock`: NULL, or why not. */
static const char *
act(const char *line) {
  char what[16] = "", number[40] = "", name[64] = "";
  const char *rest = line + strcspn(line, " ");
  unsigned long long at = 0;
  int type = -1, i = -1;
  target_t t = {0};
  uint64_t raw;
  snprintf(what, sizeof(what), "%.*s", (int)strcspn(line, " "), line);
#define IS(w) (!strcmp(what, w))
  if(IS("parar")) {
    stop = true;
    return NULL;
  }
  if(!game.pid) return "Open a game first.";
  if(running && !IS("ligar") && !IS("desligar")) return "Wait for the search to finish.";

  if(IS("buscar")) {
    if(sscanf(rest, "%d %39s", &type, number) != 2 || type >= TYPES) return "Unknown request.";
    if(!typed(number, &t)) return "Enter a number first.";
    return begin_search(&(job_t){.first = true, .types = type < 0 ? AUTO : 1u << type, .target = t});
  }
  if(IS("filtrar")) {
    int how = -1;
    sscanf(rest, "%d %39s", &how, number);
    if(how < 0 || how >= HOWS) return "Unknown request.";
    if(!steps) return "Do a search first.";
    if(how == EQUAL && !typed(number, &t)) return "Enter the current value.";
    return begin_search(&(job_t){.how = how, .target = t});
  }
  if(IS("voltar")) {
    if(found_before < 0) return "There is no search to undo.";
    if(rename(UNDO, HITS)) return "Couldn't undo.";
    found = found_before;
    found_before = -1;
    steps--;
    read_top();
    return NULL;
  }
  if(IS("limpar")) {
    forget();
    *said = 0;
    return NULL;
  }

  if(IS("adicionar")) {
    if(sscanf(rest, "%llx %d", &at, &type) != 2 || type < 0 || type >= TYPES) return "Unknown request.";
    if(!is_data(game.pid, at, size_of[type])) return "The game no longer uses this address. Search again.";
    for(i = 0; i < cheat_count; i++) if(cheats[i].live && cheats[i].type == type && cheat_at(&cheats[i]) == at) return "That address is already on the list.";
    if(i == MOST_CHEATS) return "This game's list already has 64 addresses. Delete one.";
    cheat_t *c = &cheats[i];
    *c = (cheat_t){.name = NO_NAME, .text = "-", .type = type, .live = true, .fixed = base && in_program(game.pid, base, at)};
    c->at = c->fixed ? at - base : at;
    cheat_count++;
    if(save_cheats()) return NULL;
    cheat_count--;
    return "Couldn't save on the PS5. Is there free space?";
  }

  if(sscanf(rest, "%d %39s", &i, number) < 1 || i < 0 || i >= cheat_count) return "Unknown request.";
  cheat_t *c = &cheats[i];
  if(IS("ligar") || IS("valor")) {
    if(!c->live) return "The game restarted and this value moved. Search again and give the new one the same name.";
    if(IS("valor")) {
      if(!typed(number, &t) || !raw_of(c->type, &t, &raw)) return "That number doesn't fit this value.";
    } else if(!strcmp(c->text, "-")) {
      raw = 0;
      if(peek(game.pid, cheat_at(c), &raw, size_of[c->type]) != size_of[c->type]) return "The game no longer uses this address. Search again.";
    } else raw = c->raw;
    const char *why = change(cheat_at(c), c->type, raw);
    if(why) return why;
    c->raw = raw;
    c->failed = 0;
    if(IS("ligar")) c->on = true;
    else {
      snprintf(c->text, sizeof(c->text), "%.31s", number);
      save_cheats();
    }
    return NULL;
  }
  if(IS("desligar")) {
    c->on = false;
    return NULL;
  }
  if(IS("nome")) {
    if(sscanf(rest, "%d %60[^\n\t]", &i, name) != 2) return "Unknown request.";
    /* The place of one of the same name that was lost with the game's last restart, with the value that one had; or, beside
       one that still works, "Vida 2". */
    char other[64];
    snprintf(other, sizeof(other), "%s", name);
    for(int again = 2, k = 0; strcmp(name, NO_NAME) && k < cheat_count; k++) {
      if(k == i || strcmp(cheats[k].name, other)) continue;
      if(cheats[k].live || !c->live) {
        snprintf(other, sizeof(other), "%.58s %d", name, again++);
        k = -1;
        continue;
      }
      if(!strcmp(c->text, "-") && cheats[k].type == c->type) {
        memcpy(c->text, cheats[k].text, sizeof(c->text));
        c->raw = cheats[k].raw;
      }
      cheats[k] = *c;
      memmove(c, c + 1, sizeof(*c) * (size_t)(cheat_count - i - 1));
      cheat_count--;
      c = &cheats[k > i ? k - 1 : k];
      break;
    }
    snprintf(c->name, sizeof(c->name), "%s", other);
    return save_cheats() ? NULL : "Couldn't save on the PS5.";
  }
  if(IS("apagar")) {
    memmove(c, c + 1, sizeof(*c) * (size_t)(cheat_count - i - 1));
    cheat_count--;
    return save_cheats() ? NULL : "Couldn't save on the PS5.";
  }
  return "Unknown request.";
}

static void
serve(int fd) {
  char line[1200];
  size_t got = 0;
  do {
    ssize_t n = recv(fd, line + got, sizeof(line) - 1 - got, 0);
    if(n <= 0) return;
    got += (size_t)n;
    line[got] = 0;
  } while(!strchr(line, '\n') && got < sizeof(line) - 1);
  line[strcspn(line, "\r\n")] = 0;
  text_t *t = big_new(sizeof(*t));
  if(!t) return;
  if(!strcmp(line, "sair")) quitting = 1;
  else if(!strncmp(line, "modulo ", 7)) heard_module(line + 7, t);
  else {
    pthread_mutex_lock(&lock);
    const char *why = strcmp(line, "estado") ? act(line) : NULL;
    if(why) add(t, "E\t%s\n", why);
    tell_state(t);
    pthread_mutex_unlock(&lock);
  }
  const char *p = t->data;
  while(t->n) {
    ssize_t n = send(fd, p, t->n, MSG_NOSIGNAL);
    if(n <= 0) break;
    p += n;
    t->n -= (size_t)n;
  }
  big_free(t);
}

static int visitors;

static void *
visit(void *arg) {
  int fd = (int)(intptr_t)arg;
  serve(fd);
  shutdown(fd, SHUT_WR);
  close(fd);
  __atomic_sub_fetch(&visitors, 1, __ATOMIC_SEQ_CST);
  return NULL;
}

/* Another copy, sent before: asked to end, as this one takes its place. */
static void
replace_other(void) {
  int s = socket(AF_INET, SOCK_STREAM, 0);
  struct sockaddr_in to = {.sin_family = AF_INET, .sin_port = htons(PORT), .sin_addr.s_addr = htonl(INADDR_LOOPBACK)};
  static const char ask[] = "sair\n";
  char text[256];
  if(s >= 0 && !connect(s, (struct sockaddr *)&to, sizeof(to)) && send(s, ask, sizeof(ask) - 1, MSG_NOSIGNAL) > 0) while(recv(s, text, sizeof(text), 0) > 0);
  if(s >= 0) close(s);
}

/* icones.h */
#define X(name) \
  __asm__(".section .rodata\n.globl icon_" #name "\nicon_" #name ":\n.incbin \"icones/" #name ".png\"\n.globl icon_" #name "_end\nicon_" #name "_end:\n.byte 0\n.previous\n"); \
  extern const uint8_t icon_##name[], icon_##name##_end[];
ICONS_LIST(X)
#undef X

static void
write_icons(void) {
#define X(name) {#name, icon_##name, icon_##name##_end},
  static const struct { const char *name; const uint8_t *start, *end; } icons[] = {ICONS_LIST(X)};
#undef X
  int bad = 0;
  char path[320];
  mkdir(WORK "/icones", 0755);
  /* Of this version by name, as the home screen may remember a picture by its path; the other versions' go. */
  DIR *there = opendir(WORK "/icones");
  for(struct dirent *e; there && (e = readdir(there));) if(*e->d_name != '.' && strncmp(e->d_name, VERSION "-", strlen(VERSION "-"))) {
    snprintf(path, sizeof(path), WORK "/icones/%s", e->d_name);
    unlink(path);
  }
  if(there) closedir(there);
  for(size_t i = 0; i < sizeof(icons) / sizeof(*icons); i++) {
    size_t size = (size_t)(icons[i].end - icons[i].start);
    snprintf(path, sizeof(path), WORK "/icones/" VERSION "-%s.png", icons[i].name);
    FILE *f = fopen(path, "wb");
    bool ok = f && fwrite(icons[i].start, 1, size, f) == size;
    if(f && fclose(f)) ok = false;
    chmod(path, 0644);   /* the home screen reads them */
    bad += !ok;
  }
  if(bad) note("%d of the menu's pictures were not written: %d", bad, errno);
}

static int
own_socket(void) {
  int s = socket(AF_INET, SOCK_STREAM, 0), one = 1;
  struct timeval one_second = {1, 0};
  struct sockaddr_in here = {.sin_family = AF_INET, .sin_port = htons(PORT), .sin_addr.s_addr = htonl(INADDR_LOOPBACK)};
  if(s < 0) return -1;
  setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
  setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &one_second, sizeof(one_second));   /* (accept looks up at `quitting`) */
  if(!bind(s, (struct sockaddr *)&here, sizeof(here)) && !listen(s, 16)) return s;
  close(s);
  return -1;
}

static int
run(void) {
  char trail[96] = "";
  if(enter()) {
    show("hirEngine: no permission. Is the PS5 jailbroken?");
    return 1;
  }
  replace_other();
  int web = -1;
  for(int i = 0; i < 60 && web < 0; i++) if((web = own_socket()) < 0) usleep(500 * 1000);
  rename(BEFORE, WORK);   /* (only when there is no WORK yet) */
  if((mkdir(WORK, 0777) && errno != EEXIST) || web < 0) {
    show(web < 0 ? "hirEngine: couldn't start. Restart the PS5 and send it again." : "hirEngine: couldn't write to the PS5. Is there free space?");
    return 1;
  }
  note("firmware %x.%02x", firmware() >> 8, firmware() & 0xff);
  FILE *f = fopen(TRAIL, "r");
  if(f) {
    if(fgets(trail, sizeof(trail), f)) note("THE LAST SEARCH NEVER ENDED, it was reading: %s", trail);
    fclose(f);
    unlink(TRAIL);
  }
  unlink(NEXT);
  forget();
  write_icons();
  pthread_t keep_thread, menu_thread, app_thread, thread;
  installing = true;
  if(start_thread(&keep_thread, keeper, NULL) || start_thread(&app_thread, keep_app, NULL) || start_thread(&menu_thread, keep_menu, NULL)) return 1;
  while(!quitting) {
    struct sockaddr_in from;
    socklen_t len = sizeof(from);
    int fd = accept(web, (struct sockaddr *)&from, &len);
    if(fd < 0) {
      if(errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR) usleep(100 * 1000);
      continue;
    }
    struct timeval patience = {10, 0};
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &patience, sizeof(patience));
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &patience, sizeof(patience));
    if(__atomic_add_fetch(&visitors, 1, __ATOMIC_SEQ_CST) > 16 || start_thread(&thread, visit, (void *)(intptr_t)fd)) {
      __atomic_sub_fetch(&visitors, 1, __ATOMIC_SEQ_CST);
      close(fd);
      continue;
    }
    pthread_detach(thread);
  }
  close(web);
  stop = true;
  pthread_join(keep_thread, NULL);
  pthread_join(menu_thread, NULL);
  pthread_join(app_thread, NULL);
  for(int i = 0; i < 40 && (running || __atomic_load_n(&visitors, __ATOMIC_SEQ_CST)); i++) usleep(250 * 1000);
  note("end: told to, or another copy took over");
  return 0;
}

int
main(void) {
  signal(SIGPIPE, SIG_IGN);   /* (the loader may close the connection that is this program's output) */
  int rc = run();
  leave();
  _exit(rc);
}

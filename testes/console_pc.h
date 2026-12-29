/* On the PC a real process stands for the game: the one called "jogo-teste" (jogo.c). Same names as console_ps5.h.
   SPDX-License-Identifier: GPL-3.0-or-later */
#include <dirent.h>
#include <sys/uio.h>

#define PAGE 0x1000

static void show(const char *text) { note("notice: %s", text); }
static unsigned firmware(void) { return 0x1423; }
static int enter(void) { return 0; }
static void leave(void) {}
static void as_reader(bool on) { (void)on; }

static size_t
peek(int pid, uint64_t at, void *to, size_t len) {
  struct iovec mine = {to, len}, theirs = {(void *)at, len};
  ssize_t n = process_vm_readv(pid, &mine, 1, &theirs, 1, 0);
  return n < 0 ? 0 : (size_t)n;
}

static bool
poke(int pid, uint64_t at, const void *from, size_t len) {
  struct iovec mine = {(void *)from, len}, theirs = {(void *)at, len};
  return process_vm_writev(pid, &mine, 1, &theirs, 1, 0) == (ssize_t)len;
}

static FILE *
maps(int pid) {
  char path[64];
  snprintf(path, sizeof(path), "/proc/%d/maps", pid);
  return fopen(path, "r");
}

static int
data_of(int pid, range_t **out) {
  char line[512], mode[5];
  FILE *f = maps(pid);
  range_t *map = f ? big_new(4096 * sizeof(range_t)) : NULL;
  unsigned long a, b;
  int n = 0;
  while(map && n < 4096 && fgets(line, sizeof(line), f)) if(sscanf(line, "%lx-%lx %4s", &a, &b, mode) == 3 && !strncmp(mode, "rw-", 3)) map[n++] = (range_t){a, b};
  if(f) fclose(f);
  *out = map;
  return map ? n : -1;
}

static bool
program_span(int pid, uint64_t *start, uint64_t *end) {
  char line[512];
  FILE *f = maps(pid);
  unsigned long a, b;
  *start = *end = 0;
  while(f && fgets(line, sizeof(line), f)) if(sscanf(line, "%lx-%lx", &a, &b) == 2 && strstr(line, "jogo-teste")) {
    if(!*start) *start = a;
    *end = b;
  }
  if(f) fclose(f);
  return *start;
}

static uint64_t
program_of(int pid) {
  uint64_t start, end;
  program_span(pid, &start, &end);
  return start;
}

static bool
in_program(int pid, uint64_t start, uint64_t at) {
  uint64_t begin, end;
  return program_span(pid, &begin, &end) && begin == start && at >= start && at < end;
}

static int
process_called(const char *wanted) {
  DIR *d = opendir("/proc");
  struct dirent *e;
  int found = 0;
  while(d && !found && (e = readdir(d))) {
    char path[300], name[32] = "", state = 0;
    int pid = atoi(e->d_name);
    snprintf(path, sizeof(path), "/proc/%s/stat", e->d_name);
    FILE *f = pid ? fopen(path, "r") : NULL;
    if(f && fscanf(f, "%*d (%31[^)]) %c", name, &state) == 2 && !strcmp(name, wanted) && state != 'Z') found = pid;
    if(f) fclose(f);
  }
  if(d) closedir(d);
  return found;
}

static void
game_open(game_t *g) {
  int pid = process_called("jogo-teste");
  *g = pid ? (game_t){.pid = pid, .title = "TEST00001", .name = "Jogo \"de teste\"", .version = "01.00"} : (game_t){0};
}

/* The home screen is testes/inicio.c, which starts the module when told to. */
static int home_pid(void) { return process_called("inicio-teste"); }
static bool app_in_front(void) { return process_called("jogo-teste"); }
static bool home_ready(int pid) { return pid > 0; }
static const char *put_in(int pid) { return kill(pid, SIGUSR1) ? "signal" : NULL; }
static void let_go(int pid) { (void)pid; }
static void end_home(int pid) { kill(pid, SIGKILL); }

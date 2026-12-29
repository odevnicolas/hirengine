/* The PS5's side of cheats.c. SPDX-License-Identifier: GPL-3.0-or-later */
#include <sys/sysctl.h>
#include <sys/syscall.h>
#include <sys/user.h>
#include <ps5/kernel.h>
#include <ps5/nid.h>
#include <aniketos/elfldr.h>
#include <aniketos/pt.h>
#include "entrada.h"
#include "escolher.h"

#define PAGE 0x4000

typedef struct {
  char unused[45];
  char message[3075];
} notify_request_t;
int sceKernelSendNotificationRequest(int, notify_request_t *, size_t, int);
int sceSystemServiceGetAppIdOfRunningBigApp(void);
int sceKernelGetAppInfo(pid_t, void *);   /* (linked, and not looked up by a library's name: which of the three libkernels a program sent has depends on the console) */
int kernel_dynlib_find_handle(int pid, unsigned long addr, unsigned int *handle);   /* (in the SDK, not in its headers) */

static void
show(const char *text) {
  static notify_request_t request;
  snprintf(request.message, sizeof(request.message), "%s", text);
  sceKernelSendNotificationRequest(0, &request, sizeof(request), 0);
  note("notice: %s", text);
}

static unsigned firmware(void) { return (unsigned)kernel_get_fw_version() >> 16; }

#define OURS   0x4800000000010003ul   /* who may change another process (put_in) */
#define READER 0x4800000000000006ul   /* who may use mdbg: the console's own crash reporter */
static intptr_t own_root, own_jail, console_root;
static pthread_mutex_t kernel_lock = PTHREAD_MUTEX_INITIALIZER;   /* the SDK's way into the kernel has one user at a time */

static int
enter(void) {
  uint8_t caps[16];
  pid_t pid = getpid();
  memset(caps, 0xff, sizeof(caps));
  if(kernel_set_ucred_authid(pid, OURS) || kernel_set_ucred_caps(pid, caps) ||
     kernel_set_ucred_uid(pid, 0) || kernel_set_ucred_ruid(pid, 0)) return -1;
  own_root = kernel_get_proc_rootdir(pid);
  own_jail = kernel_get_proc_jaildir(pid);
  console_root = kernel_get_root_vnode();
  return !console_root || kernel_set_proc_rootdir(pid, console_root) || kernel_set_proc_jaildir(pid, console_root) ? -1 : 0;
}

/* The whole program is the reader while anything of it reads: the SDK's own mdbg_copyout changes that back and forth at
   every call, which is slow, and two at once would undo each other. */
static void
as_reader(bool on) {
  static int readers;
  pthread_mutex_lock(&kernel_lock);
  if(on ? !readers++ : !--readers) kernel_set_ucred_authid(getpid(), on ? READER : OURS);
  pthread_mutex_unlock(&kernel_lock);
}

/* The folders the process started with, back before it ends: the kernel lets go of those it finds. */
static void
leave(void) {
  if(!console_root || !own_root) return;
  if(own_jail != console_root) kernel_set_proc_jaildir(getpid(), own_jail);
  if(own_root != console_root) kernel_set_proc_rootdir(getpid(), own_root);
}

/* How much was copied: less than asked where a page is missing or guarded. */
static size_t
mdbg(int write, int pid, uint64_t at, void *mine, size_t len) {
  struct { uint64_t type, what; } ask = {1, write ? 0x13 : 0x12};
  struct { int pid; uint64_t at; void *mine; uint64_t len; } args = {pid, at, mine, len};
  size_t all = 0;
  as_reader(true);
  while(all < len) {
    struct { int status; uint64_t len; } said = {0, 0};
    args.at = at + all;
    args.mine = (char *)mine + all;
    args.len = len - all;
    if(syscall(573 /* mdbg_call */, &ask, &args, &said) == -1 || !said.len || said.len > args.len) break;
    all += said.len;
  }
  as_reader(false);
  return all;
}

static size_t peek(int pid, uint64_t at, void *to, size_t len) { return mdbg(0, pid, at, to, len); }

static bool kernel_get(uint64_t at, void *to, size_t len) { return !kernel_copyout((intptr_t)at, to, len); }
#include "paginas.h"

/* Where the kernel has the vmspace of process `pid`; 0 when it is gone. (The SDK remembers where processes were: checked.) */
static uint64_t
space_of(int pid) {
  uint64_t proc = (uint64_t)kernel_get_proc(pid), space = 0;
  int is = 0;
  return proc && kernel_get(proc + (uint64_t)KERNEL_OFFSET_PROC_P_PID, &is, sizeof(is)) && is == pid &&
         kernel_get(proc + (uint64_t)KERNEL_OFFSET_PROC_P_VMSPACE, &space, sizeof(space)) ? space : 0;
}

/* At most one page; `around`: the 32 bytes there, as mdbg has just read them. NULL when written. Under `kernel_lock`. */
static const char *
write_physical(int pid, uint64_t at, const void *from, size_t len, const uint8_t around[32]) {
  static uint64_t all, offset;   /* where the kernel sees the memory; where a vmspace tells its tables */
  static volatile uint64_t known = 0x5e7c0de5e7c0de71ul;
  uint64_t space, pair[2], seen, place, entry = 0;
  if(!all) {   /* found out on this program itself, by something of its own that must be there */
    known++;
    space = space_of(getpid());
    for(offset = 0x100; space && offset < 0x400; offset += 8) {
      uint64_t value = 0;
      if(kernel_get(space + offset, pair, sizeof(pair)) && tables(pair[0], pair[1], &seen) &&
         (place = physical(seen, pair[1], (uint64_t)&known, sizeof(known), &entry)) && kernel_get(seen + place, &value, sizeof(value)) && value == known) {
        all = seen;
        break;
      }
    }
    note("physical memory at %llx, tables at +%llx", (unsigned long long)all, (unsigned long long)offset);
    if(!all) return "tabelas";
  }
  if(!(space = space_of(pid)) || !kernel_get(space + offset, pair, sizeof(pair)) || !tables(pair[0], pair[1], &seen) || seen != all) return "processo";
  place = physical(all, pair[1], at, len, &entry);
  if(!place) {
    note("%llx is not for writing: entry %llx", (unsigned long long)at, (unsigned long long)entry);
    return "página";
  }
  uint8_t there[32];
  if(!kernel_get(all + (place & ~31ul), there, sizeof(there)) || memcmp(there, around, sizeof(there))) return "conferência";
  return kernel_copyin(from, (intptr_t)(all + place), len) ? "gravação" : NULL;
}

static bool
poke(int pid, uint64_t at, const void *from, size_t len) {
  size_t here = 0x1000 - (at & 0xfff);
  if(len > here) return poke(pid, at, from, here) && poke(pid, at + here, (const char *)from + here, len - here);
  if(firmware() && firmware() < 0x840) {
    uint8_t copy[9];
    refused = "mdbg";
    if(len > 8) return false;
    memcpy(copy + 1, from, len);
    if((at & 0xff) != 0xff) return mdbg(1, pid, at, copy + 1, len) == len;
    /* mdbg gets a write that starts there wrong (ps5debug-NG found it): one byte sooner, with what was there. */
    return peek(pid, at - 1, copy, 1) == 1 && mdbg(1, pid, at - 1, copy, len + 1) == len + 1;
  }
  for(int i = 0; i < 5; i++) {   /* (the game may change what is beside it between the two looks) */
    uint8_t around[32];
    refused = "leitura";
    if(peek(pid, at & ~31ul, around, sizeof(around)) != sizeof(around)) return false;
    pthread_mutex_lock(&kernel_lock);
    refused = write_physical(pid, at, from, len, around);
    pthread_mutex_unlock(&kernel_lock);
    if(!refused) return true;
  }
  return false;
}

static void *
table_of(int what, int pid, size_t *len) {
  int mib[4] = {CTL_KERN, KERN_PROC, what, pid};
  *len = 0;
  if(sysctl(mib, 4, NULL, len, NULL, 0) || !*len) return NULL;
  *len += *len / 4 + 0x4000;   /* (it may grow meanwhile) */
  void *table = big_new(*len);
  if(table && !sysctl(mib, 4, table, len, NULL, 0)) return table;
  big_free(table);
  return NULL;
}

/* Where the game may read and write and not run code, in order, touching ones joined; below 0 when the console doesn't say. */
static int
data_of(int pid, range_t **out) {
  size_t len, need = offsetof(struct kinfo_vmentry, kve_path);
  char *table = table_of(KERN_PROC_VMMAP, pid, &len);
  range_t *map = table ? big_new((len / 64 + 1) * sizeof(range_t)) : NULL;
  int n = 0;
  for(size_t at = 0; map && at + need <= len;) {
    struct kinfo_vmentry e;
    memcpy(&e, table + at, need);
    if(e.kve_structsize < 64) break;
    at += (size_t)e.kve_structsize;
    if((e.kve_protection & 7) != 3 || e.kve_start >= e.kve_end || e.kve_end >> 47) continue;
    if(e.kve_start < 0x800004000ul && e.kve_end > 0x800000000ul) continue;   /* 14.00 on: a guarded page of the kernel's */
    if(n && map[n - 1].end == e.kve_start) map[n - 1].end = e.kve_end;
    else map[n++] = (range_t){e.kve_start, e.kve_end};
  }
  big_free(table);
  *out = map;
  return map ? n : -1;
}

static uint64_t
program_of(int pid) {
  pthread_mutex_lock(&kernel_lock);
  uint64_t at = (uint64_t)kernel_dynlib_mapbase_addr(pid, 0);
  pthread_mutex_unlock(&kernel_lock);
  return at;
}

static bool
in_program(int pid, uint64_t start, uint64_t at) {
  unsigned handle = 1;
  pthread_mutex_lock(&kernel_lock);
  bool found = at >= start && !kernel_dynlib_find_handle(pid, at, &handle) && !handle;
  pthread_mutex_unlock(&kernel_lock);
  return found;
}

/* The text of a field of a param.json, as it is there (escapes included, but for \" and \\), after `from`. */
static bool
field(const char *from, const char *name, char *out, size_t cap) {
  char key[48];
  size_t n = 0;
  snprintf(key, sizeof(key), "\"%s\"", name);
  const char *p = from ? strstr(from, key) : NULL;
  if(!p) return false;
  p += strlen(key);
  p += strspn(p, " \t\r\n:");
  if(*p++ != '"') return false;
  for(; *p && *p != '"' && n + 1 < cap; p++) {
    if(*p == '\\' && p[1]) p++;
    out[n++] = *p;
  }
  while(n && *p != '"' && ((unsigned char)*p & 0xc0) == 0x80) p--, n--;   /* not half a letter */
  out[n] = 0;
  return n > 0;
}

/* ponytail: PS4 games (param.sfo) show their ID as the name and no version; read the .sfo when somebody minds. */
static void
describe(game_t *g) {
  static const char *const at[] = {"/user/appmeta/%s/param.json", "/system_data/priv/appmeta/%s/param.json"};
  static char text[262144];
  char path[128], language[16], key[20];
  snprintf(g->name, sizeof(g->name), "%s", g->title);
  for(int i = 0; i < 2; i++) {
    snprintf(path, sizeof(path), at[i], g->title);
    FILE *f = fopen(path, "r");
    if(!f) continue;
    text[fread(text, 1, sizeof(text) - 1, f)] = 0;
    fclose(f);
    field(text, "contentVersion", g->version, sizeof(g->version));
    const char *names = text;
    if(field(text, "defaultLanguage", language, sizeof(language))) {
      snprintf(key, sizeof(key), "\"%s\"", language);
      const char *p = strstr(text, "\"defaultLanguage\"");
      p = p ? strchr(p + 17, ',') : NULL;
      if(p && (p = strstr(p, key))) names = p;
    }
    if(!field(names, "titleName", g->name, sizeof(g->name))) snprintf(g->name, sizeof(g->name), "%s", g->title);
    return;
  }
}

/* The game that is open; pid 0 when none is. Called by one thread only. */
static void
game_open(game_t *g) {
  static int last = -1, since, last_pid;
  static game_t known;
  int big = sceSystemServiceGetAppIdOfRunningBigApp(), best = 0;
  memset(g, 0, sizeof(*g));
  since = big == last ? since + 1 : 0;
  last = big;
  /* In the log when it changes, and again later on while the game can't be found. */
  bool list = !since || (big > 0 && !last_pid && (since == 5 || since == 30));
  if(list) note("app in front: 0x%08x", (unsigned)big);
  size_t len, need = offsetof(struct kinfo_proc, ki_comm) + COMMLEN + 1;
  char *table = table_of(KERN_PROC_PROC, 0, &len);
  if(!table && list) note("no list of processes: %d", errno);
  for(size_t at = 0; table && at + need <= len;) {
    const struct kinfo_proc *p = (const struct kinfo_proc *)(table + at);
    if(p->ki_structsize < (int)need) break;
    at += (size_t)p->ki_structsize;
    if(p->ki_stat == 5 /* exited */) continue;
    uint32_t info[128] = {0};   /* (more room than it needs); the app's number, and further on its ID */
    char title[10] = "";
    int rc = sceKernelGetAppInfo(p->ki_pid, info);
    if(!rc) title_in(info, 128, title);
    bool front = big > 0 && !rc && info[0] == (uint32_t)big, eboot = !strncmp(p->ki_comm, "eboot.bin", COMMLEN);
    int rate = rating(front, eboot, title);
    if(list && (rate || *title)) note("  process %d \"%.*s\": app 0x%08x \"%s\" (%d), %d", p->ki_pid, COMMLEN, p->ki_comm, (unsigned)info[0], title, rc, rate);
    if(rate <= best) continue;
    best = rate;
    g->pid = p->ki_pid;
    snprintf(g->title, sizeof(g->title), "%s", *title ? title : "JOGO00000");
  }
  big_free(table);
  last_pid = g->pid;
  if(!g->pid) return;
  if(g->pid != known.pid || strcmp(g->title, known.title)) {
    describe(g);
    known = *g;
  }
  *g = known;
}

/* ---- the home screen's process, which gets modulo.c: as Veyra Manager does, which ran on 14.23 ---- */

static int
home_pid(void) {
  size_t len, need = offsetof(struct kinfo_proc, ki_comm) + COMMLEN + 1;
  char *table = table_of(KERN_PROC_PROC, 0, &len);
  int pid = 0;
  for(size_t at = 0; table && at + need <= len;) {
    const struct kinfo_proc *p = (const struct kinfo_proc *)(table + at);
    if(p->ki_structsize < (int)need) break;
    if(p->ki_stat != 5 && !strncmp(p->ki_comm, "SceShellUI", COMMLEN)) pid = p->ki_pid;
    at += (size_t)p->ki_structsize;
  }
  big_free(table);
  return pid;
}

static bool app_in_front(void) { return sceSystemServiceGetAppIdOfRunningBigApp() > 0; }

/* kstuff changes a home screen that has just started once these are in it (LiveShell Engine waits for them too). */
static bool
home_ready(int pid) {
  uint32_t handle;
  pthread_mutex_lock(&kernel_lock);
  bool ready = !kernel_dynlib_handle(pid, "libSceNpTrophy.sprx", &handle) && !kernel_dynlib_handle(pid, "libSceNpTrophy2.sprx", &handle);
  pthread_mutex_unlock(&kernel_lock);
  return ready;
}

__asm__(".section .rodata\n.balign 16\n.globl module_elf\nmodule_elf:\n.incbin \"" MODULE_FILE "\"\n.globl module_elf_end\nmodule_elf_end:\n.byte 0\n.previous\n");
extern const uint8_t module_elf[], module_elf_end[];

/* NULL when the module's own thread was started in process `pid`, else the step that failed. The process is let go of
   on every path. */
static const char *
put_module_in(pid_t pid) {
  size_t whole = (size_t)(module_elf_end - module_elf);
  uint8_t *elf = big_new(whole), *at = NULL;
  int32_t port = PORT;
  if(!elf) return "memory";
  memcpy(elf, module_elf, whole);
  for(size_t i = 0; i + 24 <= whole && !at; i++) if(!memcmp(elf + i, "HIR-ENGINE---01", 16)) at = elf + i;
  if(elfldr_sanity_check(elf, whole) || !at) {
    big_free(elf);
    return "module";
  }
  memcpy(at + 16, &port, sizeof(port));

  char nid[12] = {0};
  const char *why = NULL;
  intptr_t code = -1, block = -1;
  struct { intptr_t create, thread, entry, args, wait; } call = {0};
  if(pt_attach(pid)) {
    big_free(elf);
    return "stop the home screen";
  }
  nid_encode("pthread_create", nid);
  call.create = pt_resolve(pid, nid);
  nid_encode("sceKernelUsleep", nid);
  call.wait = pt_resolve(pid, nid);
  size_t size = (size_t)(entry_end - entry_code);
  if(!call.create || !call.wait) why = "find pthread_create";
  else if((call.entry = elfldr_load(pid, elf)) <= 0) why = "load the module";
  else if((call.args = elfldr_payload_args(pid)) <= 0) why = "the module's access";
  else if((code = pt_mmap(pid, 0, PAGE, PROT_READ | PROT_WRITE, MAP_ANONYMOUS | MAP_PRIVATE, -1, 0)) <= 0 ||
          (block = pt_mmap(pid, 0, PAGE, PROT_READ | PROT_WRITE, MAP_ANONYMOUS | MAP_PRIVATE, -1, 0)) <= 0) why = "memory";
  else if((call.thread = code + (entry_thread - entry_code), kernel_mprotect(pid, code, PAGE, PROT_READ | PROT_WRITE | PROT_EXEC)) ||
          pt_copyin(pid, entry_code, code, size) || pt_copyin(pid, &call, block, sizeof(call))) why = "copy the entry";
  else if(pt_call2(pid, code, (uint64_t)block, (uint64_t)0, (uint64_t)0, (uint64_t)0, (uint64_t)0, (uint64_t)0)) why = "start the module";
  int error = errno;
  if(pt_detach(pid, 0)) note("let go of the home screen: error %d", errno);
  if(why) note("entry: %s, error %d", why, error);
  big_free(elf);
  return why;
}

static const char *
put_in(pid_t pid) {
  pthread_mutex_lock(&kernel_lock);
  const char *why = put_module_in(pid);
  pthread_mutex_unlock(&kernel_lock);
  return why;
}

static void let_go(int pid) { pt_detach(pid, 0); kill(pid, SIGCONT); }
static void end_home(int pid) { kill(pid, SIGKILL); }

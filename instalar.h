/* The app "hirEngine" among the console's media apps: put on the disk, attached where the system looks for apps, and with the
   icon that the system's own installer adds. As Veyra Manager does it (instalar.c), which ran on 14.23; the installing is from
   VeyraThemes, the attaching from PS5Upload (register.c) and LiveShell Engine (liveshell_tile.cpp), GPL-3.0. Only path functions of
   the console's own libraries (open, mkdir, rename ...): the SDK's openat, mkdirat and the like return a failure as a result.
   Part of cheats.c. SPDX-License-Identifier: GPL-3.0-or-later */

#ifndef DATA   /* (testes/app_teste.py has its own) */
#define DATA "/data"
#endif
#define TITLE  "PPSA97244"
#define APPS   DATA "/homebrew"   /* where ShadowMountPlus looks: who has it gets the app attached again when the console restarts */
#define TARGET APPS "/" TITLE
#define STAGE  DATA "/.hirengine-install"   /* the same disk, so that a finished folder moves at once */

enum { APP_FAILED = -1, APP_SAME, APP_NEW };

static bool
is_there(const char *path) {
  struct stat st;
  return !stat(path, &st);
}

static int
app_folder(const char *path) {
  if(mkdir(path, 0777)) return errno == EEXIST ? 0 : -1;
  return chmod(path, 0777);   /* (whatever the umask) */
}

static int
app_write(const char *path, const uint8_t *data, size_t size) {
  int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0755);
  bool ok = fd >= 0;
  while(ok && size) {
    ssize_t n = write(fd, data, size < 1 << 20 ? size : 1 << 20);
    ok = n > 0;
    if(ok) {
      data += n;
      size -= (size_t)n;
    }
  }
  ok = ok && !fchmod(fd, 0755) && !fsync(fd);
  int why = errno;
  if(fd >= 0 && close(fd)) ok = false;
  if(!ok && why) errno = why;
  return ok ? 0 : -1;
}

#ifdef APP_DATA   /* only in the file that is sent: the copy inside the app has no other app in it */

/* empacotar.py's file: the size (APP_SIZE) and the CRC-32 of what follows, deflated; that is, for each file, the length of its
   path (2 bytes), the path, its size (4 bytes) and its bytes. */
__asm__(".section .rodata\n.balign 16\n.globl app_data\napp_data:\n.incbin \"" APP_DATA "\"\n.globl app_data_end\napp_data_end:\n.byte 0\n.previous\n");
extern const uint8_t app_data[], app_data_end[];
static uint8_t *app_files;   /* unpacked */

static uint32_t
app_number(const uint8_t *p, int bytes) {
  uint32_t v = 0;
  for(int i = 0; i < bytes; i++) v |= (uint32_t)p[i] << (8 * i);
  return v;
}

static bool
app_unpack(void) {
  size_t used;
  uint32_t c = ~0u;
  if(inflate_raw(app_data + 8, (size_t)(app_data_end - app_data) - 8, &used, app_files, APP_SIZE, 32768) != APP_SIZE) return false;
  for(size_t i = 0; i < APP_SIZE; i++) {
    c ^= app_files[i];
    for(int k = 0; k < 8; k++) c = c >> 1 ^ (0xedb88320u & -(c & 1));
  }
  return ~c == app_number(app_data + 4, 4);
}

/* The next file: true and its place, false after the last. */
static bool
app_next(const uint8_t **at, char name[256], const uint8_t **data, uint32_t *size) {
  const uint8_t *end = app_files + APP_SIZE;
  if(end - *at < 2) return false;
  uint32_t length = app_number(*at, 2);
  if(length > 255 || (size_t)(end - *at) < 6 + length) return false;
  memcpy(name, *at + 2, length);
  name[length] = 0;
  *size = app_number(*at + 2 + length, 4);
  *data = *at + 6 + length;
  if((size_t)(end - *data) < *size) return false;
  *at = *data + *size;
  return true;
}

/* The folders that hold `path`, from `base` (there already) down. */
static int
app_folders(const char *base, char *path) {
  for(char *slash = path + strlen(base) + 1; (slash = strchr(slash, '/')); *slash++ = '/') {
    *slash = 0;
    if(app_folder(path)) return -1;
  }
  return 0;
}

/* Written whole beside its place, then moved there: a first install at once, an update file by file, as a running copy holds the folder. */
static int
app_put(void) {
  const uint8_t *at = app_files, *data;
  char name[256], path[512], to[512];
  uint32_t n;
  if(app_folder(APPS) || app_folder(STAGE)) return -1;
  while(app_next(&at, name, &data, &n)) {
    snprintf(path, sizeof(path), STAGE "/" TITLE "/%s", name);
    if(app_folders(STAGE, path) || app_write(path, data, n)) return -1;
  }
  if(at != app_files + APP_SIZE) return -1;
  if(!is_there(TARGET)) return rename(STAGE "/" TITLE, TARGET);
  for(at = app_files; app_next(&at, name, &data, &n);) {
    snprintf(path, sizeof(path), STAGE "/" TITLE "/%s", name);
    snprintf(to, sizeof(to), TARGET "/%s", name);
    if(app_folders(APPS, to) || rename(path, to)) return -1;
  }
  return 0;
}

/* What is left of STAGE: only what this program put there. */
static void
app_clear(void) {
  const uint8_t *at = app_files, *data;
  char name[256], path[512];
  uint32_t n;
  while(app_next(&at, name, &data, &n)) {
    snprintf(path, sizeof(path), STAGE "/" TITLE "/%s", name);
    unlink(path);
    for(char *slash; (slash = strrchr(path, '/')) && slash >= path + strlen(STAGE);) {
      *slash = 0;
      if(rmdir(path) && errno != ENOENT) break;   /* (not empty yet; or moved, whole, to its place) */
    }
  }
}

/* `known`: a file that says which app was installed last. errno says why it failed. */
static int
app_install(const char *known) {
  char now[16], was[16] = "";
  int rc = -1;
  snprintf(now, sizeof(now), "%08x", (unsigned)app_number(app_data + 4, 4));
  FILE *f = fopen(known, "r");
  if(f) {
    if(!fgets(was, sizeof(was), f)) *was = 0;
    fclose(f);
  }
  if(!strcmp(now, was) && is_there(TARGET "/eboot.bin")) return APP_SAME;
  errno = 0;
  if((app_files = big_new(APP_SIZE)) && app_unpack()) {
    rc = app_put();
    int why = errno;
    app_clear();
    errno = why;
  }
  big_free(app_files);
  app_files = NULL;
  if(rc) return APP_FAILED;
  if((f = fopen(known, "w"))) {
    fputs(now, f);
    fclose(f);
  }
  return APP_NEW;
}
#endif

/* ---- its icon ---- */

#ifdef __PROSPERO__
#include <sys/mount.h>
#include <sys/syscall.h>
#include <sys/uio.h>

#define SYSTEM_APPS "/system_ex"
#define POINT   SYSTEM_APPS "/app/" TITLE
#define ICON_AT "/user/app/" TITLE
#define META_AT "/user/appmeta/" TITLE

/* The mount at exactly `path`: true and what it is. */
static bool
mount_at(const char *path, struct statfs *out) {
  static struct statfs table[4096];
  int n = getfsstat(table, sizeof(table), MNT_NOWAIT);
  bool found = false;
  for(int i = 0; i < n && i < 4096; i++) if(!strcmp(table[i].f_mntonname, path)) *out = table[i], found = true;   /* (the last is on top) */
  return found;
}

/* (The console's library that this program has lacks nmount and unmount.) */
static int
mount_over(const char *type, const char *from, const char *at, long flags) {
#define V(s) {(void *)(uintptr_t)(s), strlen(s) + 1}
  struct iovec v[] = {V("fstype"), V(type), V("fspath"), V(at), V("from"), V(from)};
#undef V
  return (int)syscall(SYS_nmount, v, 6, flags);
}

static int
attach(void) {
  struct statfs on;
  if(mount_at(POINT, &on)) {
    if(strstr(on.f_mntfromname, "/homebrew/" TITLE) && is_there(POINT "/eboot.bin")) return 0;
    if(strcmp(on.f_fstypename, "nullfs") || syscall(SYS_unmount, POINT, MNT_FORCE)) return -1;
  }
  int rc = mkdir(POINT, 0755);
  if(rc && errno == EROFS) {   /* (from system version 13 on) */
    bool found = mount_at(SYSTEM_APPS, &on);
    note("app: %s now takes writing: %d", SYSTEM_APPS, found ? mount_over(on.f_fstypename, on.f_mntfromname, SYSTEM_APPS, MNT_UPDATE) : -1);
    rc = mkdir(POINT, 0755);
  }
  if(rc && errno != EEXIST) return -1;
  if(mount_over("nullfs", TARGET, POINT, 0)) return -1;
  if(is_there(POINT "/eboot.bin")) return 0;
  syscall(SYS_unmount, POINT, MNT_FORCE);
  errno = ENOENT;
  return -1;
}

/* Attached again if something took it off since: 1 when it had, 0 when it was there, -1 when it could not. */
static int
app_again(void) {
  struct statfs on;
  if(mount_at(POINT, &on) && is_there(POINT "/eboot.bin")) return 0;
  return attach() ? -1 : 1;
}

/* A file from the app's folder to where the system wants it: 1 when it was another, 0 when it was the same, -1 when it failed. */
static int
bring(const char *from, const char *to) {
  enum { MOST = 9 << 20 };
  uint8_t *now = big_new(MOST), *was = big_new(MOST);
  FILE *f = now && was ? fopen(from, "rb") : NULL;
  size_t n = f ? fread(now, 1, MOST, f) : 0, m = 0;
  if(f) fclose(f);
  if(n && (f = fopen(to, "rb"))) {
    m = fread(was, 1, MOST, f);
    fclose(f);
  }
  int rc = !n || n == MOST ? -1 : m == n && !memcmp(was, now, n) ? 0 : app_write(to, now, n) ? -1 : 1;
  big_free(now);
  big_free(was);
  return rc;
}

static struct {
  int (*init)(void), (*end)(void);
  int (*one)(const char *title, const char *root, void *zero);
  int (*all)(void *zero);
  int (*there)(const char *title, int *yes);
} installer;

/* Loaded only when needed: at the start of a program it has hung some versions of the system (PS5Upload). */
static int
find_installer(void) {
  static const char library[] = "libSceAppInstUtil.sprx";
  uint32_t kernel = 0, h = 0;
  int (*start)(const char *, size_t, const void *, uint32_t, void *, int *) = NULL;
  if(kernel_dynlib_handle(-1, library, &h) || !h) {
    const char *const kernels[] = {"libkernel_web.sprx", "libkernel.sprx", "libkernel_sys.sprx"};
    for(int i = 0; i < 3 && !start; i++)
      if(!kernel_dynlib_handle(-1, kernels[i], &kernel) && kernel) start = (int (*)(const char *, size_t, const void *, uint32_t, void *, int *))kernel_dynlib_dlsym(-1, kernel, "sceKernelLoadStartModule");
    int answer = 0, id = start ? start("/system/common/lib/libSceAppInstUtil.sprx", 0, NULL, 0, NULL, &answer) : -1;
    note("app: the system's installer 0x%08x", (unsigned)id);
    if(id < 0 || kernel_dynlib_handle(-1, library, &h) || !h) return -1;
  }
  installer.init = (int (*)(void))kernel_dynlib_dlsym(-1, h, "sceAppInstUtilInitialize");
  installer.end = (int (*)(void))kernel_dynlib_dlsym(-1, h, "sceAppInstUtilTerminate");
  installer.one = (int (*)(const char *, const char *, void *))kernel_dynlib_dlsym(-1, h, "sceAppInstUtilAppInstallTitleDir");
  installer.all = (int (*)(void *))kernel_dynlib_dlsym(-1, h, "sceAppInstUtilAppInstallAll");
  installer.there = (int (*)(const char *, int *))kernel_dynlib_dlsym(-1, h, "sceAppInstUtilAppExists");
  note("app: installer: one %d, all %d, exists %d", installer.one != NULL, installer.all != NULL, installer.there != NULL);
  return installer.init && installer.end && (installer.one || installer.all) ? 0 : -1;
}

/* 1 yes, 0 no, -1 not known. */
static int
has_icon(void) {
  int yes = 0;
  return installer.there && !installer.there(TITLE, &yes) ? yes != 0 : -1;
}

/* ponytail: where only the call for every app is left (13.60 on), icons and names other programs changed go back to the games'
   own; so it is made once, when ours is missing. */
static int
ask_installer(void) {
  int rc = installer.init();
  if(rc) return rc;
  rc = -1;
  if(installer.one) rc = installer.one(TITLE, "/user/app/", NULL);
  if(rc && (unsigned)rc != 0x80990002u && installer.all) rc = installer.all(NULL);   /* (that one: it was there already) */
  int there = has_icon();
  note("app: registered 0x%08x, icon %d", (unsigned)rc, there);
  installer.end();
  return !rc || (unsigned)rc == 0x80990002u || there == 1 ? 0 : rc;
}

/* Attached, which lasts until the console restarts, and with an icon, which stays. APP_NEW when the icon wasn't there; `known`: a
   file that says it was put there once; `code`: what the console said when it failed. */
static int
app_show(const char *known, int *code) {
  static const char *const names[] = {"param.json", "icon0.png", "pic1.dds"};   /* (the last: on the screen while the app starts) */
  char from[128], to[128];
  bool changed = false, bad;
  int there = -1;
  *code = 0;
  mkdir("/user/appmeta", 0777);
  bad = app_folder(ICON_AT) || app_folder(ICON_AT "/sce_sys") || app_folder(META_AT);
  for(int i = 0; i < 3 && !bad; i++) {
    snprintf(from, sizeof(from), TARGET "/sce_sys/%s", names[i]);
    snprintf(to, sizeof(to), ICON_AT "/sce_sys/%s", names[i]);
    int rc = bring(from, to);
    changed |= rc > 0;
    snprintf(to, sizeof(to), META_AT "/%s", names[i]);
    bad = rc < 0 || bring(from, to) < 0;
  }
  if(!bad) bad = bring(TARGET "/sce_sys/icon0.png", ICON_AT "/icon0.png") < 0;
  if(bad || attach()) {
    *code = errno;
    note("app: %s, error %d", bad ? "the icon's files" : "attach the folder", *code);
    return APP_FAILED;
  }
  /* What ShadowMountPlus and others leave to say where an app's folder is: it then takes this one for its own. */
  app_write(ICON_AT "/mount.lnk", (const uint8_t *)TARGET, strlen(TARGET));
  if(find_installer()) return APP_FAILED;
  if(!installer.init()) {
    there = has_icon();
    installer.end();
  }
  if(there < 0) there = is_there(known);   /* (no way to ask: it was added once) */
  if(there && !(changed && installer.one)) return APP_SAME;
  if(ask_installer()) {   /* once more, as the part of the system that installs games */
    kernel_set_ucred_authid(-1, 0x4801000000000013l);
    *code = ask_installer();
    for(int i = 0; i < 3 && kernel_get_ucred_authid(-1) != OURS; i++) kernel_set_ucred_authid(-1, OURS);
    if(*code) return APP_FAILED;
  }
  app_write(known, (const uint8_t *)"1", 1);
  return there ? APP_SAME : APP_NEW;
}
#else   /* on the PC, for testes/app_teste.py */
static int app_again(void) { return 0; }
static int
app_show(const char *known, int *code) {
  *code = 0x80990001;
  return !is_there(TARGET "/eboot.bin") ? APP_FAILED : is_there(known) ? APP_SAME : app_write(known, (const uint8_t *)"1", 1) ? APP_FAILED : APP_NEW;
}
#endif

static volatile bool installing;   /* the module waits for it */

/* Apart from the rest: the system's installer takes its time. Then the app is kept attached. */
static void *
keep_app(void *unused) {
  char text[200];
  int code = 0, failed = 0, installed = APP_SAME;
#ifdef APP_DATA
  installed = app_install(WORK "/app.txt");
  int why = errno;
  if(installed == APP_FAILED) {
    snprintf(text, sizeof(text), why == ENOSPC ? "hirEngine: not enough space on the PS5 to install the app." : "hirEngine: couldn't install the app (error %d).", why);
    show(text);
  }
#endif
  if(is_there(TARGET "/eboot.bin")) {
    int shown = app_show(WORK "/icone.txt", &code);
    if(shown == APP_FAILED) {
      snprintf(text, sizeof(text), "hirEngine: couldn't add the icon under Media (0x%08x). Restart the PS5 and send it again.", (unsigned)code);
      show(text);
    } else if(shown == APP_NEW) show("hirEngine installed! The icon is under Media, on the home screen.");
    else if(installed == APP_NEW) show("hirEngine updated. If the app is open, close it and open it again.");
    installing = false;
    for(int i = 1; !quitting; usleep(500 * 1000)) if(i++ % 10 == 0 && !running && !app_in_front()) {
      int rc = app_again();
      if(rc && rc != failed) note("app: the folder had been detached%s", rc > 0 ? ", attached again" : " and did not come back");
      failed = rc < 0 ? rc : 0;
    }
  }
  installing = false;
  return unused;
}

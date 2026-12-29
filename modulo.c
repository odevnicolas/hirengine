/* The part that runs inside the home screen (SceShellUI), put there by cheats.c: it draws the menu (menu.h) over the game
   and reads the DualSense for it. What the menu asks goes to cheats.c through a socket inside the console. Nothing of the
   console's changes on disk, and all this is gone with the home screen's process.
   SPDX-License-Identifier: GPL-3.0-or-later

   The way in and the jump at a function's start are Veyra Manager's (after LiveShell Engine and AniketosHEN 2.0, GPL-3.0),
   whose instruction mover is in terceiros/. That a menu can hang from the "Game" layer's scene, how its widgets are made,
   and how the controller is kept from the game meanwhile, are from AniketosHEN's cheats menu (GPL-3.0). */

#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <pthread.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

#include <aniketos/hotpatch.h>
#include <aniketos/x64_relocator.h>

#include "menu.h"

#ifndef ICONS_IN   /* (test.sh has another) */
#define ICONS_IN "/user/data/hirengine/icones/"
#endif

typedef void *Obj;

/* Filled in by cheats.c in its copy of this program, found by the mark. */
volatile struct {
  char mark[16];
  int32_t port;
} config = {"HIR-ENGINE---01", 0};

static volatile bool dead;   /* a newer copy takes over: from then on this one does nothing */

static double
seconds(void) {
  struct timespec t;
  clock_gettime(CLOCK_MONOTONIC, &t);
  return (double)t.tv_sec + (double)t.tv_nsec / 1e9;
}

/* (what a thread gets when nothing is said may be too little for Mono) */
static int
start_thread(pthread_t *t, void *(*body)(void *), void *arg) {
  pthread_attr_t a;
  pthread_attr_init(&a);
  pthread_attr_setstacksize(&a, 1 << 20);
  int rc = pthread_create(t, &a, body, arg);
  pthread_attr_destroy(&a);
  return rc;
}

/* ---- lines for cheats.c, which writes the log ---- */

static pthread_mutex_t saying = PTHREAD_MUTEX_INITIALIZER;
static char said_lines[32][240];
static unsigned said_in, said_out;

__attribute__((format(printf, 2, 3))) static void
say(char kind, const char *format, ...) {
  char text[200];
  va_list ap;
  va_start(ap, format);
  vsnprintf(text, sizeof(text), format, ap);
  va_end(ap);
  for(char *p = text; *p; p++) if(*p == '\n' || *p == '\r') *p = ' ';
  pthread_mutex_lock(&saying);
  if(said_in - said_out < 32) snprintf(said_lines[said_in++ % 32], sizeof(said_lines[0]), "modulo %c %s\n", kind, text);
  pthread_mutex_unlock(&saying);
}

/* ---- the console, or what stands for it on the PC ---- */

enum { JUMP = 14, PAGE = 0x4000 };

#ifdef __PROSPERO__
#include <ps5/kernel.h>
static int (*p_mprotect)(void *, size_t, int);

static int
make_writable(uintptr_t at, size_t len) {
  uintptr_t start = at & ~(uintptr_t)(PAGE - 1), end = (at + len + PAGE - 1) & ~(uintptr_t)(PAGE - 1);
  int all = PROT_READ | PROT_WRITE | PROT_EXEC;
  if(p_mprotect && p_mprotect((void *)start, end - start, all) >= 0) return 0;
  return kernel_mprotect(getpid(), (intptr_t)start, end - start, all);
}

static void *
find(const char *library, const char *name) {
  uint32_t handle = 0;
  if(kernel_dynlib_handle(getpid(), library, &handle)) return NULL;
  intptr_t at = kernel_dynlib_dlsym(-1, handle, name);
  return at > 0 ? (void *)at : NULL;
}

/* Finding other libraries' functions and changing code need another identity, for as short as can be. */
static uint64_t own_id;
static void more_rights(void) { own_id = kernel_get_ucred_authid(getpid()); kernel_set_ucred_authid(getpid(), 0x4800000000010003l); }
static void own_rights(void) { if(own_id) kernel_set_ucred_authid(getpid(), own_id); }
#else
#include "testes/modulo_pc.h"
#endif

/* A page for the moved instructions, close enough for their 32-bit distances. */
static uint8_t *
page_near(uintptr_t target) {
  const intptr_t step = 64 << 20;
  for(int i = 0; i <= 62; i++) {
    uintptr_t hint = target + (uintptr_t)((i + 1) / 2 * (i % 2 ? step : -step));
    void *page = mmap((void *)hint, PAGE, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if(page == MAP_FAILED) page = mmap((void *)hint, PAGE, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if(page == MAP_FAILED) continue;
    intptr_t far = (intptr_t)((uintptr_t)page - target);
    if(far > -0x7ff00000L && far < 0x7ff00000L && !make_writable((uintptr_t)page, PAGE)) return page;
    munmap(page, PAGE);
  }
  return NULL;
}

/* From now on calls to `at` go to `hook`; `*original` runs what was there. Where another program (Veyra Manager) already
   put its jump, ours comes first and then goes to where that one went. NULL when done, else what went wrong, with nothing
   changed. */
static const char *
detour(uintptr_t at, void *hook, void **original) {
  struct aniketos_x64_atomic_patch patch;
  struct aniketos_x64_relocate_result moved;
  uint8_t *page = NULL;
  if(!at) return "function not found";
  if(at % ANIKETOS_X64_ATOMIC_PATCH_SIZE) return "function not aligned";
  if(make_writable(at, 32)) return "protected memory";
  if(!aniketos_x64_build_atomic_patch(at, (const uint8_t *)at, (uintptr_t)hook, &patch)) return "jump";
  if(!memcmp(patch.expected, "\xff\x25\0\0\0", 6)) memcpy(original, patch.expected + 6, 8);
  else {
    if(!(page = page_near(at))) return "no memory nearby";
    if(!aniketos_x64_relocate((const uint8_t *)at, at, page, (uintptr_t)page, JUMP, ANIKETOS_X64_TRAMPOLINE_CAPACITY, &moved)) {
      munmap(page, PAGE);
      return aniketos_x64_relocate_error_string(moved.error);
    }
    *original = page;
  }
  uint64_t was[2], now[2];
  memcpy(was, patch.expected, 16);
  memcpy(now, patch.desired, 16);
  unsigned char done;
  __asm__ volatile("lock; cmpxchg16b %1; sete %0" : "=q"(done), "+m"(*(volatile __int128 *)at), "+a"(was[0]), "+d"(was[1])
                   : "b"(now[0]), "c"(now[1]) : "cc", "memory");
  if(done) return NULL;
  *original = NULL;
  if(page) munmap(page, PAGE);
  return "changed during the swap";
}

/* ---- Mono, which runs the home screen ---- */

#define MONO(X) \
  X(Obj, mono_get_root_domain, (void)) \
  X(Obj, mono_thread_attach, (Obj domain)) \
  X(void, mono_thread_detach, (Obj thread)) \
  X(Obj, mono_domain_assembly_open, (Obj domain, const char *path)) \
  X(Obj, mono_assembly_get_image, (Obj assembly)) \
  X(Obj, mono_class_from_name, (Obj image, const char *space, const char *name)) \
  X(Obj, mono_class_get_nested_types, (Obj klass, void **next)) \
  X(const char *, mono_class_get_name, (Obj klass)) \
  X(Obj, mono_class_get_parent, (Obj klass)) \
  X(Obj, mono_class_get_method_from_name, (Obj klass, const char *name, int count)) \
  X(Obj, mono_class_get_property_from_name, (Obj klass, const char *name)) \
  X(Obj, mono_class_get_field_from_name, (Obj klass, const char *name)) \
  X(Obj, mono_class_vtable, (Obj domain, Obj klass)) \
  X(void, mono_field_static_get_value, (Obj vtable, Obj field, void *value)) \
  X(Obj, mono_property_get_get_method, (Obj property)) \
  X(Obj, mono_property_get_set_method, (Obj property)) \
  X(Obj, mono_object_get_class, (Obj object)) \
  X(Obj, mono_object_new, (Obj domain, Obj klass)) \
  X(void, mono_runtime_object_init, (Obj object)) \
  X(void *, mono_object_unbox, (Obj object)) \
  X(Obj, mono_object_to_string, (Obj object, Obj *exception)) \
  X(Obj, mono_string_new, (Obj domain, const char *text)) \
  X(Obj, mono_runtime_invoke, (Obj method, Obj object, void **args, Obj *exception)) \
  X(void *, mono_compile_method, (Obj method)) \
  X(uint32_t, mono_gchandle_new, (Obj object, int pinned)) \
  X(void, mono_gchandle_free, (uint32_t handle))
#define X(type, name, args) static type (*name) args;
MONO(X)
#undef X

static Obj domain;

static Obj
find_class(const char *dll, const char *space, const char *name) {
  char path[160];
  snprintf(path, sizeof(path), "/system_ex/common_ex/lib/%s.dll", dll);
  Obj assembly = mono_domain_assembly_open(domain, path);
  Obj image = assembly ? mono_assembly_get_image(assembly) : NULL;
  Obj klass = image ? mono_class_from_name(image, space, name) : NULL;
  if(!klass) say('L', "%s.%s: not found in %s", space, name, dll);
  return klass;
}

/* Whether it ran without an exception; `result` may be NULL. */
static bool
run(const char *what, Obj method, Obj object, void **args, Obj *result) {
  static int complaints;
  Obj exception = NULL, inner = NULL, r = NULL;
  if(method) r = mono_runtime_invoke(method, object, args, &exception);
  if(result) *result = exception ? NULL : r;
  if(method && !exception) return true;
  if(complaints++ >= 40) return false;
  char text[150] = "does not exist";
  Obj string = exception ? mono_object_to_string(exception, &inner) : NULL;
  if(string && !inner) {   /* a System.String: its length, then its letters */
    int32_t len = *(const int32_t *)((const char *)string + 16), n = 0;
    const uint16_t *c = (const uint16_t *)((const char *)string + 20);
    for(; n < len && n + 1 < (int)sizeof(text); n++) text[n] = c[n] < 0x80 ? (char)c[n] : '?';
    text[n] = 0;
  }
  say('L', "%s: %s", what, text);
  return false;
}

static bool
call(Obj object, const char *name, int count, void **args, Obj *result) {
  Obj m = NULL;
  for(Obj k = mono_object_get_class(object); k && !m; k = mono_class_get_parent(k)) m = mono_class_get_method_from_name(k, name, count);
  return run(name, m, object, args, result);
}

static Obj
property_of(Obj object, const char *name) {
  Obj p = NULL;
  for(Obj k = mono_object_get_class(object); k && !p; k = mono_class_get_parent(k)) p = mono_class_get_property_from_name(k, name);
  return p;
}

/* `value`: an object, or where a number or a struct is. */
static bool
set(Obj object, const char *name, void *value) {
  Obj p = property_of(object, name);
  return run(name, p ? mono_property_get_set_method(p) : NULL, object, &value, NULL);
}

static void set_float(Obj o, const char *name, double value) { float v = (float)value; set(o, name, &v); }
static void set_int(Obj o, const char *name, int value) { set(o, name, &value); }
static void set_bool(Obj o, const char *name, bool value) { set(o, name, &(uint8_t){value}); }

/* ---- the menu on the screen: all of it from here on is the thread that owns the screen ---- */

static struct { Obj panel, label, image, append, color, font, layers, focus_field, focus_vtable; int focus_game; bool ready; } kit;
static menu_t menu = {.type = -1};
static bool open_now;
static Obj scene_root, menu_root;
static double scale = 1;
static uint32_t pins[3 * MOST_BOXES + 16];
static int pin_count;
/* The widgets, kept from one frame to the next: colours, pictures and texts, each kind in a layer of its own, in this order. */
enum { COLOURS, PICTURES, TEXTS, KINDS };
typedef struct { Obj widget; box_t now; bool used; } drawn_t;
static struct { Obj in; drawn_t drawn[MOST_BOXES]; int n; } layers[KINDS];

static bool
find_kit(void) {
  static const char pui[] = "Sce.PlayStation.PUI", ui[] = "Sce.PlayStation.PUI.UI2", app[] = "Sce.Vsh.ShellUI.AppSystem";
  kit.panel = find_class(pui, ui, "Panel");
  kit.label = find_class(pui, ui, "Label");
  kit.image = find_class(pui, ui, "ImageBox");
  Obj widget = find_class(pui, ui, "Widget");   /* its own AppendChild: that of what a widget really is may not take these */
  kit.append = widget ? mono_class_get_method_from_name(widget, "AppendChild", 1) : NULL;
  kit.color = find_class(pui, pui, "UIColor");
  kit.font = find_class(pui, ui, "UIFont");
  kit.layers = find_class(app, app, "LayerManager");
  if(!kit.panel || !kit.label || !kit.append || !kit.color || !kit.font || !kit.layers) return false;
  /* Which layer has the screen: without it, the menu opens whatever is in front. */
  Obj layer = NULL, game = NULL;
  void *next = NULL;
  while((layer = mono_class_get_nested_types(kit.layers, &next)) && strcmp(mono_class_get_name(layer), "FocusLayer")) {}
  kit.focus_field = mono_class_get_field_from_name(kit.layers, "s_curFocusLayer");
  if(layer) game = mono_class_get_field_from_name(layer, "Game");
  if(game && kit.focus_field) {
    mono_field_static_get_value(mono_class_vtable(domain, layer), game, &kit.focus_game);
    kit.focus_vtable = mono_class_vtable(domain, kit.layers);
  }
  say('L', "menu: everything found, the game's layer is %d%s", kit.focus_game, kit.focus_vtable ? "" : " (not known)");
  return true;
}

static int
layer_in_front(void) {
  int now = kit.focus_game;
  if(kit.focus_vtable) mono_field_static_get_value(kit.focus_vtable, kit.focus_field, &now);
  return now;
}

/* The scene that has the controller: another one than when the menu was opened means that the PS button's Control Center,
   or a window of the system, is over the game, whose layer stays in front all the same. */
static Obj
scene_in_front(Obj application) {
  Obj p = property_of(application, "FocusActiveScene"), scene = NULL;
  if(p) run("FocusActiveScene", mono_property_get_get_method(p), application, NULL, &scene);
  return scene;
}

/* An object the collector neither moves nor takes while the menu is open. */
static Obj
new_kept(Obj klass) {
  Obj o = pin_count < (int)(sizeof(pins) / sizeof(*pins)) ? mono_object_new(domain, klass) : NULL;
  if(o) pins[pin_count++] = mono_gchandle_new(o, 1);
  return o;
}

static void
set_color(Obj o, const char *name, uint32_t c) {
  static Obj room;   /* one for all: the property copies it */
  if(!room && (room = mono_object_new(domain, kit.color))) mono_gchandle_new(room, 1);
  if(!room) return;
  float part[4];
  void *args[4];
  for(int i = 0; i < 4; i++) {
    part[i] = (float)(c >> (24 - 8 * i) & 255) / 255;
    args[i] = &part[i];
  }
  void *value = mono_object_unbox(room);
  if(run("UIColor", mono_class_get_method_from_name(kit.color, ".ctor", 4), value, args, NULL)) set(o, name, value);
}

static void
set_font(Obj label, int size) {
  static struct { int size; Obj box; } fonts[4];
  int i = 0;
  while(i < 3 && fonts[i].size && fonts[i].size != size) i++;
  if(fonts[i].size != size) {
    int style = 0, weight = 400;   /* regular */
    Obj box = mono_object_new(domain, kit.font);
    if(!box) return;
    mono_gchandle_new(box, 1);
    if(!run("UIFont", mono_class_get_method_from_name(kit.font, ".ctor", 3), mono_object_unbox(box), (void *[]){&size, &style, &weight}, NULL)) return;
    fonts[i].size = size;
    fonts[i].box = box;
  }
  set(label, "Font", mono_object_unbox(fonts[i].box));
}

static Obj
new_widget(Obj klass, Obj parent, const char *name) {
  Obj o = new_kept(klass);
  if(!o) return NULL;
  mono_runtime_object_init(o);
  set(o, "Name", mono_string_new(domain, name));
  bool label = klass == kit.label;
  if(label) {
    set_int(o, "VerticalAlignment", 2);
    set_bool(o, "FitWidthToText", false);
    set_bool(o, "FitHeightToText", false);
    set_int(o, "MaxLineCount", 1);
    set_int(o, "TextTrimming", 3);   /* … at the end of what doesn't fit */
  } else if(klass == kit.image) {
    set_int(o, "ImageScaleType", 2);
  } else set_color(o, "BackgroundColor", 0);
  if(!run("AppendChild", kit.append, parent, (void *[]){o}, NULL)) return NULL;
  if(klass == kit.image) return o;
  /* Going in, it may have taken the colours of the console's theme. */
  if(label) {
    set_bool(o, "EnableThemedColor", false);
    set_bool(o, "EnableThemedShadowColor", false);
  } else {
    set_bool(o, "FollowSkinBackgroundColor", false);
    set_color(o, "BackgroundColor", 0);
  }
  return o;
}

static void
place(Obj o, const box_t *b, const box_t *was) {
  if(b->x != was->x) set_float(o, "X", b->x * scale);
  if(b->y != was->y) set_float(o, "Y", b->y * scale);
  if(b->w != was->w) set_float(o, "Width", b->w * scale);
  if(b->h != was->h) set_float(o, "Height", b->h * scale);
}

static void
load(Obj image, int icon) {
#define X(name) ICONS_IN VERSION "-" #name ".png",
  static const char *const paths[] = {"", ICONS_LIST(X)};
#undef X
  call(image, "LoadAsync", 1, (void *[]){mono_string_new(domain, paths[icon])}, NULL);
}

/* The boxes brought to the screen: only what is not already as it should be. */
static bool
draw(const page_t *page) {
  static const box_t none = {.x = -1, .y = -1, .w = -1, .h = -1, .align = -1};
  int taken_to[KINDS] = {0};
  for(int i = 0; i < page->n; i++) {
    const box_t *b = &page->box[i];
    int kind = b->back ? COLOURS : b->icon ? PICTURES : TEXTS, at = taken_to[kind]++;
    drawn_t *all = layers[kind].drawn, *d = &all[at];
    int *n = &layers[kind].n;
    if(kind == PICTURES) {   /* one that has this picture already, as loading it again takes a moment; their order doesn't matter */
      for(at = 0; at < *n && (all[at].used || all[at].now.icon != b->icon); at++) {}
      if(at == MOST_BOXES) continue;
      d = &all[at];
    }
    if(at == *n) {
      if(!(d->widget = new_widget(kind == COLOURS ? kit.panel : kind == PICTURES ? kit.image : kit.label, layers[kind].in, "hirengine_box"))) return false;
      d->now = none;
      ++*n;
    }
    d->used = true;
    place(d->widget, b, &d->now);
    if(kind == COLOURS) {
      if(b->back != d->now.back) set_color(d->widget, "BackgroundColor", b->back);
    } else if(kind == PICTURES) {
      if(b->icon != d->now.icon) load(d->widget, b->icon);
      if(b->ink != d->now.ink) set_color(d->widget, "FilterColor", b->ink);
    } else {
      if(b->size != d->now.size) set_font(d->widget, (int)(b->size * scale + .5));
      if(b->align != d->now.align) set_int(d->widget, "HorizontalAlignment", b->align);
      if(b->ink != d->now.ink) set_color(d->widget, "TextColor", b->ink);
      if(strcmp(b->text, d->now.text)) set(d->widget, "Text", mono_string_new(domain, b->text));
    }
    d->now = *b;
  }
  /* The ones left over: of no size, or without what they show. */
  for(int k = 0; k < KINDS; k++) for(int i = 0; i < layers[k].n; i++) {
    drawn_t *d = &layers[k].drawn[i];
    if(d->used) d->used = false;
    else if(k == TEXTS) {
      if(*d->now.text) set(d->widget, "Text", mono_string_new(domain, ""));
      *d->now.text = 0;
    } else {
      const box_t gone = {.x = -9999, .y = d->now.y, .w = d->now.w, .h = d->now.h};
      place(d->widget, &gone, &d->now);
      d->now.x = gone.x;
    }
  }
  return true;
}

static float
size_of(Obj o, const char *name, float otherwise) {
  Obj p = property_of(o, name), r = NULL;
  if(p) run(name, mono_property_get_get_method(p), o, NULL, &r);
  float v = r ? *(float *)mono_object_unbox(r) : 0;
  return v > 100 && v < 10000 ? v : otherwise;
}

static void
close_menu(void) {
  open_now = false;
  if(menu_root) call(menu_root, "RemoveFromParent", 0, NULL, NULL);
  while(pin_count) mono_gchandle_free(pins[--pin_count]);
  menu_root = NULL;
  for(int k = 0; k < KINDS; k++) layers[k].n = 0;
}

static bool
open_menu(void) {
  Obj scene = NULL, root = NULL, p;
  run("FindContainerSceneByPath", mono_class_get_method_from_name(kit.layers, "FindContainerSceneByPath", 1), NULL,
      (void *[]){mono_string_new(domain, "Game")}, &scene);
  if(scene && (p = property_of(scene, "RootWidget"))) run("RootWidget", mono_property_get_get_method(p), scene, NULL, &root);
  if(!root) {
    say('L', "menu: no game layer");
    return false;
  }
  float w = size_of(root, "Width", 1920), h = size_of(root, "Height", 1080);
  if(root != scene_root) say('L', "menu: the game's layer is %.0f by %.0f", (double)w, (double)h);
  scene_root = root;
  scale = h / 1080;
  const box_t all = {.w = (int)(w / scale), .h = 1080}, none = {.x = -1, .y = -1, .w = -1, .h = -1};
  open_now = true;
  bool made = (menu_root = new_widget(kit.panel, root, "hirengine")) != NULL;
  if(made) place(menu_root, &all, &none);
  for(int k = 0; k < KINDS && made; k++) {
    Obj in = layers[k].in = new_widget(kit.panel, menu_root, "hirengine_layer");
    if(in) place(in, &all, &none);
    else made = false;
  }
  if(!made) {
    close_menu();
    return false;
  }
  menu_opened(&menu);
  /* Without its pictures the menu still works. (The home screen reads them from where cheats.c left them.) */
  menu.plain = !kit.image || access(ICONS_IN VERSION "-banner.png", R_OK);
  static bool told;
  if(menu.plain && !told) say('L', "menu: no pictures (%d)", kit.image ? errno : 0);
  told = true;
  return true;
}

/* ---- the controller, read by a thread of its own ---- */

typedef struct { uint32_t buttons; uint8_t rest[116]; } pad_data_t;
static int (*p_user)(int *), (*p_pad_open)(int, int, int, const void *), (*p_pad_handle)(int, int, int), (*p_pad_close)(int),
           (*p_pad_read)(int, pad_data_t *), (*p_pad_take)(bool);

enum { KEYS = L3 | R3 | OPTIONS | UP | RIGHT | DOWN | LEFT | 0xf00 /* L2 R2 L1 R1 */ | TRIANGLE | CIRCLE | CROSS | SQUARE, COMBO = L3 | R3 };
#define TAKEN 0x80000000u   /* the system has the controller, and the rest is empty */
static uint32_t pressed, held;   /* (atomics) */
static bool combo;               /* (atomic) */
static volatile bool taken, listening;   /* taken: the game doesn't get the buttons; listening: the menu is open */
static volatile double ticked_at;

static void
take_pad(bool on) {
  static bool useless;
  if(!p_pad_take || on == taken || (on && useless)) return;
  if(!on && (__atomic_load_n(&held, __ATOMIC_RELAXED) & TAKEN)) useless = true;   /* it was kept from this menu as well */
  int rc = p_pad_take(on);
  taken = on && !rc;
  static int told;
  if(told++ < 6 || rc) say('L', "controller %s: %x%s", on ? "taken" : "given back", (unsigned)rc, useless ? ", not to be taken again" : "");
}

static void *
read_pad(void *unused) {
  int user = -1, pad = -1, complaints = 0;
  bool mine = false, fired = false;
  uint32_t before = 0;
  double looked = 0, combo_at = 0, again_at = 0;
  while(!dead) {
    double now = seconds();
    if(taken && now - ticked_at > 2) take_pad(false);   /* the home screen's own thread stopped: the game must not lose the controller */
    if(now - looked > 1) {
      int u = -1;
      looked = now;
      if(!p_user(&u) && u >= 0 && (u != user || pad < 0)) {
        if(pad >= 0 && mine) p_pad_close(pad);
        pad = p_pad_open(u, 0, 0, NULL);
        mine = pad >= 0;
        if(pad < 0 && p_pad_handle) pad = p_pad_handle(u, 0, 0);
        if(user != u || complaints++ < 5) say('L', "controller: %x%s", (unsigned)pad, mine ? "" : " (opened by another)");
        user = u;
        before = 0;
      }
    }
    pad_data_t data = {0};
    if(pad < 0 || p_pad_read(pad, &data)) {
      if(pad >= 0 && mine) p_pad_close(pad);
      pad = -1;
      __atomic_store_n(&held, 0, __ATOMIC_RELAXED);
      usleep(200 * 1000);
      continue;
    }
    uint32_t keys = data.buttons & KEYS, down = keys & ~before, arrows = keys & (UP | RIGHT | DOWN | LEFT);
    __atomic_store_n(&held, data.buttons & (KEYS | TAKEN), __ATOMIC_RELAXED);
    if(keys != COMBO) {
      combo_at = 0;
      fired = false;
    } else if(!combo_at) combo_at = now;
    else if(!fired && now - combo_at > .7) {
      fired = true;
      __atomic_store_n(&combo, true, __ATOMIC_RELEASE);
    }
    if(down & arrows) again_at = now + .34;
    else if(arrows && now > again_at) {
      down |= arrows;
      again_at = now + .09;
    }
    if(listening && down) __atomic_fetch_or(&pressed, down, __ATOMIC_RELEASE);
    before = keys;
    usleep(listening ? 8 * 1000 : 16 * 1000);
  }
  if(pad >= 0 && mine) p_pad_close(pad);
  return unused;
}

/* ---- between the thread of the screen and the one that talks to cheats.c: one line out, one answer in ---- */

static char ask[sizeof(menu.ask) + 1], inbox[32768];
static int ask_full, inbox_full;   /* (atomics) */
static volatile bool silent;       /* cheats.c doesn't answer */
static volatile unsigned ticks;

/* Application.Update(), once a frame. */
static void
tick(Obj application) {
  static double closed_at, looked;
  static Obj scene;
  static page_t page;
  double now = seconds();
  ticked_at = now;
  if(!kit.ready) return;
  bool asked = __atomic_exchange_n(&combo, false, __ATOMIC_ACQUIRE), stop = dead, at_once = dead;
  if(asked && !open_now && !dead) {
    int layer = layer_in_front();
    if(layer != kit.focus_game) say('L', "L3 + R3 outside a game (layer %d)", layer);
    else if(open_menu()) {
      __atomic_store_n(&pressed, 0, __ATOMIC_RELAXED);
      asked = false;
      scene = scene_in_front(application);
      listening = true;
      take_pad(true);
    }
  }
  if(!open_now) {
    /* Given back once every button is up, or the one that closed the menu would act in the game. */
    if(taken && (!(__atomic_load_n(&held, __ATOMIC_RELAXED) & KEYS) || now - closed_at > 2)) take_pad(false);
    return;
  }
  if(now - looked > .1) {
    looked = now;
    if(layer_in_front() != kit.focus_game || scene_in_front(application) != scene) stop = at_once = true;
  }
  if(taken && (__atomic_load_n(&held, __ATOMIC_RELAXED) & TAKEN)) take_pad(false);
  if(__atomic_load_n(&inbox_full, __ATOMIC_ACQUIRE)) {
    menu_read(&menu, inbox);
    __atomic_store_n(&inbox_full, 0, __ATOMIC_RELEASE);
  }
  if(silent) menu.lost = true;
  uint32_t keys = __atomic_exchange_n(&pressed, 0, __ATOMIC_ACQUIRE);
  for(uint32_t bit = 1; bit < 0x10000; bit <<= 1) if(keys & bit & ~(uint32_t)COMBO) menu_press(&menu, bit);
  if(*menu.ask && !__atomic_load_n(&ask_full, __ATOMIC_ACQUIRE)) {
    snprintf(ask, sizeof(ask), "%.*s\n", (int)sizeof(ask) - 2, menu.ask);
    *menu.ask = 0;
    __atomic_store_n(&ask_full, 1, __ATOMIC_RELEASE);
  }
  if(asked || menu.close) stop = true;
  if(!stop) {
    menu_draw(&menu, &page);
    if(draw(&page)) return;
    say('L', "menu: could not be drawn");
  }
  close_menu();
  listening = false;
  closed_at = now;
  if(at_once) take_pad(false);
}

static void (*update_original)(Obj);

static void
update_hook(Obj self) {
  update_original(self);
  ticks++;
  if(ticks == 120 && !dead) {
    kit.ready = find_kit();
    say(kit.ready ? 'P' : 'E', kit.ready ? "ready" : "the menu's classes");
  } else tick(self);
}

/* ---- the start, and the thread that talks to cheats.c ---- */

static void *
find_update(void *at) {
  Obj here = mono_thread_attach(domain);
  Obj app = find_class("Sce.PlayStation.PUI", "Sce.PlayStation.PUI", "Application");
  Obj update = app ? mono_class_get_method_from_name(app, "Update", 0) : NULL;
  if(update) *(uintptr_t *)at = (uintptr_t)mono_compile_method(update);
  if(here) mono_thread_detach(here);
  return NULL;
}

static const char *
start(void) {
  bool missing = false;
#ifdef __PROSPERO__
  p_mprotect = find("libkernel_sys.sprx", "sceKernelMprotect");
#endif
#define X(type, name, args) \
  if(!(name = (type (*) args)find("libmonosgen-2.0.sprx", #name))) { \
    say('L', "missing %s", #name); \
    missing = true; \
  }
  MONO(X)
#undef X
  if(missing) return "Mono functions";
  p_user = find("libSceUserService.sprx", "sceUserServiceGetForegroundUser");
  p_pad_open = find("libScePad.sprx", "scePadOpen");
  p_pad_close = find("libScePad.sprx", "scePadClose");
  p_pad_handle = find("libScePad.sprx", "scePadGetHandle");
  p_pad_read = find("libScePad.sprx", "scePadReadState");
  p_pad_take = find("libScePad.sprx", "scePadSetForceIntercepted");
  if(!p_user || !p_pad_open || !p_pad_close || !p_pad_read) return "controller functions";
  if(!p_pad_take) say('L', "missing scePadSetForceIntercepted: the game gets the menu's buttons too");
  /* In a thread that ends at once: Mono's collector waits for every thread it was told of, and one that stays, busy with
     the network, can hold it up forever, and with it the home screen (it did on the PC; only the thread's end undoes it). */
  pthread_t thread;
  uintptr_t at = 0;
  if(!(domain = mono_get_root_domain())) return "Mono domain";
  if(start_thread(&thread, find_update, &at)) return "thread";
  pthread_join(thread, NULL);
  return detour(at, (void *)update_hook, (void **)&update_original);
}

/* One line to cheats.c and its whole answer: below 0 when it isn't there. */
static int
exchange(const char *line, char *answer, size_t cap) {
  struct sockaddr_in to = {.sin_family = AF_INET, .sin_port = htons((uint16_t)config.port), .sin_addr.s_addr = htonl(INADDR_LOOPBACK)};
  struct timeval wait = {5, 0};
  int s = socket(AF_INET, SOCK_STREAM, 0);
  size_t n = 0, len = strlen(line);
  ssize_t got = -1;
  if(s < 0) return -1;
  setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &wait, sizeof(wait));
  setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &wait, sizeof(wait));
#ifdef SO_NOSIGPIPE   /* (it would end the home screen) */
  setsockopt(s, SOL_SOCKET, SO_NOSIGPIPE, &(int){1}, sizeof(int));
#endif
  if(!connect(s, (struct sockaddr *)&to, sizeof(to)) && send(s, line, len, MSG_NOSIGNAL) == (ssize_t)len)
    while(n + 1 < cap && ((got = recv(s, answer + n, cap - 1 - n, 0)) > 0 || (got < 0 && errno == EINTR))) if(got > 0) n += (size_t)got;
  close(s);
  answer[n] = 0;
  return got < 0 ? -1 : (int)n;
}

int
main(void) {
  static char answer[sizeof(inbox)];
  char line[240];
  double beat = 0, state = 0, heard = seconds();
  pthread_t thread;
  say('L', "in the home screen, process %d", getpid());
  more_rights();   /* looking up other libraries' functions needs it */
  const char *why = start();
  own_rights();
  if(why) say('E', "%s", why);
  else if(start_thread(&thread, read_pad, NULL)) say('E', "controller thread");
  while(!dead) {
    double now = seconds();
    bool order = __atomic_load_n(&ask_full, __ATOMIC_ACQUIRE), full = __atomic_load_n(&inbox_full, __ATOMIC_ACQUIRE);
    *line = 0;
    if(order && !full) snprintf(line, sizeof(line), "%s", ask);
    else if(now - beat > 1) {
      beat = now;
      snprintf(line, sizeof(line), "modulo T " VERSION " %u %d\n", ticks, kit.ready);
    } else if(listening && !full && now - state > .2) {
      state = now;
      snprintf(line, sizeof(line), "estado\n");
      order = true;   /* (its answer, too, is for the menu) */
    } else {
      order = false;
      pthread_mutex_lock(&saying);
      if(said_out != said_in) strcpy(line, said_lines[said_out % 32]);
      pthread_mutex_unlock(&saying);
    }
    if(!*line) {
      usleep(listening ? 15 * 1000 : 200 * 1000);
      continue;
    }
    bool for_menu = order && strncmp(line, "modulo ", 7);
    int n = exchange(line, answer, sizeof(answer));
    if(n >= 0) heard = now = seconds();
    silent = now - heard > 3;
    if(for_menu) {
      if(strcmp(line, "estado\n")) __atomic_store_n(&ask_full, 0, __ATOMIC_RELEASE);   /* (lost if cheats.c isn't there: the menu says so) */
      if(n > 0) {
        memcpy(inbox, answer, (size_t)n + 1);
        __atomic_store_n(&inbox_full, 1, __ATOMIC_RELEASE);
      }
    } else if(!strncmp(line, "modulo T", 8)) {
      if(n > 0 && !strncmp(answer, "sai", 3)) dead = true;
    } else if(n >= 0) {
      pthread_mutex_lock(&saying);
      said_out++;
      pthread_mutex_unlock(&saying);
    }
    if(n < 0) usleep(300 * 1000);
  }
  /* Never returns: the home screen still goes through this program's code, which now does nothing. */
  for(;;) usleep(1000 * 1000);
}

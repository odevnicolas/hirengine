/* Stands for the home screen (SceShellUI): the real Mono running the made-up classes of tela.cs, 60 frames a second, and a
   made-up controller. SIGUSR1 starts the module in it, as console_ps5.h's put_in does. Orders on the input: "botoes <hex>",
   "camada <n>" (in hexadecimal; 100 more: covered), "parado <0|1>", "ver"; what "ver" shows ends in a line with a dot. SPDX-License-Identifier: GPL-3.0-or-later */
#include <dlfcn.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* Mono's own, whose headers Ubuntu doesn't bring. */
typedef struct MonoDomain MonoDomain; typedef struct MonoAssembly MonoAssembly; typedef struct MonoImage MonoImage; typedef struct MonoClass MonoClass;
typedef struct MonoMethod MonoMethod; typedef struct MonoObject MonoObject;
MonoDomain *mono_jit_init(const char *name);
MonoAssembly *mono_domain_assembly_open(MonoDomain *, const char *path);
MonoImage *mono_assembly_get_image(MonoAssembly *);
MonoClass *mono_class_from_name(MonoImage *, const char *space, const char *name);
MonoMethod *mono_class_get_method_from_name(MonoClass *, const char *name, int count);
MonoObject *mono_object_new(MonoDomain *, MonoClass *);
MonoObject *mono_runtime_invoke(MonoMethod *, void *object, void **args, MonoObject **exception);
uint32_t mono_gchandle_new(MonoObject *, int pinned);
char *mono_string_to_utf8(MonoObject *);
MonoObject *mono_object_to_string(MonoObject *, MonoObject **exception);
void mono_free(void *);

/* The controller, as libScePad has it: `kept`, the game gets no buttons. */
static volatile uint32_t buttons;
static volatile int kept, opens;
int sceUserServiceGetForegroundUser(int *user) { *user = 0x10000001; return 0; }
int scePadOpen(int user, int type, int index, const void *more) { return user == 0x10000001 && !type && !index && !more ? 77 + ++opens : -1; }
int scePadGetHandle(int user, int type, int index) { (void)user; (void)type; (void)index; return -1; }
int scePadClose(int pad) { (void)pad; opens--; return 0; }
int scePadReadState(int pad, uint32_t *data) { (void)pad; memset(data, 0, 120); *data = buttons; return 0; }
int scePadSetForceIntercepted(bool on) { kept = on; return 0; }

static volatile sig_atomic_t modules_due;
static void one_more(int s) { (void)s; modules_due++; }

static void *
module(void *number) {
  char path[64];
  snprintf(path, sizeof(path), "/tmp/modulo-%d.so", (int)(intptr_t)number);
  void *so = dlopen(path, RTLD_NOW | RTLD_LOCAL);
  int (*run)(void) = so ? (int (*)(void))dlsym(so, "module_main") : NULL;
  if(!run) abort();
  ((struct { char mark[16]; int32_t port; } *)dlsym(so, "config"))->port = 8098;
  run();
  abort();   /* (on the console that would end the home screen) */
}

static MonoClass *
class_in(MonoDomain *d, const char *dll, const char *space, const char *name) {
  char path[128];
  snprintf(path, sizeof(path), "/system_ex/common_ex/lib/%s.dll", dll);
  MonoAssembly *a = mono_domain_assembly_open(d, path);
  MonoClass *k = a ? mono_class_from_name(mono_assembly_get_image(a), space, name) : NULL;
  if(!k) abort();
  return k;
}

int
main(void) {
  MonoDomain *d = mono_jit_init("inicio");
  MonoClass *app = class_in(d, "Sce.PlayStation.PUI", "Sce.PlayStation.PUI", "Application");
  MonoClass *layers = class_in(d, "Sce.Vsh.ShellUI.AppSystem", "Sce.Vsh.ShellUI.AppSystem", "LayerManager");
  MonoMethod *update = mono_class_get_method_from_name(app, "Update", 0), *dump = mono_class_get_method_from_name(layers, "Dump", 0);
  MonoMethod *focus = mono_class_get_method_from_name(layers, "Focus", 1);
  MonoObject *self = mono_object_new(d, app), *failed = NULL;
  mono_gchandle_new(self, 1);
  signal(SIGUSR1, one_more);
  setvbuf(stdin, NULL, _IONBF, 0);
  for(int stopped = 0, modules = 0;;) {
    if(!stopped) mono_runtime_invoke(update, self, NULL, &failed);
    if(failed) abort();
    if(modules < modules_due) {
      pthread_t t;
      pthread_create(&t, NULL, module, (void *)(intptr_t)++modules);
    }
    struct pollfd in = {0, POLLIN, 0};
    if(poll(&in, 1, 16) <= 0) continue;
    char line[64], what[16] = "";
    unsigned n = 0;
    if(!fgets(line, sizeof(line), stdin)) return 0;
    sscanf(line, "%15s %x", what, &n);
    if(!strcmp(what, "botoes")) buttons = n;
    if(!strcmp(what, "parado")) stopped = (int)n;
    if(!strcmp(what, "camada")) mono_runtime_invoke(focus, NULL, (void *[]){&n}, NULL);
    if(!strcmp(what, "ver")) {
      MonoObject *shown = mono_runtime_invoke(dump, NULL, NULL, &failed);
      if(failed) fprintf(stderr, "%s\n", mono_string_to_utf8(mono_object_to_string(failed, NULL)));
      if(failed) abort();
      char *text = mono_string_to_utf8(shown);
      printf("K\t%d\t%d\n%s.\n", kept, opens, text);
      fflush(stdout);
      mono_free(text);
    }
  }
}

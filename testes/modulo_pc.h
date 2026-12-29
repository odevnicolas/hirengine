/* On the PC: modulo.c runs in testes/inicio.c, with the real Mono and a made-up controller. SPDX-License-Identifier: GPL-3.0-or-later */
#include <dlfcn.h>

static int
make_writable(uintptr_t at, size_t len) {
  uintptr_t start = at & ~(uintptr_t)4095, end = (at + len + 4095) & ~(uintptr_t)4095;
  return mprotect((void *)start, end - start, PROT_READ | PROT_WRITE | PROT_EXEC);
}

static void *find(const char *library, const char *name) { (void)library; return dlsym(RTLD_DEFAULT, name); }
static void more_rights(void) {}
static void own_rights(void) {}

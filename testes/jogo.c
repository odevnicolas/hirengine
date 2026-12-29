/* A made-up game: coins in the program itself, life and score on the heap, and 48 MB of other numbers around them.
   Orders on the input ("moedas -50"), what it has now on the output. SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>

volatile int coins = 500;
typedef struct { char pad[4096]; volatile float life; volatile double score; volatile short ammo; volatile unsigned char keys; } hero_t;

int
main(void) {
  static volatile int crowd[1 << 20];   /* (volatile: or the compiler leaves them out) */
  volatile int *noise = malloc(48 << 20);
  hero_t *hero = malloc(sizeof(*hero));
  char what[32];
  double by;
  srand(7);
  for(int i = 0; i < 12 << 20; i++) noise[i] = rand() % 1000;
  for(int i = 0; i < 1 << 20; i++) crowd[i] = i % 700;
  /* Set aside and not usable, in the middle of a range of memory. */
  char *hole = mmap(NULL, 64 << 20, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
  if(hole == MAP_FAILED || mprotect(hole + (16 << 20), 16 << 20, PROT_NONE)) return 1;
  hero->life = 87.4f;
  hero->score = 1234.5;
  hero->ammo = 30;
  hero->keys = 7;
  for(;;) {
    printf("%d %.2f %.2f %d %d\n", coins, (double)hero->life, hero->score, hero->ammo, hero->keys);
    fflush(stdout);
    if(scanf("%31s %lf", what, &by) != 2) return 0;
    if(!strcmp(what, "moedas")) coins += (int)by;
    if(!strcmp(what, "vida")) hero->life += (float)by;
    if(!strcmp(what, "pontos")) hero->score += by;
    if(!strcmp(what, "municao")) hero->ammo += (short)by;
    if(!strcmp(what, "chaves")) hero->keys += (unsigned char)by;
    if(!strcmp(what, "ruido")) for(int i = 0; i < 12 << 20; i++) noise[i] = rand() % 1000;
  }
}

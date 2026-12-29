/* modulo.c put into the home screen's process, and seen to while it is there. As Veyra Manager does it, which ran on 14.23.
   Part of cheats.c. SPDX-License-Identifier: GPL-3.0-or-later */

#ifndef MARK
#define MARK    "/system_tmp/hirengine.pid"    /* the home screen's process that has the module: the next copy sent finds it here */
#endif
#define MANAGER "/system_tmp/veyra-manager.pid"   /* Veyra Manager's own mark */
#ifndef SETTLE
#define SETTLE 10   /* seconds a home screen is left alone first */
#define CLOSED 5    /* and after the last game closed */
#define BESIDE 25   /* and after Veyra Manager put its own module there */
#endif

static pthread_mutex_t hearing = PTHREAD_MUTEX_INITIALIZER;
static struct { double heard, moved; unsigned ticks; bool ready, failed, old; } module;   /* under `hearing` */

/* "T <version> <frames> <ready>" every second; "L ..." for the log; "P ..." ready, "E ..." it cannot work. */
static void
heard_module(const char *line, text_t *t) {
  char version[32] = "";
  unsigned ticks = 0;
  int ready = 0;
  if(*line != 'T') {
    note("module %.300s", line);
    if(*line == 'E') {
      pthread_mutex_lock(&hearing);
      module.failed = true;
      pthread_mutex_unlock(&hearing);
    }
    return;
  }
  sscanf(line + 1, " %31s %u %d", version, &ticks, &ready);
  bool old = strcmp(version, VERSION);
  add(t, old ? "sai\n" : "ok\n");
  pthread_mutex_lock(&hearing);
  if(old) module.old = true;
  else {
    module.heard = seconds();
    if(ticks != module.ticks) module.moved = module.heard;
    module.ticks = ticks;
    module.ready = ready;
  }
  pthread_mutex_unlock(&hearing);
}

static int
marked(const char *path) {
  int pid = 0;
  FILE *f = fopen(path, "r");
  if(f && fscanf(f, "%d", &pid) != 1) pid = 0;
  if(f) fclose(f);
  return pid;
}

/* Veyra Manager runs and its module isn't in this home screen yet: it goes first, as it wants the place to itself. */
static bool
manager_due(int pid) {
  struct sockaddr_in to = {.sin_family = AF_INET, .sin_port = htons(MANAGER_PORT), .sin_addr.s_addr = htonl(INADDR_LOOPBACK)};
  if(marked(MANAGER) == pid) return false;
  int s = socket(AF_INET, SOCK_STREAM, 0);
  bool runs = s >= 0 && !connect(s, (struct sockaddr *)&to, sizeof(to));
  if(s >= 0) close(s);
  return runs;
}

static void *
keep_menu(void *unused) {
  int in = marked(MARK), seen = 0, beside = 0, tries = 0;
  bool ours = false, again = false, told = false, asked = false;
  double busy_at = 0, seen_at = 0, beside_at = 0, in_at = seconds(), began = in_at;
  for(; !quitting; usleep(500 * 1000)) {
    double now = seconds();
    int pid = home_pid();
    pthread_mutex_lock(&hearing);
    double heard = module.heard, moved = module.moved;
    unsigned ticks = module.ticks;
    bool ready = module.ready, failed = module.failed, old = module.old;
    pthread_mutex_unlock(&hearing);
    if(pid != seen) {
      seen = pid;
      seen_at = now;
    }
    /* Gone with its home screen; let go, being of another version; or never heard from since this copy started. */
    if(in && (pid != in || old || (!ours && !heard && now - in_at > 15))) {
      note("the module is no longer there: %s", pid != in ? "the home screen restarted" : old ? "another version" : "no answer");
      if(ours && pid != in && now - in_at < 120) tries++;
      unlink(MARK);
      in = 0;
      ours = again = false;
      pthread_mutex_lock(&hearing);
      memset(&module, 0, sizeof(module));
      pthread_mutex_unlock(&hearing);
      seen_at = now;
      continue;
    }
    if(app_in_front()) busy_at = now;
    if(in) {
      menu_is = failed ? 2 : ready;
      if(ready && !told) {
        told = true;
        show("hirEngine is on! In a game, hold L3 + R3 for 1 second to open the menu.");
      }
      if(failed && !told) {
        told = true;
        show("hirEngine: the menu found no way into this PS5's home screen. Please report it with the file /data/hirengine/log.txt.");
      }
      if(!ours || failed) continue;
      /* Not let go of, perhaps (LiveShell Engine met this): once more. */
      if(!heard && !again && now - in_at > 6) {
        again = true;
        note("no answer: let go again");
        let_go(in);
      }
      /* Frozen by the module, early on: ended, so that the console starts a clean one. */
      if(now - in_at < 90 && now - (moved > in_at ? moved : in_at) > (ticks ? 15 : 30) && !app_in_front()) {
        note("the home screen stopped at frame %u: ended", ticks);
        end_home(in);
        usleep(3000 * 1000);
      }
      continue;
    }
    if(pid <= 0) continue;
    if(marked(MANAGER) == pid && beside != pid) {
      beside = pid;
      beside_at = now;
    }
    if(tries >= 2) {
      menu_is = 2;
      if(!told) show("hirEngine: couldn't get into the home screen. Restart the PS5 and send it again.");
      told = true;
      continue;
    }
    if(running || (installing && now - began < 60)) continue;   /* (a search has this program's identity changed; the system's installer, the home screen busy) */
    menu_is = app_in_front() ? 3 : 0;
    if(menu_is) {
      if(!asked) show("hirEngine: close the game for a few seconds so that the menu can be turned on.");
      asked = true;
      continue;
    }
    if(now - busy_at < CLOSED || now - seen_at < SETTLE || (beside == pid && now - beside_at < BESIDE)) continue;
    if(now - (busy_at > seen_at ? busy_at : seen_at) < 90 && manager_due(pid)) continue;   /* (it may have given up) */
    if(!home_ready(pid) && now - seen_at < 60) continue;
    FILE *f = fopen(MARK, "w");
    if(f) {
      fprintf(f, "%d", pid);
      fclose(f);
    }
    pthread_mutex_lock(&hearing);
    memset(&module, 0, sizeof(module));   /* (what an older one, told to end, had said) */
    pthread_mutex_unlock(&hearing);
    const char *why = put_in(pid);
    note("entry into the home screen %d: %s", pid, why ? why : "ok");
    if(why) {
      unlink(MARK);
      tries++;
      seen_at = now;   /* (some time before trying again) */
      continue;
    }
    in = pid;
    ours = true;
    in_at = seconds();
  }
  return unused;
}

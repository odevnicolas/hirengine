// The app's engine starter by itself, for app_teste.py: says each state it is in; a line "x" is the button.
// SPDX-License-Identifier: GPL-3.0-or-later
#include "../app/motor.hpp"
#include <cstdio>
#include <fstream>
#include <iterator>

int main(int, char **argv)
{
    static const char *const names[] = {"looking", "starting", "entering", "on", "close_game", "no_menu", "no_loader", "failed", "off"};
    std::ifstream elf(argv[1], std::ios::binary);
    static motor::Motor engine(std::string(std::istreambuf_iterator<char>(elf), {}));
    pthread_t reader;
    pthread_create(&reader, nullptr, [](void *) -> void * { for (int c; (c = std::getchar()) != EOF;) if (c == 'x') engine.press(); _exit(0); }, nullptr);
    engine.start();
    for (std::string before;; usleep(20000))
    {
        const motor::View v = engine.view();
        const std::string now = names[static_cast<int>(v.state)] + ("|" + v.game);
        if (now != before)
            std::printf("%s\n", now.c_str()), std::fflush(stdout);
        before = now;
    }
}

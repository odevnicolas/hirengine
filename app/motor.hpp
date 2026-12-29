// hirEngine's app: finds out whether hirEngine (cheats.c) is on, and turns it on by giving its .elf, which the app carries, to
// the console's ELF loader; so nothing has to be sent from outside. Only sockets and a thread: testes/app_teste.py runs it on the PC.
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <arpa/inet.h>
#include <atomic>
#include <cstdlib>
#include <mutex>
#include <netinet/in.h>
#include <pthread.h>
#include <string>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#include <utility>

namespace motor
{

enum class State
{
    looking,
    starting,   // given to the loader, not answering yet
    entering,   // on; its menu is on the way into the home screen
    on,
    close_game, // on; the menu can only go in with no game open
    no_menu,    // on; the menu could not go in
    no_loader,
    failed,
    off,
};

struct View
{
    State state = State::looking;
    std::string game; // the one open now
};

class Motor
{
  public:
    explicit Motor(std::string elf) : elf_(std::move(elf))
    {
    }

    bool start()
    {
        pthread_attr_t attributes;
        pthread_attr_init(&attributes);
        pthread_attr_setstacksize(&attributes, 512u << 10);
        pthread_t thread;
        const bool made = pthread_create(&thread, &attributes, [](void *self) -> void * { static_cast<Motor *>(self)->run(); return nullptr; }, this) == 0;
        if (made)
            pthread_detach(thread);
        pthread_attr_destroy(&attributes);
        return made;
    }

    View view() const
    {
        const std::lock_guard<std::mutex> hold(lock_);
        return view_;
    }

    // Off when it is on, on when it is off.
    void press()
    {
        pressed_ = true;
    }

    static bool busy(State s)
    {
        return s == State::looking || s == State::starting;
    }
    static bool is_on(State s)
    {
        return s == State::entering || s == State::on || s == State::close_game || s == State::no_menu;
    }

  private:
    static constexpr int kPort = 8098, kLoader = 9021;
#ifdef MSG_NOSIGNAL
    static constexpr int kSendFlags = MSG_NOSIGNAL;
#else
    static constexpr int kSendFlags = 0;
#endif

    // A connection to this same console, or -1.
    static int reach(int port, int patience)
    {
        const int s = socket(AF_INET, SOCK_STREAM, 0);
        if (s < 0)
            return -1;
        const timeval wait{patience, 0};
        setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &wait, sizeof(wait));
        setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, &wait, sizeof(wait));
#ifdef SO_NOSIGPIPE
        const int one = 1;
        setsockopt(s, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof(one));
#endif
        sockaddr_in to{};
        to.sin_family = AF_INET;
        to.sin_port = htons(static_cast<std::uint16_t>(port));
        to.sin_addr.s_addr = htonl(0x7f000001);
        if (connect(s, reinterpret_cast<const sockaddr *>(&to), sizeof(to)) == 0)
            return s;
        close(s);
        return -1;
    }

    static bool send_all(int s, const std::string &data)
    {
        for (std::size_t at = 0; at < data.size();)
        {
            const ssize_t n = send(s, data.data() + at, data.size() - at, kSendFlags);
            if (n <= 0)
                return false;
            at += static_cast<std::size_t>(n);
        }
        return true;
    }

    // What hirEngine answers, "" when it is off.
    static std::string ask(const char *line)
    {
        std::string all;
        const int s = reach(kPort, 5);
        if (s < 0)
            return all;
        char piece[4096];
        if (send_all(s, line))
            for (ssize_t n; (n = recv(s, piece, sizeof(piece), 0)) > 0 && all.size() < (1u << 20);)
                all.append(piece, static_cast<std::size_t>(n));
        close(s);
        return all;
    }

    // From the lines "M <menu>" and "J <pid> <readable> <name>" (cheats.c: tell_state).
    static View read(const std::string &all)
    {
        View v;
        const std::size_t m = all.find("M\t"), j = all.find("\nJ\t");
        const int menu = m == 0 ? std::atoi(all.c_str() + 2) : 1;
        v.state = menu == 0 ? State::entering : menu == 2 ? State::no_menu : menu == 3 ? State::close_game : State::on;
        if (j != std::string::npos && std::atoi(all.c_str() + j + 3) > 0)
        {
            const std::size_t end = all.find('\n', j + 1), readable = all.find('\t', j + 3), name = readable < end ? all.find('\t', readable + 1) : end;
            if (name < end)
                v.game = all.substr(name + 1, end - name - 1);
        }
        return v;
    }

    void show(View v)
    {
        const std::lock_guard<std::mutex> hold(lock_);
        view_ = std::move(v);
    }

    void turn_on()
    {
        show({State::starting, {}});
        const int s = elf_.empty() ? -1 : reach(kLoader, 20);
        if (s < 0)
            return show({elf_.empty() ? State::failed : State::no_loader, {}});
        bool up = send_all(s, elf_);
        shutdown(s, SHUT_WR); // (some loaders read up to the end)
        for (int i = 0; up && i < 60; ++i)
        {
            usleep(500 * 1000);
            const std::string answer = ask("estado\n");
            if (!answer.empty())
            {
                close(s);
                return show(read(answer));
            }
        }
        close(s);
        show({State::failed, {}});
    }

    void turn_off()
    {
        ask("sair\n");
        for (int i = 0; i < 40 && !ask("estado\n").empty(); ++i)
            usleep(250 * 1000);
        show({State::off, {}});
    }

    [[noreturn]] void run()
    {
        // By itself only when the app opens: later on, silence may be a newer copy taking this one's place.
        bool first = true;
        for (int silent = 0;; usleep(500 * 1000))
        {
            const bool on = is_on(view().state);
            if (pressed_.exchange(false))
            {
                on ? turn_off() : turn_on();
                silent = 0;
                continue;
            }
            const std::string answer = ask("estado\n");
            if (!answer.empty())
            {
                show(read(answer));
                silent = 0;
                first = false;
            }
            else if (first && ++silent >= 3)
            {
                first = false;
                turn_on();
            }
            else if (on && ++silent >= 30)
                show({State::off, {}});
        }
    }

    std::string elf_;
    std::atomic<bool> pressed_{false};
    mutable std::mutex lock_;
    View view_;
};

} // namespace motor

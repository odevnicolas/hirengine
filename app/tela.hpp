// The app's one screen, in the menu's own looks (menu.h). SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "motor.hpp"

#include "gfx/draw_list.hpp"
#include "ui/fonts.hpp"
#include "ui/glyphs.hpp"

namespace tela
{

using namespace hui;
using gfx::Color;

struct Words
{
    const char *title, *detail, *button;
    std::uint32_t colour;
};

inline Words words(motor::State state)
{
    constexpr std::uint32_t green = 0x63e08b, blue = 0x0099ff, yellow = 0xffc62e, grey = 0x8a94a3;
    switch (state)
    {
    case motor::State::looking:
        return {"Um momento…", "Vendo se o hirEngine já está ligado.", nullptr, blue};
    case motor::State::starting:
        return {"Ligando o hirEngine…", "Leva alguns segundos.", nullptr, blue};
    case motor::State::entering:
        return {"Preparando o menu…", "Espere o aviso “hirEngine ligado!” antes de abrir o jogo. Leva até 1 minuto.", nullptr, blue};
    case motor::State::on:
        return {"hirEngine ligado", "Pode fechar este app e abrir o jogo: ele continua ligado.", "Desligar", green};
    case motor::State::close_game:
        return {"Feche o jogo", "O menu só pode ser ligado sem nenhum jogo aberto. Feche o jogo e espere o aviso “hirEngine ligado!”.", nullptr, yellow};
    case motor::State::no_menu:
        return {"O menu não ligou", "Reinicie o PS5, faça o desbloqueio e abra este app de novo.", "Desligar", yellow};
    case motor::State::no_loader:
        return {"O PS5 não está desbloqueado", "O carregador de ELF (porta 9021) não respondeu. Faça o desbloqueio e tente de novo.", "Tentar de novo", yellow};
    case motor::State::failed:
        return {"O hirEngine não ligou", "Tente de novo. Se não der certo, reinicie o PS5 e faça o desbloqueio outra vez.", "Tentar de novo", yellow};
    case motor::State::off:
        break;
    }
    return {"hirEngine desligado", "Nenhum cheat está valendo.", "Ligar", grey};
}

// On a screen of 1920 by 1080; `banner`: its texture.
inline void draw(gfx::DrawList &list, const ui::Fonts &fonts, std::uint32_t banner, const motor::View &view, float time)
{
    constexpr float x = 200, w = 1520, pad = 40;
    const Color white = Color::rgb(0xffffff), soft = Color::rgb(0xb4bcc8), blue = Color::rgb(0x0099ff), black = Color::rgb(0x000000, 0.95f), shade = Color::rgb(0x0b1119, 0.92f);
    const Words say = words(view.state);
    const Color colour = Color::rgb(say.colour);

    list.gradient_rect({0, 0, 1920, 1080}, 0, Color::rgb(0x061626), Color::rgb(0x020408));
    float y = 60;
    list.image(banner, {x, y, w, w / 4}, gfx::kFullUv, white);
    y += w / 4;

    list.rounded_rect({x, y, w, 60}, 0, black);
    ui::text(list, fonts.semibold, "CHEATS PARA QUALQUER JOGO OFFLINE", x + pad, y + 39, 24, blue);
    if (!view.game.empty())
        ui::text(list, fonts.regular, fonts.regular.font->fit(view.game, 24, 700), x + w - pad, y + 39, 24, soft, gfx::Align::right);
    y += 60;

    list.rounded_rect({x, y, w, 150}, 0, shade);
    list.rounded_rect({x, y, 8, 150}, 0, colour);
    if (motor::Motor::busy(view.state) || view.state == motor::State::entering)
        list.arc(x + 82, y + 75, 26, 7, time * 5.0f, 4.2f, colour);
    else
    {
        list.circle(x + 82, y + 75, 26, colour.with_alpha(0.25f));
        list.circle(x + 82, y + 75, 14, colour);
    }
    ui::text(list, fonts.semibold, say.title, x + 140, y + 66, 42, white);
    ui::text(list, fonts.regular, say.detail, x + 140, y + 112, 27, soft);
    y += 150;

    static constexpr const char *steps[] = {"Abra um jogo", "Segure L3 + R3 por 1 segundo: o menu abre por cima do jogo", "Busque um valor, escolha o resultado e mude"};
    list.rounded_rect({x, y, w, 230}, 0, black);
    for (int i = 0; i < 3; ++i)
    {
        const float middle = y + 45 + 70 * static_cast<float>(i);
        const char number[] = {static_cast<char>('1' + i), 0};
        list.circle(x + 82, middle, 24, blue);
        ui::text(list, fonts.semibold, number, x + 82, middle + 10, 28, white, gfx::Align::center);
        ui::text(list, fonts.regular, steps[i], x + 140, middle + 10, 29, white);
    }

    if (say.button != nullptr)
    {
        const ui::Hint hint{ui::Button::cross, say.button};
        ui::draw_hints(list, fonts, ui::GlyphStyle::dark(), &hint, 1, x + w, true);
    }
}

} // namespace tela

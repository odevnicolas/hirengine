// hirEngine's app, among the console's media apps: opening it turns hirEngine on (motor.hpp) and says how it is (tela.hpp). Here,
// the console's side: display, controller and sounds. After Veyra Manager's, which is after the Themes App of PS5 Themes by Blaze414.
// SPDX-License-Identifier: GPL-3.0-or-later

#include "motor.hpp"
#include "tela.hpp"

#include "audio/cues.hpp"
#include "audio/mixer.hpp"
#include "core/input.hpp"
#include "core/save_file.hpp"
#include "gfx/renderer.hpp"
#include "platform/ps5/audio_out.hpp"
#include "platform/ps5/display_egl.hpp"
#include "platform/ps5/pad.hpp"
#include "platform/ps5/system.hpp"
#include "third_party/stb/stb_image.h" // built by the kit

#include <GL/glcorearb.h>

#include <span>
#include <string>

using namespace hui;

namespace
{

std::string file(const char *name)
{
    std::string data;
    if (!save::read_file(std::string("/app0/assets/") + name, &data))
        sys::log("[HIR] could not read %s", name);
    return data;
}

[[noreturn]] void give_up(const char *what)
{
    sys::log("[HIR] fatal: %s", what);
    sys::park();
}

[[noreturn]] void run()
{
    static ps5::Display display;
    static gfx::Renderer renderer;
    static gfx::Font regular, semibold;
    static ps5::Pad pad;
    static audio::Mixer mixer;
    static ps5::AudioOut audio_out;
    static audio::SoundBank sounds;
    static InputTracker tracker;
    static gfx::DrawList scene;
    static motor::Motor engine(file("hirEngine.elf"));
    static const std::string regular_data = file("fonts/inter-regular.huifont"), semibold_data = file("fonts/inter-semibold.huifont"), picture = file("banner.png");

    engine.start(); // first of all: it is what the app is opened for
    if (!display.open(1920, 1080))
        give_up("the display");
    if (!renderer.init() || !regular.load(regular_data) || !semibold.load(semibold_data))
        give_up("the renderer or the fonts");
    ui::Fonts fonts;
    fonts.regular = fonts.mono = fonts.pixel = fonts.hand = fonts.serif = {&regular, renderer.batch().create_font_texture(regular)};
    fonts.semibold = fonts.display = {&semibold, renderer.batch().create_font_texture(semibold)};
    int width = 1, height = 1, channels = 0;
    static const std::uint8_t dark[4] = {0, 0, 0, 255};
    stbi_uc *pixels = stbi_load_from_memory(reinterpret_cast<const stbi_uc *>(picture.data()), static_cast<int>(picture.size()), &width, &height, &channels, 4);
    const std::uint32_t banner = pixels ? renderer.batch().create_texture(width, height, pixels) : renderer.batch().create_texture(1, 1, dark);
    stbi_image_free(pixels);
    pad.open();
    sounds.load("/app0/assets/audio/sfx");
    mixer.set_bus_gain(audio::Bus::ui, 0.49f);
    audio_out.start(mixer);

    const std::int64_t first = sys::monotonic_us();
    motor::State before = motor::State::looking;
    bool splash = true;
    PadSample samples[64];
    for (;;)
    {
        const std::int64_t now = sys::monotonic_us();
        const std::size_t count = pad.read(samples);
        const InputFrame input = tracker.update(std::span<const PadSample>(samples, count), static_cast<std::uint64_t>(now));
        const motor::View view = engine.view();
        const auto play = [&](audio::Cue cue) { audio::CueEvent event{}; event.cue = cue; sounds.play(mixer, audio::SoundSet::glass, event); };
        if (input.is_pressed(Action::confirm) && tela::words(view.state).button != nullptr)
        {
            play(audio::Cue::select);
            engine.press();
        }
        if (view.state != before)
        {
            if (view.state == motor::State::on)
                play(audio::Cue::notify);
            else if (tela::words(view.state).button != nullptr && view.state != motor::State::off)
                play(audio::Cue::error);
            sys::log("[HIR] state %d", static_cast<int>(view.state));
            before = view.state;
        }
        scene.clear();
        tela::draw(scene, fonts, banner, view, static_cast<float>(now - first) / 1e6f);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glViewport(0, 0, display.width(), display.height());
        renderer.begin();
        renderer.backdrop({});
        renderer.draw(scene);
        renderer.present(0, display.width(), display.height());
        if (!display.swap())
            give_up(ps5::egl_error_name(display.last_error()));
        if (splash)
            sys::hide_splash_screen();
        splash = false;
    }
}

} // namespace

int main()
{
    sys::log("[HIR] entry");
    run(); // never returns: closing is the system's (PS button)
}

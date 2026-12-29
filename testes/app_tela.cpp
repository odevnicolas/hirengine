// The Media app's screen drawn on the PC in each state (test.sh tela), and that its texts fit. After Veyra Manager's host/shots.cpp, which
// is after PS5 Themes' by Blaze414. SPDX-License-Identifier: GPL-3.0-or-later
//   tela <fonts> <banner.png> <out>
#include "../app/tela.hpp"

#include "core/save_file.hpp"
#include "gfx/renderer.hpp"

#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GL/glcorearb.h>

#include "third_party/stb/stb_image.h"
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "third_party/stb/stb_image_write.h"

#include <cstdio>
#include <string>
#include <vector>

using namespace hui;

int main(int argc, char **argv)
{
    if (argc != 4)
        return 2;
    const std::string fonts_dir = argv[1], out = argv[3];
    auto get = reinterpret_cast<PFNEGLGETPLATFORMDISPLAYEXTPROC>(eglGetProcAddress("eglGetPlatformDisplayEXT"));
    EGLDisplay display = get(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, nullptr);
    const EGLint attributes[] = {EGL_CONTEXT_MAJOR_VERSION, 4, EGL_CONTEXT_MINOR_VERSION, 5, EGL_CONTEXT_OPENGL_PROFILE_MASK, EGL_CONTEXT_OPENGL_CORE_PROFILE_BIT, EGL_NONE};
    if (!eglInitialize(display, nullptr, nullptr) || !eglBindAPI(EGL_OPENGL_API) ||
        !eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, eglCreateContext(display, EGL_NO_CONFIG_KHR, EGL_NO_CONTEXT, attributes)))
        return 1;
    gfx::Renderer renderer;
    std::string a, b;
    gfx::Font regular, semibold;
    if (!renderer.init() || !save::read_file(fonts_dir + "/inter-regular.huifont", &a) || !regular.load(a) || !save::read_file(fonts_dir + "/inter-semibold.huifont", &b) || !semibold.load(b))
        return 1;
    ui::Fonts fonts;
    fonts.regular = fonts.mono = fonts.pixel = fonts.hand = fonts.serif = {&regular, renderer.batch().create_font_texture(regular)};
    fonts.semibold = fonts.display = {&semibold, renderer.batch().create_font_texture(semibold)};
    int w = 0, h = 0, channels = 0;
    std::string file;
    save::read_file(argv[2], &file);
    stbi_uc *pixels = stbi_load_from_memory(reinterpret_cast<const stbi_uc *>(file.data()), static_cast<int>(file.size()), &w, &h, &channels, 4);
    if (!pixels || w != 4 * h)
        return 1;
    const std::uint32_t banner = renderer.batch().create_texture(w, h, pixels);
    constexpr int width = 1920, height = 1080;
    GLuint framebuffer = 0, colour = 0;
    glGenFramebuffers(1, &framebuffer);
    glGenRenderbuffers(1, &colour);
    glBindRenderbuffer(GL_RENDERBUFFER, colour);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, width, height);
    glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, colour);

    int bad = 0;
    for (int s = 0; s <= static_cast<int>(motor::State::off); ++s)
    {
        const motor::View view{static_cast<motor::State>(s), s == static_cast<int>(motor::State::on) ? "Meu jogo de teste" : ""};
        const tela::Words say = tela::words(view.state);
        if (fonts.semibold.measure(say.title, 42) > 1340 || fonts.regular.measure(say.detail, 27) > 1340)
            std::printf("too long: %s\n", say.detail), bad = 1;
        gfx::DrawList list;
        tela::draw(list, fonts, banner, view, 0.4f);
        glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
        glViewport(0, 0, width, height);
        renderer.begin();
        renderer.backdrop({});
        renderer.draw(list);
        renderer.present(framebuffer, width, height);
        std::vector<unsigned char> seen(width * height * 4);
        glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, seen.data());
        for (std::size_t i = 3; i < seen.size(); i += 4)
            seen[i] = 255;
        stbi_flip_vertically_on_write(1);
        bad |= !stbi_write_png((out + "/app-" + std::to_string(s) + ".png").c_str(), width, height, 4, seen.data(), width * 4);
    }
    std::printf("%s\n", bad ? "FAILED" : "the app's screen: drawn, everything fits");
    std::fflush(stdout);
    _exit(bad);
}

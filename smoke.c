/* SPDX-License-Identifier: GPL-2.0-or-later */
#define _GNU_SOURCE
#include "libretro.h"
#include <EGL/egl.h>
#include <EGL/eglext.h>
#define GL_GLEXT_PROTOTYPES
#include <GL/gl.h>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static struct retro_hw_render_callback hw;
static unsigned runs, pictures, red_pictures;
static size_t audio_frames;
static const char *save;
static const char *frameskip = "0";
static const char *renderer;
static bool gles, rice_skip;
static unsigned context_requests;
static bool ext_framebuffer_requested;
static unsigned colored_pictures;
static GLuint target, color, depth;

static uintptr_t framebuffer(void) { return target; }
static retro_proc_address_t proc(const char *name)
{
    if (!strcmp(name, "glBindFramebufferEXT")) ext_framebuffer_requested = true;
    return eglGetProcAddress(name);
}
static bool environment(unsigned command, void *data)
{
    switch (command) {
        case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY:
            *(const char **)data = save;
            return true;
        case RETRO_ENVIRONMENT_SET_VARIABLES:
            return true;
        case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT:
            return *(const enum retro_pixel_format *)data == RETRO_PIXEL_FORMAT_XRGB8888;
        case RETRO_ENVIRONMENT_SET_HW_SHARED_CONTEXT:
            /* This harness has only one context; exercise the unsupported fallback. */
            return false;
        case RETRO_ENVIRONMENT_GET_CAN_DUPE:
            *(bool *)data = true;
            return true;
        case RETRO_ENVIRONMENT_GET_VARIABLE: {
            struct retro_variable *option = data;
            if (!strcmp(option->key, "fz_frameskip")) option->value = frameskip;
            else if (!strcmp(option->key, "fz_renderer")) option->value = renderer ? renderer : "GLideN64";
            else if (!strcmp(option->key, "fz_rice_skip_frame"))
                option->value = rice_skip ? "enabled" : "disabled";
            else return false;
            return true;
        }
        case RETRO_ENVIRONMENT_SET_HW_RENDER: {
            ++context_requests;
            enum retro_hw_context_type expected = !renderer ? RETRO_HW_CONTEXT_OPENGL_CORE :
                gles ? RETRO_HW_CONTEXT_OPENGLES2 : RETRO_HW_CONTEXT_OPENGL;
            if (((struct retro_hw_render_callback *)data)->context_type != expected) return false;
            hw = *(struct retro_hw_render_callback *)data;
            assert(hw.version_major == (renderer ? 2 : 3));
            assert(hw.version_minor == (!renderer ? 3 : !gles));
            ((struct retro_hw_render_callback *)data)->get_proc_address = proc;
            ((struct retro_hw_render_callback *)data)->get_current_framebuffer = framebuffer;
            return true;
        }
        default:
            return false;
    }
}

static void video(const void *data, unsigned w, unsigned h, size_t pitch)
{
    (void)pitch;
    assert(w == 640 && h == 480);
    ++runs;
    if (data == RETRO_HW_FRAME_BUFFER_VALID) {
        unsigned char pixel[4] = {0};
        GLint old_target;
        GLenum binding = renderer ? GL_FRAMEBUFFER_BINDING : GL_READ_FRAMEBUFFER_BINDING;
        GLenum framebuffer_type = renderer ? GL_FRAMEBUFFER : GL_READ_FRAMEBUFFER;
        glGetIntegerv(binding, &old_target);
        glBindFramebuffer(framebuffer_type, target);
        ++pictures;
        glReadPixels(320, 240, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel);
        if (pixel[0] || pixel[1] || pixel[2]) ++colored_pictures;
        glBindFramebuffer(framebuffer_type, old_target);
        if (pixel[0] > 180 && pixel[1] < 50 && pixel[2] < 50) ++red_pictures;
    }
}
static size_t audio(const int16_t *data, size_t frames)
{
    (void)data;
    audio_frames += frames;
    return frames;
}

static void word(unsigned char *rom, unsigned offset, uint32_t value)
{
    for (unsigned i = 0; i < 4; ++i) rom[offset + i] = value >> (24 - 8 * i);
}

/* A homebrew cartridge that writes a red framebuffer and programs the VI. */
static void make_cartridge(unsigned char *rom)
{
    word(rom, 0, 0x80371240);
    word(rom, 8, 0x80000400);
    memcpy(rom + 32, "FZ LIBRETRO TEST    ", 20);
    rom[0x3e] = 'E';

    /* Start once the HLE IPL has copied boot code to the RSP data memory. */
    unsigned pc = 0x40;
    /* The native HLE boot maps ROM offset 0x40 to A4000040. Jump to cart code. */
    const uint32_t cart[] = {0x3c08b000, 0x35081000, 0x01000008, 0};
    for (unsigned i = 0; i < sizeof(cart)/sizeof(cart[0]); ++i, pc += 4) word(rom, pc, cart[i]);
    pc = 0x1000;
    const uint32_t fill[] = {
        0x3c08a010, 0x3c09f801, 0x3529f801, 0x3c0a0002, 0x354a5800,
        0xad090000, 0x254afffc, 0x1540fffd, 0x25080004, 0x3c08a440,
    };
    for (unsigned i = 0; i < sizeof(fill)/sizeof(fill[0]); ++i, pc += 4) word(rom, pc, fill[i]);
    const uint32_t regs[] = {
        0x3202, 0x100000, 320, 2, 0, 0x3e52239, 525, 3093,
        0xc150c15, 0x6c02ec, 0x2501ff, 0xe0204, 0x200, 0x400,
    };
    for (unsigned i = 0; i < sizeof(regs)/sizeof(regs[0]); ++i) {
        word(rom, pc, 0x3c090000 | (regs[i] >> 16));
        word(rom, pc + 4, 0x35290000 | (regs[i] & 65535));
        word(rom, pc + 8, 0xad090000 | (i * 4));
        pc += 12;
    }
    const uint32_t play_audio[] = {
        0x3c08a450, 0x240905dc, 0xad090010, 0x24090001, 0xad090008,
        0x3c090010, 0xad090000, 0x24090400, 0xad090004, 0x1000ffff, 0,
    };
    for (unsigned i = 0; i < sizeof(play_audio)/sizeof(play_audio[0]); ++i, pc += 4)
        word(rom, pc, play_audio[i]);
}

int main(int argc, char **argv)
{
    assert(argc == 2 || argc == 5 || argc == 6);
    save = argv[1];
    renderer = argc >= 5 ? argv[2] : NULL;
    gles = renderer && !strcmp(argv[4], "gles");
    EGLDisplay display = eglGetPlatformDisplay(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, NULL);
    assert(display != EGL_NO_DISPLAY && eglInitialize(display, NULL, NULL));
    assert(eglBindAPI(gles ? EGL_OPENGL_ES_API : EGL_OPENGL_API));
    const EGLint format[] = {EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_RENDERABLE_TYPE,
                             gles ? EGL_OPENGL_ES2_BIT : EGL_OPENGL_BIT,
                             EGL_RED_SIZE, 8, EGL_DEPTH_SIZE, 24, EGL_NONE};
    EGLConfig config;
    EGLint count;
    assert(eglChooseConfig(display, format, &config, 1, &count) && count);
    const EGLint format_context[] = {EGL_CONTEXT_MAJOR_VERSION, 3, EGL_CONTEXT_MINOR_VERSION, 3,
        EGL_CONTEXT_OPENGL_PROFILE_MASK, EGL_CONTEXT_OPENGL_CORE_PROFILE_BIT, EGL_NONE};
    const EGLint gles_context[] = {EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE};
    const EGLint compat_context[] = {EGL_CONTEXT_MAJOR_VERSION, 2, EGL_CONTEXT_MINOR_VERSION, 1, EGL_NONE};
    EGLContext context = eglCreateContext(display, config, EGL_NO_CONTEXT,
                                           gles ? gles_context : renderer ? compat_context : format_context);
    const EGLint dimensions[] = {EGL_WIDTH, 640, EGL_HEIGHT, 480, EGL_NONE};
    EGLSurface surface = eglCreatePbufferSurface(display, config, dimensions);
    assert(eglMakeCurrent(display, surface, surface, context));
    printf("Context: %s / %s\n", glGetString(GL_VERSION), glGetString(GL_RENDERER));
    glGenFramebuffers(1, &target);
    glBindFramebuffer(GL_FRAMEBUFFER, target);
    glGenRenderbuffers(1, &color);
    glBindRenderbuffer(GL_RENDERBUFFER, color);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, 640, 480);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, color);
    glGenRenderbuffers(1, &depth);
    glBindRenderbuffer(GL_RENDERBUFFER, depth);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, 640, 480);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, depth);
    assert(glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE);

    retro_set_environment(environment);
    retro_set_video_refresh(video);
    retro_set_audio_sample_batch(audio);
    retro_init();
    const unsigned renderer_test_frames = argc == 6 ? (unsigned)strtoul(argv[5], NULL, 10) : 36;
    assert(renderer_test_frames > 0);
    if (renderer) {
        const size_t capacity = 64 * 1024 * 1024;
        void *rom = malloc(capacity);
        FILE *file = fopen(argv[3], "rb");
        assert(rom && file);
        struct retro_game_info game = {.data = rom, .size = fread(rom, 1, capacity, file)};
        assert(game.size && fgetc(file) == EOF && !ferror(file) && fclose(file) == 0);
        unsigned rice_full_speed_pictures = 0;
        for (unsigned attempt = 0; attempt < 2; ++attempt) {
            rice_skip = attempt == 1 && !strcmp(renderer, "Rice");
            unsigned old_colored = colored_pictures;
            glBindFramebuffer(GL_FRAMEBUFFER, target);
            glDisable(GL_SCISSOR_TEST);
            glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
            glClearColor(0, 0, 0, 1);
            glClear(GL_COLOR_BUFFER_BIT);
            unsigned old_requests = context_requests;
            assert(retro_load_game(&game));
#if defined(__aarch64__)
            assert(context_requests - old_requests == (gles ? 1 : 2));
#else
            assert(context_requests - old_requests == (gles ? 2 : 1));
#endif
            ext_framebuffer_requested = false;
            hw.context_reset();
            const char *extension_override = getenv("MESA_EXTENSION_OVERRIDE");
            if (extension_override && strstr(extension_override, "-GL_ARB_framebuffer_object"))
                assert(ext_framebuffer_requested);
            for (unsigned i = 0; i < renderer_test_frames; ++i) retro_run();
            size_t size = retro_serialize_size();
            void *state = malloc(size);
            assert(state && retro_serialize(state, size));
            assert(retro_unserialize(state, size));
            free(state);
            retro_unload_game();
            unsigned shown = colored_pictures - old_colored;
            printf("%s%s: %u frames with color\n", renderer,
                   rice_skip ? " (native frameskip enabled)" : "", shown);
            assert(glIsFramebuffer(target));
            assert(shown > 0);
            if (!strcmp(renderer, "Rice")) {
                if (rice_skip && argc == 5) assert(shown < rice_full_speed_pictures);
                else rice_full_speed_pictures = shown;
            }
        }
        free(rom);
    }
    for (unsigned attempt = 0; !renderer && attempt < 2; ++attempt) {
        frameskip = attempt == 0 ? "0" : "1";
        unsigned previous_pictures = pictures, previous_red = red_pictures;
        size_t previous_audio = audio_frames;
        unsigned char rom[8192] = {0};
        make_cartridge(rom);
        struct retro_game_info game = {.data = rom, .size = sizeof(rom)};
        assert(retro_load_game(&game));
        hw.context_reset();
        for (unsigned i = 0; i < 12; ++i) retro_run();
        size_t state_size = retro_serialize_size();
        void *state = malloc(state_size);
        assert(state && retro_serialize(state, state_size));
        assert(!retro_unserialize(state, 5));
        retro_reset();
        retro_run();
        assert(retro_unserialize(state, state_size));
        retro_run();
        free(state);
        retro_unload_game();
        assert(glIsFramebuffer(target));
        unsigned expected_pictures = attempt == 0 ? 14 : 7;
        assert(pictures - previous_pictures == expected_pictures);
        assert(red_pictures - previous_red == expected_pictures);
        assert(audio_frames > previous_audio);
    }
    retro_deinit();
    glDeleteFramebuffers(1, &target);
    glDeleteRenderbuffers(1, &color);
    glDeleteRenderbuffers(1, &depth);
    eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
    eglDestroySurface(display, surface);
    eglDestroyContext(display, context);
    eglTerminate(display);
    printf("Libretro video callbacks: %u, new frames sent: %u, red frames: %u, stereo samples: %zu\n",
           runs, pictures, red_pictures, audio_frames);
    assert(renderer ? runs == 2 * renderer_test_frames : runs == 28 && red_pictures > 0 && audio_frames > 0);
}

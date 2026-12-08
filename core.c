/* SPDX-License-Identifier: GPL-2.0-or-later */
#define _GNU_SOURCE
#define M64P_CORE_PROTOTYPES
#include "bridge.h"
#include "m64p_common.h"
#include "m64p_config.h"
#include "m64p_frontend.h"
#include "m64p_plugin.h"
#include <dlfcn.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/mman.h>
#include <unistd.h>
#include <ucontext.h>

#define WIDTH 640
#define HEIGHT 480
#define STACK_SIZE (8 * 1024 * 1024)
#define STATE_SIZE (18 * 1024 * 1024)

extern void FzSetViCallback(void (*callback)(void));
extern int FzSaveStateFile(const char *path);
static retro_environment_t environment;
static retro_video_refresh_t video;
static retro_audio_sample_batch_t audio;
static retro_audio_sample_t single_sample;
static retro_input_poll_t poll_input;
static struct fz_input input = {.devices = {RETRO_DEVICE_JOYPAD}};
static struct retro_hw_render_callback hardware;
static ucontext_t frontend_context, native_context;
static void *stack, *native_library;
static bool ready, running, finished, opened, started, presented;
static unsigned region;
static bool legacy_graphics;
static void (*bind_framebuffer)(unsigned, unsigned);
static void (*get_integer)(unsigned, int *);
enum { GL_FRAMEBUFFER_TARGET = 0x8D40, GL_FRAMEBUFFER_BINDING_QUERY = 0x8CA6 };
static unsigned frameskip, frames_to_skip;
static bool video_trace;
static unsigned trace_vi, trace_swaps;
static bool loading_state, state_loaded, at_vi;
static char directory[PATH_MAX];
static struct plugin {
    const char *file;
    m64p_plugin_type type;
    void *handle;
    bool started, attached;
} plugins[] = {
    {.file = "fz-gliden64.so", .type = M64PLUGIN_GFX},
    {.file = "fz-audio.so", .type = M64PLUGIN_AUDIO},
    {.file = "fz-input.so", .type = M64PLUGIN_INPUT},
    {.file = "fz-rsp-hle.so", .type = M64PLUGIN_RSP},
};
static const struct {
    const char *name, *desktop, *gles;
} renderers[] = {
    {"GLES2N64", "fz-gles2n64-gl.so", "fz-gles2n64-gles.so"},
    {"Rice", "fz-rice-gl.so", "fz-rice-gles.so"},
    {"Glide64mk2", "fz-glide64mk2-gl.so", "fz-glide64mk2-gles.so"},
    {"GLideN64", "fz-gliden64.so", NULL},
};
static const struct retro_variable options[] = {
    {"fz_renderer", "Renderer (restart content); GLES2N64|Rice|Glide64mk2|GLideN64"},
    {"fz_rice_skip_frame", "Rice display-list frameskip (restart content); disabled|enabled"},
    {"fz_native_frameskip", "GLES2N64 / Glide64mk2 native frameskip (restart content); 0|1|2"},
    {"fz_pak", "Controller Pak (restart); memory|rumble|none"},
    {"fz_frameskip", "Presentation frameskip; 0|1|2"},
    {NULL, NULL},
};

static int native_frameskip(void)
{
    struct retro_variable option = {"fz_native_frameskip", NULL};
    if (environment(RETRO_ENVIRONMENT_GET_VARIABLE, &option) && option.value) {
        if (!strcmp(option.value, "1")) return 1;
        if (!strcmp(option.value, "2")) return 2;
    }
    return 0;
}

static void update_frameskip(void)
{
    struct retro_variable option = {"fz_frameskip", NULL};
    bool can_dupe = false;
    frameskip = frames_to_skip = 0;
    if (environment(RETRO_ENVIRONMENT_GET_CAN_DUPE, &can_dupe) && can_dupe &&
        environment(RETRO_ENVIRONMENT_GET_VARIABLE, &option) && option.value) {
        if (!strcmp(option.value, "1")) frameskip = 1;
        if (!strcmp(option.value, "2")) frameskip = 2;
    }
}

static void log_native(void *context, int level, const char *message)
{
    (void)context;
    if (level <= M64MSG_WARNING) fprintf(stderr, "FZ: %s\n", message);
}

static bool ok(m64p_error result)
{
    if (result == M64ERR_SUCCESS) return true;
    log_native(NULL, M64MSG_ERROR, CoreErrorMessage(result));
    return false;
}

static m64p_error success(void) { return M64ERR_SUCCESS; }
static m64p_error fullscreen(void) { return M64ERR_UNSUPPORTED; }
static m64p_error modes(m64p_2d_size *out, int *count)
{
    if (*count > 0) out[0] = (m64p_2d_size){WIDTH, HEIGHT};
    *count = *count > 0 ? 1 : 0;
    return M64ERR_SUCCESS;
}
static m64p_error rates(m64p_2d_size mode, int *out, int *count)
{
    (void)mode;
    if (*count > 0) out[0] = region == RETRO_REGION_PAL ? 50 : 60;
    *count = *count > 0 ? 1 : 0;
    return M64ERR_SUCCESS;
}
static m64p_error resize(int w, int h)
{
    return ready && w == WIDTH && h == HEIGHT ? M64ERR_SUCCESS : M64ERR_UNSUPPORTED;
}
static uint32_t framebuffer(void);
static retro_proc_address_t resolve_framebuffer(const char *name);
static m64p_error set_mode(int w, int h, int bits, int mode, int flags)
{
    (void)bits; (void)mode; (void)flags;
    m64p_error result = resize(w, h);
    if (result != M64ERR_SUCCESS || !legacy_graphics) return result;
    if (hardware.context_type == RETRO_HW_CONTEXT_OPENGL) {
        bool (*load_fbo)(retro_proc_address_t (*)(const char *)) =
            dlsym(plugins[0].handle, "fz_load_framebuffer_functions");
        if (load_fbo && !load_fbo(resolve_framebuffer)) {
            fprintf(stderr, "FZ: could not resolve desktop framebuffer functions\n");
            return M64ERR_UNSUPPORTED;
        }
    }
    bind_framebuffer(GL_FRAMEBUFFER_TARGET, framebuffer());
    return M64ERR_SUCCESS;
}
static m64p_error set_rate(int w, int h, int rate, int bits, int mode, int flags)
{
    (void)rate;
    return set_mode(w, h, bits, mode, flags);
}
static m64p_error caption(const char *name) { (void)name; return M64ERR_SUCCESS; }
static m64p_function get_proc(const char *name)
{
    return ready ? hardware.get_proc_address(name) : NULL;
}
static m64p_error set_attribute(m64p_GLattr attr, int value)
{
    (void)attr; (void)value;
    return M64ERR_SUCCESS;
}
static m64p_error get_attribute(m64p_GLattr attr, int *value)
{
    switch (attr) {
        case M64P_GL_DEPTH_SIZE: *value = 24; break;
        case M64P_GL_CONTEXT_MAJOR_VERSION: *value = legacy_graphics ? 2 : 3; break;
        case M64P_GL_CONTEXT_MINOR_VERSION: *value = !legacy_graphics ? 3 : hardware.context_type == RETRO_HW_CONTEXT_OPENGL; break;
        case M64P_GL_CONTEXT_PROFILE_MASK:
            *value = hardware.context_type == RETRO_HW_CONTEXT_OPENGLES2 ? M64P_GL_CONTEXT_PROFILE_ES :
                     hardware.context_type == RETRO_HW_CONTEXT_OPENGL_CORE ? M64P_GL_CONTEXT_PROFILE_CORE :
                     M64P_GL_CONTEXT_PROFILE_COMPATIBILITY;
            break;
        default: *value = 0; break;
    }
    return M64ERR_SUCCESS;
}
static m64p_error swap_buffers(void)
{
    presented = true;
    if (video_trace) ++trace_swaps;
    return M64ERR_SUCCESS;
}
static uint32_t framebuffer(void) { return ready ? hardware.get_current_framebuffer() : 0; }
static m64p_video_extension_functions video_extension = {
    14, success, success, modes, rates, set_mode, set_rate, get_proc, set_attribute,
    get_attribute, swap_buffers, caption, fullscreen, resize, framebuffer,
};

static size_t submit_audio(const int16_t *samples, size_t frames)
{
    if (audio) return audio(samples, frames);
    if (single_sample)
        for (size_t i = 0; i < frames; ++i) single_sample(samples[2 * i], samples[2 * i + 1]);
    return frames;
}
static void yield_to_frontend(void)
{
    int active_target = 0;
    bool screen_target = false;
    if (legacy_graphics) {
        get_integer(GL_FRAMEBUFFER_BINDING_QUERY, &active_target);
        screen_target = (unsigned)active_target == framebuffer();
    }
    swapcontext(&native_context, &frontend_context);
    if (legacy_graphics)
        bind_framebuffer(GL_FRAMEBUFFER_TARGET, screen_target ? framebuffer() : (unsigned)active_target);
}

static void yield_vi(void)
{
    at_vi = true;
    yield_to_frontend();
    at_vi = false;
}

static void state_changed(void *context, m64p_core_param param, int result)
{
    (void)context;
    if (loading_state && param == M64CORE_STATE_LOADCOMPLETE) {
        state_loaded = result != 0;
        loading_state = false;
        yield_to_frontend();
    }
}
static void execute(void)
{
    ok(CoreDoCommand(M64CMD_EXECUTE, 0, NULL));
    finished = true;
}
static void stop(void)
{
    if (running && !finished) {
        CoreDoCommand(M64CMD_STOP, 0, NULL);
        while (!finished) swapcontext(&frontend_context, &native_context);
    }
    running = false;
}
static bool has_gl_extension(const char *extensions, const char *name)
{
    if (!extensions) return false;
    size_t length = strlen(name);
    for (const char *match = strstr(extensions, name); match; match = strstr(match + length, name))
        if ((match == extensions || match[-1] == ' ') && (match[length] == ' ' || !match[length]))
            return true;
    return false;
}

static bool ext_framebuffer;
static retro_proc_address_t resolve_framebuffer(const char *name)
{
    char symbol[64];
    if (!ext_framebuffer) return hardware.get_proc_address(name);
    int length = snprintf(symbol, sizeof(symbol), "%sEXT", name);
    if (length < 0 || (size_t)length >= sizeof(symbol)) return NULL;
    return hardware.get_proc_address(symbol);
}

static void context_reset(void)
{
    ready = hardware.get_proc_address && hardware.get_current_framebuffer;
    if (!ready) {
        fprintf(stderr, "FZ: frontend did not supply graphics callbacks\n");
        return;
    }
    const unsigned char *(*get_string)(unsigned) =
        (const unsigned char *(*)(unsigned))hardware.get_proc_address("glGetString");
    const char *version = get_string ? (const char *)get_string(0x1F02) : NULL; /* GL_VERSION */
    const char *gpu = get_string ? (const char *)get_string(0x1F01) : NULL; /* GL_RENDERER */
    fprintf(stderr, "FZ: graphics context %d; GL=%s; GPU=%s\n",
            (int)hardware.context_type, version ? version : "unknown", gpu ? gpu : "unknown");
    ext_framebuffer = false;
    if (!legacy_graphics) return;
    if (hardware.context_type == RETRO_HW_CONTEXT_OPENGL) {
        const char *extensions = get_string ? (const char *)get_string(0x1F03) : NULL; /* GL_EXTENSIONS */
        int major = 0, minor = 0;
        if (!version || sscanf(version, "%d.%d", &major, &minor) != 2 ||
            major < 2 || (major == 2 && minor < 1)) {
            fprintf(stderr, "FZ: the selected renderer requires desktop OpenGL 2.1 or later\n");
            ready = false;
            return;
        }
        if (major < 3 && !has_gl_extension(extensions, "GL_ARB_framebuffer_object")) {
            if (!has_gl_extension(extensions, "GL_EXT_framebuffer_object")) {
                fprintf(stderr, "FZ: the desktop context has no framebuffer object support\n");
                ready = false;
                return;
            }
            ext_framebuffer = true;
        }
    }
    bind_framebuffer = (void (*)(unsigned, unsigned))resolve_framebuffer("glBindFramebuffer");
    get_integer = (void (*)(unsigned, int *))hardware.get_proc_address("glGetIntegerv");
    ready = bind_framebuffer && get_integer;
    if (!ready) fprintf(stderr, "FZ: required framebuffer functions are unavailable\n");
}
static void context_destroy(void)
{
    if (running && !finished)
        fprintf(stderr, "FZ: graphics context destroyed during emulation; reload content to resume\n");
    stop();
    ready = false;
    bind_framebuffer = NULL;
    get_integer = NULL;
}

static bool request_context(enum retro_hw_context_type type)
{
    hardware = (struct retro_hw_render_callback){
        .context_type = type,
        .context_reset = context_reset, .context_destroy = context_destroy,
        .depth = true, .bottom_left_origin = true, .cache_context = true,
        .version_major = type == RETRO_HW_CONTEXT_OPENGL_CORE ? 3 : 2,
        .version_minor = type == RETRO_HW_CONTEXT_OPENGL_CORE ? 3 : type == RETRO_HW_CONTEXT_OPENGL,
    };
    return environment(RETRO_ENVIRONMENT_SET_HW_RENDER, &hardware);
}

static bool select_graphics(size_t selected)
{
    if (!legacy_graphics) {
        plugins[0].file = renderers[selected].desktop;
        return request_context(RETRO_HW_CONTEXT_OPENGL_CORE);
    }

    unsigned preferred = RETRO_HW_CONTEXT_NONE;
#if defined(__aarch64__) || defined(__arm__)
    bool gles_first = true;
#else
    bool gles_first = false;
#endif
    if (environment(RETRO_ENVIRONMENT_GET_PREFERRED_HW_RENDER, &preferred)) {
        if (preferred == RETRO_HW_CONTEXT_OPENGLES2 || preferred == RETRO_HW_CONTEXT_OPENGLES3 ||
            preferred == RETRO_HW_CONTEXT_OPENGLES_VERSION)
            gles_first = true;
        else if (preferred == RETRO_HW_CONTEXT_OPENGL || preferred == RETRO_HW_CONTEXT_OPENGL_CORE)
            gles_first = false;
    }

    for (unsigned attempt = 0; attempt < 2; ++attempt) {
        bool gles = attempt == 0 ? gles_first : !gles_first;
        const char *file = gles ? renderers[selected].gles : renderers[selected].desktop;
        char path[PATH_MAX];
        int length = snprintf(path, sizeof(path), "%s/%s", directory, file);
        if (length < 0 || (size_t)length >= sizeof(path) || access(path, R_OK) != 0) continue;
        if (request_context(gles ? RETRO_HW_CONTEXT_OPENGLES2 : RETRO_HW_CONTEXT_OPENGL)) {
            plugins[0].file = file;
            return true;
        }
    }
    return false;
}

static void *sidecar(const char *file, int flags)
{
    char path[PATH_MAX];
    int n = snprintf(path, sizeof(path), "%s/%s", directory, file);
    if (n < 0 || (size_t)n >= sizeof(path)) return NULL;
    void *handle = dlopen(path, RTLD_NOW | RTLD_LOCAL | flags);
    if (!handle) log_native(NULL, M64MSG_ERROR, dlerror());
    return handle;
}

static bool config(const char *section, const char *key, m64p_type type, const void *value);

static bool attach(struct plugin *plugin)
{
    /* GLideN64 stores API pointers under the same names as the core exports. */
    int flags = plugin->type == M64PLUGIN_GFX ? RTLD_DEEPBIND : 0;
    void *handle = plugin->handle = sidecar(plugin->file, flags);
    if (!handle) return false;
    ptr_PluginStartup startup = (ptr_PluginStartup)dlsym(handle, "PluginStartup");
    if (startup && !(plugin->started = ok(startup(native_library, NULL, log_native)))) return false;
    if (plugin->type == M64PLUGIN_AUDIO) {
        void (*set_audio)(retro_audio_sample_batch_t) = dlsym(handle, "fz_set_audio");
        if (!set_audio) return false;
        set_audio(submit_audio);
    }
    if (plugin->type == M64PLUGIN_INPUT) {
        void (*set_input)(const struct fz_input *) = dlsym(handle, "fz_set_input");
        if (!set_input) return false;
        set_input(&input);
    }
    /* Glide64mk2 reads its native settings during InitiateGFX, called by CoreAttachPlugin. */
    if (plugin->type == M64PLUGIN_GFX && strstr(plugin->file, "fz-glide64mk2-")) {
        const int automatic = 0, skip = native_frameskip();
        if (!config("Video-Glide64mk2", "autoframeskip", M64TYPE_BOOL, &automatic) ||
            !config("Video-Glide64mk2", "maxframeskip", M64TYPE_INT, &skip))
            return false;
    }
    if (!ok(CoreAttachPlugin(plugin->type, handle))) {
        CoreDetachPlugin(plugin->type);
        return false;
    }
    plugin->attached = true;
    /* GLN64 reads its global and ROM profiles in InitiateGFX. Override only the skip count. */
    if (plugin->type == M64PLUGIN_GFX && strstr(plugin->file, "fz-gles2n64-")) {
        void (*set_skip)(bool, int) = dlsym(handle, "SetFrameSkipping");
        if (!set_skip) {
            fprintf(stderr, "FZ: GLES2N64 native frameskip API is missing\n");
            return false;
        }
        set_skip(false, native_frameskip());
    }
    return true;
}
static bool config(const char *section, const char *key, m64p_type type, const void *value)
{
    m64p_handle handle;
    return ok(ConfigOpenSection(section, &handle)) &&
           ok(ConfigSetParameter(handle, key, type, value));
}

unsigned retro_api_version(void) { return RETRO_API_VERSION; }
void retro_set_environment(retro_environment_t cb)
{
    environment = cb;
    cb(RETRO_ENVIRONMENT_SET_VARIABLES, (void *)options);
}
void retro_set_video_refresh(retro_video_refresh_t cb) { video = cb; }
void retro_set_audio_sample(retro_audio_sample_t cb) { single_sample = cb; }
void retro_set_audio_sample_batch(retro_audio_sample_batch_t cb) { audio = cb; }
void retro_set_input_poll(retro_input_poll_t cb) { poll_input = cb; }
void retro_set_input_state(retro_input_state_t cb) { input.state = cb; }
void retro_init(void) { environment(RETRO_ENVIRONMENT_GET_RUMBLE_INTERFACE, &input.rumble); }
void retro_get_system_info(struct retro_system_info *info)
{
    *info = (struct retro_system_info){
        .library_name = "Mupen64Plus FZ (experimental)",
        .library_version = "f3c381bc", .valid_extensions = "z64|n64|v64",
    };
}
void retro_get_system_av_info(struct retro_system_av_info *info)
{
    *info = (struct retro_system_av_info){
        .geometry = {WIDTH, HEIGHT, WIDTH, HEIGHT, 4.0f / 3.0f},
        .timing = {region == RETRO_REGION_PAL ? 50.0 : 60.0, 48000.0},
    };
}
unsigned retro_get_region(void) { return region; }
void retro_set_controller_port_device(unsigned port, unsigned device)
{
    if (port < 4) input.devices[port] = device & RETRO_DEVICE_MASK;
}
void retro_unload_game(void)
{
    stop();
    free(stack);
    stack = NULL;
    if (started) FzSetViCallback(NULL);
    for (size_t i = sizeof(plugins) / sizeof(plugins[0]); i-- > 0;) {
        struct plugin *plugin = &plugins[i];
        if (plugin->attached) CoreDetachPlugin(plugin->type);
        if (plugin->started) {
            ptr_PluginShutdown shutdown = (ptr_PluginShutdown)dlsym(plugin->handle, "PluginShutdown");
            if (shutdown) shutdown();
        }
        if (plugin->handle) dlclose(plugin->handle);
        plugin->handle = NULL;
        plugin->started = plugin->attached = false;
    }
    if (opened) CoreDoCommand(M64CMD_ROM_CLOSE, 0, NULL);
    if (started) CoreShutdown();
    if (native_library) dlclose(native_library);
    native_library = NULL;
    opened = started = ready = finished = at_vi = loading_state = false;
}
void retro_deinit(void) { retro_unload_game(); }

bool retro_load_game(const struct retro_game_info *game)
{
    if (started || !game || !game->data || game->size < 4096 || game->size > 64 * 1024 * 1024)
        return false;
    Dl_info location;
    if (!dladdr((void *)retro_load_game, &location) || !realpath(location.dli_fname, directory))
        return false;
    char *separator = strrchr(directory, '/');
    if (!separator) return false;
    *separator = '\0';

    const char *save = NULL;
    char config_dir[PATH_MAX];
    if (!environment(RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY, &save) || !save || !*save)
        return false;
    int n = snprintf(config_dir, sizeof(config_dir), "%s/mupen64plus-fz", save);
    if (n < 0 || (size_t)n >= sizeof(config_dir)) return false;
    mkdir(config_dir, 0700);
    struct stat status;
    if (stat(config_dir, &status) != 0 || !S_ISDIR(status.st_mode)) return false;

    struct retro_variable pak = {"fz_pak", NULL};
    environment(RETRO_ENVIRONMENT_GET_VARIABLE, &pak);
    input.pak = PLUGIN_MEMPAK;
    if (pak.value && !strcmp(pak.value, "rumble")) input.pak = PLUGIN_RUMBLE_PAK;
    if (pak.value && !strcmp(pak.value, "none")) input.pak = PLUGIN_NONE;
    update_frameskip();

    struct retro_variable renderer = {"fz_renderer", NULL};
    environment(RETRO_ENVIRONMENT_GET_VARIABLE, &renderer);
    size_t selected = 0;
    for (size_t i = 0; renderer.value && i < sizeof(renderers) / sizeof(renderers[0]); ++i)
        if (!strcmp(renderer.value, renderers[i].name)) selected = i;
    legacy_graphics = renderers[selected].gles != NULL;

    native_library = sidecar("libmupen64plus-fz.so.2", 0);
    if (!native_library ||
        !(started = ok(CoreStartup(0x020104, config_dir, directory, NULL, log_native, NULL, state_changed))) ||
        !config("Core", "SaveSRAMPath", M64TYPE_STRING, config_dir) ||
        !(opened = ok(CoreDoCommand(M64CMD_ROM_OPEN, (int)game->size, (void *)game->data))))
        goto failed;

    m64p_rom_header header;
    if (!ok(CoreDoCommand(M64CMD_ROM_GET_HEADER, sizeof(header), &header))) goto failed;
    region = header.Country_code && strchr("DFIPSUXY", header.Country_code) ?
             RETRO_REGION_PAL : RETRO_REGION_NTSC;

    enum retro_pixel_format format = RETRO_PIXEL_FORMAT_XRGB8888;
    if (!environment(RETRO_ENVIRONMENT_SET_PIXEL_FORMAT, &format)) {
        fprintf(stderr, "FZ: frontend rejected XRGB8888\n");
        goto failed;
    }
    /* Standalone FZ plugins cache GL state across VI boundaries. Ask the
       frontend for a separate shared context so its menu/shaders do not
       invalidate that cache. Not all frontend/context drivers support it. */
    bool shared = environment(RETRO_ENVIRONMENT_SET_HW_SHARED_CONTEXT, NULL);
    fprintf(stderr, "FZ: shared context request %s\n", shared ? "accepted" : "unsupported");
    video_trace = getenv("FZ_VIDEO_TRACE") != NULL;
    trace_vi = trace_swaps = 0;

    if (!select_graphics(selected)) {
        fprintf(stderr, "FZ: no compatible graphics context for %s\n", renderers[selected].name);
        goto failed;
    }
    fprintf(stderr, "FZ: renderer %s (%s)\n", renderers[selected].name, plugins[0].file);
    if (!ok(CoreOverrideVidExt(&video_extension))) goto failed;
    for (size_t i = 0; i < sizeof(plugins) / sizeof(plugins[0]); ++i)
        if (!attach(&plugins[i])) goto failed;

    const int w = WIDTH, h = HEIGHT, enabled = 1, disabled = 0;
    if (!config("Video-General", "ScreenWidth", M64TYPE_INT, &w) ||
        !config("Video-General", "ScreenHeight", M64TYPE_INT, &h))
        goto failed;
    if (!legacy_graphics &&
        (!config("Video-GLideN64", "ThreadedVideo", M64TYPE_BOOL, &disabled) ||
         !config("Video-GLideN64", "EnableCustomSettings", M64TYPE_BOOL, &enabled)))
        goto failed;
    if (!strcmp(renderers[selected].name, "Rice")) {
        struct retro_variable skip = {"fz_rice_skip_frame", NULL};
        environment(RETRO_ENVIRONMENT_GET_VARIABLE, &skip);
        const int skip_lists = skip.value && !strcmp(skip.value, "enabled");
        if (!config("Video-Rice", "SkipFrame", M64TYPE_BOOL, &skip_lists)) goto failed;
    }

    stack = malloc(STACK_SIZE);
    if (!stack || getcontext(&native_context) != 0) goto failed;
    native_context.uc_stack.ss_sp = stack;
    native_context.uc_stack.ss_size = STACK_SIZE;
    native_context.uc_link = &frontend_context;
    makecontext(&native_context, execute, 0);
    FzSetViCallback(yield_vi);
    return true;
failed:
    retro_unload_game();
    return false;
}

/* Optional diagnostic: inspect the frontend target just before presenting.
   Never read pixels in normal gameplay; this is intentionally synchronous. */
static void trace_video(void)
{
    ++trace_vi;
    if (trace_vi != 1 && trace_vi != 60 && trace_vi != 180 &&
        trace_vi != 300 && trace_vi != 600) return;
    if (!ready) return;
    void (*bind)(unsigned, unsigned) = (void (*)(unsigned, unsigned))resolve_framebuffer("glBindFramebuffer");
    void (*get)(unsigned, int *) = (void (*)(unsigned, int *))hardware.get_proc_address("glGetIntegerv");
    unsigned (*check)(unsigned) = (unsigned (*)(unsigned))resolve_framebuffer("glCheckFramebufferStatus");
    void (*read)(int,int,int,int,unsigned,unsigned,void *) =
        (void (*)(int,int,int,int,unsigned,unsigned,void *))hardware.get_proc_address("glReadPixels");
    unsigned (*error)(void) = (unsigned (*)(void))hardware.get_proc_address("glGetError");
    if (!bind || !get || !check || !read || !error) return;
    unsigned target = legacy_graphics ? 0x8D40 : 0x8CA8;
    unsigned query = legacy_graphics ? 0x8CA6 : 0x8CAA;
    int old = 0, viewport[4] = {0};
    get(query, &old);
    get(0x0BA2, viewport);
    unsigned fbo = framebuffer();
    unsigned previous_error = error();
    bind(target, fbo);
    unsigned status = check(target);
    unsigned char pixel[4] = {0};
    if (status == 0x8CD5) read(WIDTH / 2, HEIGHT / 2, 1, 1, 0x1908, 0x1401, pixel);
    unsigned read_error = error();
    bind(target, (unsigned)old);
    fprintf(stderr, "FZ VIDEO: VI=%u swaps=%u present=%d FBO=%u previous=%d status=0x%x viewport=%d,%d,%d,%d RGB=%u,%u,%u GLerr=0x%x readerr=0x%x\n",
            trace_vi, trace_swaps, presented, fbo, old, status,
            viewport[0], viewport[1], viewport[2], viewport[3],
            pixel[0], pixel[1], pixel[2], previous_error, read_error);
}

void retro_run(void)
{
    presented = false;
    bool changed = false;
    if (environment(RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE, &changed) && changed)
        update_frameskip();
    if (opened && ready && !finished) {
        if (poll_input) poll_input();
        bool first_frame = !running;
        running = true;
        swapcontext(&frontend_context, &native_context);
        int limiter = 0;
        if (first_frame && !finished)
            CoreDoCommand(M64CMD_CORE_STATE_SET, M64CORE_SPEED_LIMITER, &limiter);
    }
    if (frames_to_skip > 0) {
        --frames_to_skip;
        presented = false;
    } else if (presented) {
        frames_to_skip = frameskip;
    }
    if (video_trace) trace_video();
    if (video) video(presented ? RETRO_HW_FRAME_BUFFER_VALID : NULL, WIDTH, HEIGHT, 0);
}

void retro_reset(void)
{
    if (running && !finished) CoreDoCommand(M64CMD_RESET, 0, NULL);
}
size_t retro_serialize_size(void) { return STATE_SIZE; }

static FILE *state_file(char path[64])
{
    int fd = memfd_create("mupen64plus-fz-state", MFD_CLOEXEC);
    if (fd < 0) return NULL;
    FILE *file = fdopen(fd, "w+b");
    if (!file) {
        close(fd);
        return NULL;
    }
    snprintf(path, 64, "/proc/self/fd/%d", fd);
    return file;
}

bool retro_serialize(void *data, size_t size)
{
    if (!at_vi || !data || size < STATE_SIZE) return false;
    char path[64];
    FILE *file = state_file(path);
    if (!file) return false;

    bool saved = false;
    if (FzSaveStateFile(path) && fseek(file, 0, SEEK_END) == 0) {
        long length = ftell(file);
        if (length > 0 && length <= STATE_SIZE - 4 && fseek(file, 0, SEEK_SET) == 0) {
            unsigned char *out = data;
            for (unsigned i = 0; i < 4; ++i) out[i] = (unsigned long)length >> (8 * i);
            saved = fread(out + 4, 1, length, file) == (size_t)length;
            if (saved) memset(out + 4 + length, 0, STATE_SIZE - 4 - length);
        }
    }
    fclose(file);
    return saved;
}

bool retro_unserialize(const void *data, size_t size)
{
    if (!running || finished || loading_state || !data || size < 6) return false;
    const unsigned char *in = data;
    uint32_t length = 0;
    for (unsigned i = 0; i < 4; ++i) length |= (uint32_t)in[i] << (8 * i);
    if (length < 2 || length > STATE_SIZE - 4 || length > size - 4 ||
        in[4] != 0x1f || in[5] != 0x8b)
        return false;

    char path[64];
    FILE *file = state_file(path);
    if (!file) return false;
    state_loaded = false;
    if (fwrite(in + 4, 1, length, file) == length && fflush(file) == 0 &&
        ok(CoreDoCommand(M64CMD_STATE_LOAD, 0, path))) {
        loading_state = true;
        while (loading_state && !finished) swapcontext(&frontend_context, &native_context);
        loading_state = false;
    }
    fclose(file);
    return state_loaded;
}

void *retro_get_memory_data(unsigned id) { (void)id; return NULL; }
size_t retro_get_memory_size(unsigned id) { (void)id; return 0; }
void retro_cheat_reset(void) {}
void retro_cheat_set(unsigned index, bool enabled, const char *code)
{ (void)index; (void)enabled; (void)code; }
bool retro_load_game_special(unsigned type, const struct retro_game_info *games, size_t count)
{ (void)type; (void)games; (void)count; return false; }

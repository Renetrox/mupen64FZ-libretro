"""Add the frontend's VI boundary and synchronous native save entry point."""
from pathlib import Path
import re
import subprocess
import sys

root = Path(sys.argv[1])
core = root / "mupen64plus-core/upstream/src"
replacements = (
    ("device/r4300/interrupt.c", "        case VI_INT:\n            call_interrupt_handler(&r4300->cp0, 0);",
     "        case VI_INT:\n            call_interrupt_handler(&r4300->cp0, 0);\n"
     "            if (fz_vi_callback) fz_vi_callback();"),
    ("device/r4300/interrupt.c", '#include "main/savestates.h"',
     '#include "main/savestates.h"\n\n'
     'static void (*fz_vi_callback)(void);\n'
     'EXPORT void CALL FzSetViCallback(void (*callback)(void))\n'
     '{\n    fz_vi_callback = callback;\n}'),
    ("api/api_export.ver", "CoreStartup;", "CoreStartup;\nFzSetViCallback;\nFzSaveStateFile;"),
    ("main/savestates.c", "static int savestates_save_m64p(const struct device* dev, char *filepath)",
     "static int savestates_save_m64p(const struct device* dev, const char *filepath, int direct)"),
    ("main/savestates.c", "    init_work(&save->work, savestates_save_m64p_work);",
     """    if (direct)
    {
        gzFile file = osal_gzopen(save->filepath, "wb");
        int written = file && gzwrite(file, save->data, save->size) == (int)save->size;
        int closed = file && gzclose(file) == Z_OK;
        free(save->data);
        free(save->filepath);
        free(save);
        return written && closed;
    }

    init_work(&save->work, savestates_save_m64p_work);"""),
    ("main/savestates.c", "static int savestates_save_pj64(const struct device* dev,",
     "EXPORT int CALL FzSaveStateFile(const char *filepath)\n"
     "{\n    return savestates_save_m64p(&g_dev, filepath, 1);\n}\n\n"
     "static int savestates_save_pj64(const struct device* dev,"),
    ("main/savestates.c", "savestates_save_m64p(dev, filepath);", "savestates_save_m64p(dev, filepath, 0);"),
)
for relative, before, after in replacements:
    path = core / relative
    source = path.read_text()
    if after in source:
        continue
    if source.count(before) != 1:
        raise SystemExit(f"Unexpected FZ source at {path}: {before}")
    path.write_text(source.replace(before, after))

graphics = root / "mupen64plus-video-gliden64/upstream/src/Graphics/OpenGLContext"
changes = (
    ("opengl_ContextImpl.cpp", "if (fbo != 0) {\n\t\tglDeleteFramebuffers(1, &fbo);",
     "if (fbo != 0 && _name != graphics::ObjectHandle::defaultFramebuffer) {\n"
     "\t\tglDeleteFramebuffers(1, &fbo);"),
    ("GLFunctions.cpp", "#elif defined(OS_LINUX)",
     "#elif defined(OS_LINUX) && defined(MUPENPLUSAPI)\n\n"
     "#include <mupenplus/GLideN64_mupenplus.h>\n"
     '#define GL_GET_PROC_ADR(proc_type, proc_name) ptr##proc_name = (proc_type) CoreVideo_GL_GetProcAddress("gl"#proc_name)\n\n'
     "#elif defined(OS_LINUX)"),
)
for relative, before, after in changes:
    path = graphics / relative
    source = path.read_text()
    if after in source:
        continue
    if source.count(before) != 1:
        raise SystemExit(f"Unexpected FZ source at {path}: {before}")
    path.write_text(source.replace(before, after))

def adapt(path, before, after, *, marker=None):
    path = root / path
    source = path.read_text()
    applied = marker or after
    if (applied and applied in source) or (not applied and before not in source):
        return
    if source.count(before) != 1:
        raise SystemExit(f"Unexpected FZ source at {path}: {before}")
    path.write_text(source.replace(before, after))


gln = "mupen64plus-video-gln64/src"
glide = "mupen64plus-video-glide64mk2/upstream/src"
rice = "mupen64plus-video-rice/upstream/projects/unix/Makefile"

# Libretro repeats CoreStartup/CoreShutdown in the same loaded library.
adapt("mupen64plus-core/upstream/src/main/rom.c",
      "        g_romdatabase.list = search;\n        }\n}",
      "        g_romdatabase.list = search;\n        }\n"
      "    memset(&g_romdatabase, 0, sizeof(g_romdatabase));\n}")

adapt(f"{gln}/Common.h", '#include <android/log.h>',
      '#include <cstdio>\n#define __android_log_print(priority, tag, ...) std::fprintf(stderr, __VA_ARGS__)')
adapt(f"{glide}/Glitch64/OGLESgeometry.cpp", '#include <android/log.h>\n', '')
adapt(rice, 'ifeq ("$(CPU)","NONE")',
      'ifneq ("$(filter aarch64,$(HOST_CPU))","")\n'
      '  CPU := AARCH\n  ARCH_DETECTED := 64BITS\n  PIC ?= 1\n  NO_ASM := 1\nendif\n'
      'ifeq ("$(CPU)","NONE")')

# Apply the texture loader changes to the pinned FZ checkout.
texture_patch = Path(__file__).resolve().with_name("gles2n64-texture-formats.patch")
apply_patch = ["git", "-C", str(root), "apply"]
if subprocess.run([*apply_patch, "--reverse", "--check", str(texture_patch)],
                  capture_output=True).returncode != 0:
    subprocess.run([*apply_patch, str(texture_patch)], check=True)

# Return to the frontend's framebuffer after rendering into plugin textures.
for base, startup, graphics_file, assignment, include in (
    (gln, "gles2N64.cpp", "OpenGL.cpp",
     '    CoreVideo_GL_SwapBuffers = (ptr_VidExt_GL_SwapBuffers) dlsym(CoreLibHandle, "VidExt_GL_SwapBuffers");',
     '#include "OpenGL.h"'),
    (glide, "Glide64/Main.cpp", "Glitch64/OGLESglitchmain.cpp",
     '    CoreVideo_GL_SwapBuffers = (ptr_VidExt_GL_SwapBuffers) osal_dynlib_getproc(CoreLibHandle, "VidExt_GL_SwapBuffers");',
     '#include "m64p.h"'),
):
    adapt(f"{base}/{startup}", "ptr_VidExt_GL_SwapBuffers        CoreVideo_GL_SwapBuffers = NULL;",
          "uint32_t (*fz_default_framebuffer)() = nullptr;\n"
          "ptr_VidExt_GL_SwapBuffers        CoreVideo_GL_SwapBuffers = NULL;")
    lookup = "dlsym" if base == gln else "osal_dynlib_getproc"
    adapt(f"{base}/{startup}", assignment,
          assignment + '\n    fz_default_framebuffer = reinterpret_cast<uint32_t (*)()>('
          + lookup + '(CoreLibHandle, "VidExt_GL_GetDefaultFramebuffer"));')
    path = root / base / graphics_file
    adapt(f"{base}/{graphics_file}", include,
          include + "\n\nextern uint32_t (*fz_default_framebuffer)();")
    source = path.read_text()
    updated = re.sub(r'glBindFramebuffer\(\s*GL_FRAMEBUFFER,\s*0\s*\)',
                     'glBindFramebuffer(GL_FRAMEBUFFER, fz_default_framebuffer())', source)
    if source != updated:
        path.write_text(updated)

# Android sets up GLES before execution. Libretro gets the context at RomOpen.
adapt(f"{gln}/gles2N64.cpp", "    OGL_Stop();  // paulscode, OGL_Stop missing from Yongzh's code\n", "")
adapt(f"{gln}/gles2N64.cpp", "    OGL_Start();\n\n    return 1;\n}",
      "    return 1; // Graphics starts in RomOpen.\n}")
adapt(f"{gln}/gles2N64.cpp", "EXPORT void CALL RomClosed (void)\n{\n}",
      "EXPORT void CALL RomClosed (void)\n{\n    OGL_Stop();\n}")
adapt(f"{gln}/gles2N64.cpp", "    RSP_Init();",
      "    m64p_2d_size mode;\n    int count = 1;\n"
      "    if (CoreVideo_ListFullscreenModes(&mode, &count) != M64ERR_SUCCESS || count != 1)\n"
      "        return 0;\n"
      "    OGL_ResizeWindow(0, 0, mode.uiWidth, mode.uiHeight);\n"
      "    if (!OGL_Start()) return 0;\n    RSP_Init();",
      marker="OGL_ResizeWindow(0, 0, mode.uiWidth, mode.uiHeight);")
adapt(f"{gln}/OpenGL.cpp", "(m64p_video_flags)0) == M64ERR_INVALID_STATE)",
      "(m64p_video_flags)0) != M64ERR_SUCCESS)")
adapt(f"{glide}/Glitch64/OGLESgeometry.cpp", "#include <sstream>\n", "")
adapt(f"{gln}/gSP.cpp", '#include "gles2N64.h"', '#include <algorithm>\n#include "gles2N64.h"')
adapt(f"{gln}/gSP.cpp", '#include <string.h>\n#include <algorithm>\n#include <cmath>',
      '#include <string.h>\n#include <cmath>')

# GLN64 clears immediately after swapping. Keep that clear in its own backbuffer.
adapt(f"{gln}/gles2N64.cpp", "    if (!OGL_Start()) return 0;",
      "    config.framebuffer.enable = 1;\n    if (!OGL_Start()) return 0;")
adapt(f"{gln}/OpenGL.cpp", "glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24_OES,",
      "glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT16,")
adapt(f"{gln}/OpenGL.cpp",
      "        glBindTexture(GL_TEXTURE_2D, OGL.framebuffer.color_buffer);\n        glTexImage2D(",
      "        glBindTexture(GL_TEXTURE_2D, OGL.framebuffer.color_buffer);\n"
      "        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);\n"
      "        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);\n"
      "        glTexImage2D(")
adapt(f"{gln}/gles2N64.h", "extern void (*renderCallback)();", "extern void (*renderCallback)(int);")
adapt(f"{gln}/gles2N64.cpp", "void        (*renderCallback)() = NULL;",
      "void        (*renderCallback)(int) = NULL;")
adapt(f"{gln}/gles2N64.cpp", "SetRenderingCallback(void (*callback)())",
      "SetRenderingCallback(void (*callback)(int))")
adapt(f"{gln}/gles2N64.cpp", "    frameSkipper.setTargetFPS(config.romPAL ? 50 : 60);",
      "    frameSkipper.setTargetFPS(config.romPAL ? 50 : 60);\n    frameSkipper.start();")
adapt(f"{gln}/OpenGL.cpp", "if (renderCallback) (*renderCallback)();",
      "if (renderCallback) (*renderCallback)(1);")

# Build FZ's shader-based Glide wrapper on desktop as well as GLES2.
glide_makefile = "mupen64plus-video-glide64mk2/upstream/projects/unix/Makefile"
adapt(glide_makefile,
      'ifeq ($(USE_GLES), 1)\n\tSOURCE +=',
      'ifneq ($(filter 1,$(USE_GLES) $(FZ_DESKTOP_GL)),)\n\tSOURCE +=')
adapt(glide_makefile, 'CFLAGS += $(OPTFLAGS)',
      'ifeq ($(FZ_DESKTOP_GL),1)\n'
      '  CFLAGS += -DFZ_DESKTOP_GL -DUSE_GLES -I"$(FZ_BRIDGE_DIR)"\n'
      'endif\nCFLAGS += $(OPTFLAGS)')
adapt(f"{glide}/Glitch64/glitchmain.h", '#ifdef USE_GLES\n#ifndef SDL_VIDEO_OPENGL_ES2',
      '#if defined(FZ_DESKTOP_GL)\n#include "desktop-gl.h"\n#include "OGLESwrappers.h"\n'
      '#elif defined(USE_GLES)\n#ifndef SDL_VIDEO_OPENGL_ES2')
for name in ("glClearDepthf", "glDepthRangef"):
    # Preserve the ES wrapper's state caching while forwarding to desktop GL.
    wrappers = f"{glide}/Glitch64/OGLESwrappers.h"
    call = "depth" if name == "glClearDepthf" else "zNear, zFar"
    adapt(wrappers, f"    {name}({call});",
          f"#ifdef FZ_DESKTOP_GL\n    fz{name[2:]}({call});\n"
          f"#else\n    {name}({call});\n#endif")
    adapt(wrappers, f"#define {name}(",
          f"#undef {name}\n#define {name}(")

for filename in ("OpenGL.h", "Textures.h"):
    adapt(f"{gln}/{filename}", '#include <GLES2/gl2.h>',
          '#ifdef FZ_DESKTOP_GL\n#include "desktop-gl.h"\n#else\n#include <GLES2/gl2.h>\n#endif')
adapt(f"{gln}/OpenGL.h", '#include <GLES2/gl2ext.h>',
      '#ifndef FZ_DESKTOP_GL\n#include <GLES2/gl2ext.h>\n#endif')

# GLSL 1.20 uses the same shader syntax once ES precision qualifiers are removed.
for filename in ("OpenGL.cpp", "ShaderCombiner.cpp"):
    path = root / gln / filename
    source = path.read_text()
    pattern = r'glShaderSource\(\s*([^,]+), 1, \(const char\*\*\) src, (NULL|len)(\s*\);)'
    updated = re.sub(pattern, r'fzShaderSource(\1, src, \2\3', source)
    if updated != source:
        path.write_text(updated)
adapt(f"{gln}/OpenGL.h", '#ifdef FZ_DESKTOP_GL\n#include "desktop-gl.h"',
      '''#ifdef FZ_DESKTOP_GL
#include "desktop-gl.h"
static inline void fzShaderSource(GLuint shader, const char *const *source, const GLint *length)
{
    const char prefix[] = "#version 120\\n" FZ_GLSL_PRECISION;
    const char *parts[] = {prefix, *source};
    const GLint lengths[] = {sizeof(prefix) - 1, length ? *length : -1};
    glShaderSource(shader, 2, parts, lengths);
}''')
adapt(f"{gln}/OpenGL.h", '#include <GLES2/gl2ext.h>',
      '''#include <GLES2/gl2ext.h>
static inline void fzShaderSource(GLuint shader, const char *const *source, const GLint *length)
{
    glShaderSource(shader, 1, source, length);
}''', marker='glShaderSource(shader, 1, source, length);')
combiner = f"{glide}/Glitch64/OGLEScombiner.cpp"
adapt(combiner, '#define GLSL_VERSION "100"',
      '''#ifdef FZ_DESKTOP_GL
#define GLSL_VERSION "120"
#define SHADER_PRECISION FZ_GLSL_PRECISION
#define FRAGMENT_PRECISION ""
#else
#define GLSL_VERSION "100"
#define SHADER_PRECISION ""
#define FRAGMENT_PRECISION "precision lowp float;\\n"
#endif''')
adapt(combiner,
      'SHADER_HEADER\n"precision lowp float;             \\n"',
      'SHADER_HEADER\nFRAGMENT_PRECISION')
path = root / combiner
source = path.read_text()
start = re.search(r'^#define SHADER_(?:VERSION|HEADER) ', source, re.MULTILINE).start()
end = source.index('#define SHADER_VARYING', start)
header = ('#define SHADER_VERSION "#version " GLSL_VERSION "\\n"\n'
          '#define SHADER_HEADER SHADER_VERSION SHADER_PRECISION\n\n')
updated = source[:start] + header + source[end:]
for original, varying in (("gl_FrontColor", "vFrontColor"), ("gl_Color", "vFrontColor"),
                          ("gl_TexCoord", "vTexCoord")):
    updated = updated.replace(original, varying)
if updated != source:
    path.write_text(updated)

# One dispatch table per plugin, populated once per context by Libretro.
for base, filename, anchor in (
    (gln, "OpenGL.cpp", 'extern uint32_t (*fz_default_framebuffer)();'),
    (glide, "Glitch64/OGLESglitchmain.cpp", 'extern uint32_t (*fz_default_framebuffer)();'),
):
    adapt(f"{base}/{filename}", anchor,
          anchor + '\n\n#ifdef FZ_DESKTOP_GL\nFZ_DEFINE_FRAMEBUFFER_FUNCTIONS\n#endif')
for base in (gln, glide):
    adapt(f"{base}/video_api_export.ver", "PluginStartup;",
          "PluginStartup;\n    fz_load_framebuffer_functions;")
adapt(glide_makefile, r"""$(TARGET): $(OBJECTS)
	$(LINK.o) $^""", r"""$(TARGET): $(OBJECTS) $(SRCDIR)/video_api_export.ver
	$(LINK.o) $(OBJECTS)""")

# GLSL ES 1.00 exposes fragment depth only through EXT_frag_depth.
adapt(combiner, '  int log_length;\n\n#ifndef ANDROID\n  // depth shader',
      '''  int log_length;

#ifndef ANDROID
  // depth shader
#ifdef FZ_DESKTOP_GL
  const char *depth_extension = "";
  const char *depth_output = "gl_FragDepth";
#else
  const char *extensions = reinterpret_cast<const char *>(glGetString(GL_EXTENSIONS));
  const bool has_fragment_depth = extensions && strstr(extensions, "GL_EXT_frag_depth");
  const char *depth_extension = has_fragment_depth ? "#extension GL_EXT_frag_depth : require\\n" : "";
  const char *depth_output = has_fragment_depth ? "gl_FragDepthEXT" : nullptr;
#endif''')
adapt(combiner, '  char s[128];\n  // ZIGGY convert a 565 texture into depth component',
      '  char s[256];\n  // ZIGGY convert a 565 texture into depth component')
adapt(combiner,
      '  sprintf(s, "gl_FragDepth = dot(texture2D(texture0, vec2(vTexCoord[0])), vec4(31*64*32, 63*32, 31, 0))*%g + %g; \\n", zscale/2/65535.0, 1-zscale/2);',
      '''  if (depth_output) {
    snprintf(s, sizeof(s), "%s = dot(texture2D(texture0, vec2(vTexCoord[0])), vec4(%.9g, %.9g, %.9g, 0.0)) + %g;\\n",
             depth_output, 31*64*32*zscale/2/65535.0, 63*32*zscale/2/65535.0,
             31*zscale/2/65535.0, 1-zscale/2);
  } else {
    strcpy(s, "discard;\\n");
  }''')
adapt(combiner,
      '  glShaderSource(fragment_depth_shader_object, 1, (const GLchar**)&fragment_shader, NULL);',
      '''  const char *depth_parts[] = {SHADER_VERSION, depth_extension, fragment_shader + strlen(SHADER_VERSION)};
  glShaderSource(fragment_depth_shader_object, 3, depth_parts, NULL);''')

# Apply profile values between the base GLES2N64 config and the per-ROM database.
adapt(f"{gln}/gles2N64.cpp", "    Config_LoadConfig();",
      "    Config_LoadConfig();\n    if (fz_profile_options) fz_profile_options(fz_set_profile_option);")
adapt(f"{gln}/gles2N64.cpp", '#include "Config.h"',
      """#include "Config.h"

static void (*fz_profile_options)(void (*)(const char *, int));
extern "C" EXPORT void fz_set_profile_options(void (*callback)(void (*)(const char *, int)))
{
    fz_profile_options = callback;
}

static void fz_set_profile_option(const char *key, int value)
{
    Config_SetIntOption(key, value);
}""")
adapt(f"{gln}/Config.h", "void Config_LoadConfig();",
      "void Config_LoadConfig();\nvoid Config_SetIntOption(const char *, int);")
adapt(f"{gln}/Config.cpp", "void Config_SetOption(char* line, char* val)",
      """void Config_SetIntOption(const char *key, int value)
{
    for (int i = 0; i < configOptionsSize; ++i) {
        Option *option = &configOptions[i];
        if (option->data && strcmp(key, option->name) == 0) {
            *option->data = value;
            return;
        }
    }
}

void Config_SetOption(char* line, char* val)""")
adapt(f"{gln}/video_api_export.ver", "    fz_load_framebuffer_functions;",
      "    fz_load_framebuffer_functions;\n    fz_set_profile_options;")

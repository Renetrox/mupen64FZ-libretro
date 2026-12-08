#ifndef FZ_DESKTOP_GL_H
#define FZ_DESKTOP_GL_H

#ifndef GL_GLEXT_PROTOTYPES
#define GL_GLEXT_PROTOTYPES
#endif
#include <GL/gl.h>
#define GL_FRAMEBUFFER_INCOMPLETE_DIMENSIONS GL_FRAMEBUFFER_INCOMPLETE_DIMENSIONS_EXT

static inline void fzClearDepthf(GLfloat depth) { glClearDepth(depth); }
static inline void fzDepthRangef(GLfloat near_value, GLfloat far_value)
{
    glDepthRange(near_value, far_value);
}

/* Glide's state cache wraps these calls after including this header. */
#define glClearDepthf fzClearDepthf
#define glDepthRangef fzDepthRangef

#define FZ_GLSL_PRECISION "#define lowp\n#define mediump\n#define highp\n"


// FBO entry points use the same signatures in the ARB and EXT variants.
#define FZ_FRAMEBUFFER_FUNCTIONS(X) \
    X(PFNGLBINDFRAMEBUFFERPROC, BindFramebuffer) \
    X(PFNGLBINDRENDERBUFFERPROC, BindRenderbuffer) \
    X(PFNGLCHECKFRAMEBUFFERSTATUSPROC, CheckFramebufferStatus) \
    X(PFNGLDELETEFRAMEBUFFERSPROC, DeleteFramebuffers) \
    X(PFNGLDELETERENDERBUFFERSPROC, DeleteRenderbuffers) \
    X(PFNGLFRAMEBUFFERRENDERBUFFERPROC, FramebufferRenderbuffer) \
    X(PFNGLFRAMEBUFFERTEXTURE2DPROC, FramebufferTexture2D) \
    X(PFNGLGENFRAMEBUFFERSPROC, GenFramebuffers) \
    X(PFNGLGENRENDERBUFFERSPROC, GenRenderbuffers) \
    X(PFNGLRENDERBUFFERSTORAGEPROC, RenderbufferStorage)

#define FZ_DECLARE_FBO(type, name) extern type fz##name;
FZ_FRAMEBUFFER_FUNCTIONS(FZ_DECLARE_FBO)
#undef FZ_DECLARE_FBO

#define FZ_DEFINE_FBO(type, name) type fz##name;
#define FZ_LOAD_FBO(type, name) \
    fz##name = reinterpret_cast<type>(resolve("gl" #name)); \
    loaded = fz##name && loaded;

#define FZ_DEFINE_FRAMEBUFFER_FUNCTIONS \
    FZ_FRAMEBUFFER_FUNCTIONS(FZ_DEFINE_FBO) \
    extern "C" __attribute__((visibility("default"))) \
    bool fz_load_framebuffer_functions(void (*(*resolve)(const char *))(void)) \
    { \
        bool loaded = true; \
        FZ_FRAMEBUFFER_FUNCTIONS(FZ_LOAD_FBO) \
        return loaded; \
    }

#define glBindFramebuffer fzBindFramebuffer
#define glBindRenderbuffer fzBindRenderbuffer
#define glCheckFramebufferStatus fzCheckFramebufferStatus
#define glDeleteFramebuffers fzDeleteFramebuffers
#define glDeleteRenderbuffers fzDeleteRenderbuffers
#define glFramebufferRenderbuffer fzFramebufferRenderbuffer
#define glFramebufferTexture2D fzFramebufferTexture2D
#define glGenFramebuffers fzGenFramebuffers
#define glGenRenderbuffers fzGenRenderbuffers
#define glRenderbufferStorage fzRenderbufferStorage
#endif

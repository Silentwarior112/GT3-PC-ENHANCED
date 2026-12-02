/* Read pixels from the benchmark session's primary KMS framebuffer. The render
 * node imports the scanout buffer with its original tiling/compression modifier. */
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl3.h>
#include <GLES2/gl2ext.h>
#include <drm_fourcc.h>
#include <gbm.h>
#include <xf86drm.h>
#include <xf86drmMode.h>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <sys/syscall.h>
#include <unistd.h>
#include <unordered_map>
#include <vector>

namespace {
int master;
uint32_t crtc, lastFb;
int width, height;
EGLDisplay display;
std::unordered_map<uint32_t, GLuint> textures;

GLuint import_texture(uint32_t id)
{
    drmModeFB2Ptr fb = drmModeGetFB2(master, id);
    if (!fb)
        return 0;
    GLuint texture = 0;
    std::vector<EGLint> attrs = {EGL_WIDTH, (int)fb->width, EGL_HEIGHT, (int)fb->height,
                                 EGL_LINUX_DRM_FOURCC_EXT, (int)fb->pixel_format};
    const EGLint fdKeys[] = {EGL_DMA_BUF_PLANE0_FD_EXT, EGL_DMA_BUF_PLANE1_FD_EXT,
                              EGL_DMA_BUF_PLANE2_FD_EXT, EGL_DMA_BUF_PLANE3_FD_EXT};
    const EGLint modKeys[] = {EGL_DMA_BUF_PLANE0_MODIFIER_LO_EXT, EGL_DMA_BUF_PLANE1_MODIFIER_LO_EXT,
                               EGL_DMA_BUF_PLANE2_MODIFIER_LO_EXT, EGL_DMA_BUF_PLANE3_MODIFIER_LO_EXT};
    std::vector<int> fds;
    bool valid = fb->handles[0] && (fb->pixel_format == DRM_FORMAT_XRGB8888 ||
        fb->pixel_format == DRM_FORMAT_ARGB8888 || fb->pixel_format == DRM_FORMAT_XBGR8888 ||
        fb->pixel_format == DRM_FORMAT_ABGR8888);
    if (width && (width != (int)fb->width || height != (int)fb->height))
        valid = false;
    for (int i = 0; valid && i < 4 && fb->handles[i]; ++i) {
        int fd;
        valid = drmPrimeHandleToFD(master, fb->handles[i], DRM_CLOEXEC, &fd) == 0;
        if (valid) {
            fds.push_back(fd);
            attrs.insert(attrs.end(), {fdKeys[i], fd, fdKeys[i] + 1, (int)fb->offsets[i],
                                      fdKeys[i] + 2, (int)fb->pitches[i]});
            if (fb->flags & DRM_MODE_FB_MODIFIERS)
                attrs.insert(attrs.end(), {modKeys[i], (EGLint)fb->modifier, modKeys[i] + 1,
                                          (EGLint)(fb->modifier >> 32)});
        }
    }
    if (valid) {
        attrs.push_back(EGL_NONE);
        auto create = (PFNEGLCREATEIMAGEKHRPROC)eglGetProcAddress("eglCreateImageKHR");
        auto bind = (PFNGLEGLIMAGETARGETTEXTURE2DOESPROC)eglGetProcAddress("glEGLImageTargetTexture2DOES");
        auto destroy = (PFNEGLDESTROYIMAGEKHRPROC)eglGetProcAddress("eglDestroyImageKHR");
        EGLImageKHR image = create && bind && destroy ?
            create(display, EGL_NO_CONTEXT, EGL_LINUX_DMA_BUF_EXT, nullptr, attrs.data()) : EGL_NO_IMAGE_KHR;
        if (image != EGL_NO_IMAGE_KHR) {
            glGenTextures(1, &texture);
            glBindTexture(GL_TEXTURE_2D, texture);
            bind(GL_TEXTURE_2D, image);
            destroy(display, image);
            width = fb->width;
            height = fb->height;
        }
    }
    for (int fd : fds)
        close(fd);
    /* GETFB2 returns fresh GEM handles. Multi-plane buffers can repeat one. */
    for (int i = 0; i < 4 && fb->handles[i]; ++i) {
        bool first = true;
        for (int j = 0; j < i; ++j)
            first &= fb->handles[i] != fb->handles[j];
        if (first)
            drmCloseBufferHandle(master, fb->handles[i]);
    }
    drmModeFreeFB2(fb);
    return texture;
}

uint32_t active_fb()
{
    drmModeCrtcPtr state = drmModeGetCrtc(master, crtc);
    if (!state)
        return 0;
    uint32_t id = state->buffer_id;
    drmModeFreeCrtc(state);
    return id;
}
}

extern "C" int open_display(int pid, int ownerFd, unsigned crtcId, int *w, int *h)
{
    int owner = syscall(SYS_pidfd_open, pid, 0);
    if (owner < 0)
        return -1;
    master = syscall(SYS_pidfd_getfd, owner, ownerFd, 0);
    close(owner);
    if (master < 0)
        return -1;
    if (!drmIsMaster(master)) {
        close(master);
        return 0; // Try the owner's next DRM card descriptor.
    }
    crtc = crtcId;
    uint32_t id = active_fb();
    if (!id) {
        close(master);
        return 0;
    }
    char *renderName = drmGetRenderDeviceNameFromFd(master);
    int render = renderName ? open(renderName, O_RDWR | O_CLOEXEC) : -1;
    free(renderName);
    if (render < 0)
        return -1;
    gbm_device *gbm = gbm_create_device(render);
    display = gbm ? eglGetPlatformDisplay(EGL_PLATFORM_GBM_KHR, gbm, nullptr) : EGL_NO_DISPLAY;
    if (display == EGL_NO_DISPLAY || !eglInitialize(display, nullptr, nullptr))
        return -2;
    EGLint attrs[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
    EGLContext ctx = eglCreateContext(display, EGL_NO_CONFIG_KHR, EGL_NO_CONTEXT, attrs);
    if (ctx == EGL_NO_CONTEXT || !eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, ctx))
        return -2;
    GLuint fbo;
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    if (!(textures[id] = import_texture(id)))
        return -3;
    *w = width;
    *h = height;
    return 1;
}

extern "C" int read_pixels(int x, int y, int w, int h, void *rgba, bool force)
{
    uint32_t id = active_fb();
    if (!id || x < 0 || y < 0 || w <= 0 || h <= 0 || w > width - x || h > height - y)
        return -1;
    if (id == lastFb && !force)
        return 0;
    GLuint &texture = textures[id];
    if (!texture && !(texture = import_texture(id)))
        return -1;
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
        return -1;
    glReadPixels(x, y, w, h, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    lastFb = id;
    return glGetError() == GL_NO_ERROR ? 1 : -1;
}

extern "C" int output_mode(int *values)
{
    drmModeCrtcPtr state = drmModeGetCrtc(master, crtc);
    if (!state)
        return -1;
    auto mode = state->mode;
    bool valid = state->mode_valid && mode.htotal && mode.vtotal;
    drmModeFreeCrtc(state);
    if (!valid)
        return -1;
    double millihz = mode.clock * 1e6 / mode.htotal / mode.vtotal;
    if (mode.flags & DRM_MODE_FLAG_INTERLACE) millihz *= 2;
    if (mode.flags & DRM_MODE_FLAG_DBLSCAN) millihz /= 2;
    if (mode.vscan > 1) millihz /= mode.vscan;
    values[0] = mode.hdisplay;
    values[1] = mode.vdisplay;
    values[2] = (int)(millihz + 0.5);
    values[3] = -1;
    auto props = drmModeObjectGetProperties(master, crtc, DRM_MODE_OBJECT_CRTC);
    if (props) {
        for (uint32_t i = 0; i < props->count_props; ++i) {
            auto prop = drmModeGetProperty(master, props->props[i]);
            if (!prop) continue;
            if (!strcmp(prop->name, "VRR_ENABLED"))
                values[3] = (int)props->prop_values[i];
            drmModeFreeProperty(prop);
        }
        drmModeFreeObjectProperties(props);
    }
    return 0;
}

extern "C" int vblank_sample(uint64_t *sequence, uint64_t *timestamp)
{
    return drmCrtcGetSequence(master, crtc, sequence, timestamp);
}

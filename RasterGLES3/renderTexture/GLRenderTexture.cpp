//
// Created by Roman on 9/18/2025.
//

#include "GLRenderTexture.h"
#include "GLCommon.h"
#include "GLUtils.h"

#define FRAME_BUFFER_EXT_NAME "GL_framebuffer_object"
#define FRAME_BUFFER_EXT_NAME_DESK "GL_ARB_framebuffer_object"

namespace {
// Uploading a sampled render texture must preserve the destination of the current draw pass.
class nsGLFramebufferBindingScope final {
public:
    nsGLFramebufferBindingScope() {
        glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &_read);
        glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &_draw);
        glGetIntegerv(GL_RENDERBUFFER_BINDING, &_renderbuffer);
    }
    ~nsGLFramebufferBindingScope() {
        glBindFramebuffer(GL_READ_FRAMEBUFFER, _read);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, _draw);
        glBindRenderbuffer(GL_RENDERBUFFER, _renderbuffer);
    }
    nsGLFramebufferBindingScope(const nsGLFramebufferBindingScope &) = delete;
    nsGLFramebufferBindingScope &operator=(const nsGLFramebufferBindingScope &) = delete;

private:
    GLint _read = 0;
    GLint _draw = 0;
    GLint _renderbuffer = 0;
};
}

bool nsGLRenderTexture::InitGLExtensionsFBO() {
    Log::Info("Init GL extension: %s", FRAME_BUFFER_EXT_NAME);

    GLint maxRbSize;
    glGetIntegerv(GL_MAX_RENDERBUFFER_SIZE, &maxRbSize);
    Log::Info("Max render buffer size: %i", maxRbSize);

    return true;
}

void nsGLRenderTexture::Unbind() {
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    int w, h;
    App_GetPlatform()->GetClientSize(w, h);
    glViewport(0, 0, w, h);
}

nsGLRenderTexture::nsGLRenderTexture(IRenDevice &raster, const int width, const int height, const texfmt_t fmt)
    : _raster(raster), _width(width), _height(height), _fmt(fmt) {
    Log::Info("...creating render texture: %ix%i", _width, _height);
    UploadToGPU();
}

nsGLRenderTexture::~nsGLRenderTexture() {
    UnloadFromGPU();
}

bool nsGLRenderTexture::BindTarget() {
    if (!_fbo) {
        if (!UploadToGPU()) {
            glBindFramebuffer(GL_FRAMEBUFFER, 0);
            return false;
        }
    }

    glBindFramebuffer(GL_FRAMEBUFFER, _fbo);
    GL_CHECK_HOT_R("glBindFramebuffer", false);
    glViewport(0, 0, _width, _height);

    return true;
}

bool nsGLRenderTexture::Bind() {
    if (!_fbo) {
        if (!UploadToGPU()) {
            glBindTexture(GL_TEXTURE_2D, 0);
            return false;
        }
    }

    glBindTexture(GL_TEXTURE_2D, _texture);
    GL_CHECK_HOT_R("glBindTexture", false);

    return true;
}

void nsGLRenderTexture::EnsureSize(const int width, const int height) {
    if (_width == width && _height == height) {
        return;
    }
    Log::Info("...resize render texture: %ix%i", width, height);
    const auto active = _raster.GetRenderTarget() == this;
    if (active) _raster.RenderTextureBind(nullptr);

    UnloadFromGPU();
    _width = width;
    _height = height;
    if (UploadToGPU() && active) _raster.RenderTextureBind(this);
}

bool nsGLRenderTexture::UploadToGPU() {
    UnloadFromGPU();
    if (CreateStorage()) return true;
    UnloadFromGPU();
    return false;
}

bool nsGLRenderTexture::CreateStorage() {
    const nsGLTextureBindingScope binding;
    const nsGLFramebufferBindingScope framebufferBinding;

    // texture
    glGenTextures(1, &_texture);
    glBindTexture(GL_TEXTURE_2D, _texture);

    const auto fmt = _fmt == TF_RGBA ? GL_RGBA : GL_RGB;
    glTexImage2D(GL_TEXTURE_2D, 0, fmt, _width, _height, 0, fmt, GL_UNSIGNED_BYTE, nullptr);
    GL_CHECK_R("glTexImage2D", false);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

    // depth with stencil
    glGenTextures(1, &_zstencil);
    glBindTexture(GL_TEXTURE_2D, _zstencil);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH24_STENCIL8, _width, _height, 0,
        GL_DEPTH_STENCIL, GL_UNSIGNED_INT_24_8, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_NONE);
    GL_CHECK_R("sampled depth storage", false);

    // frame buffer object
    glGenFramebuffers(1, &_fbo);
    GL_CHECK_R("glGenFramebuffers", false);
    glBindFramebuffer(GL_FRAMEBUFFER, _fbo);

    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, _texture, 0);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, _zstencil, 0);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_STENCIL_ATTACHMENT, GL_TEXTURE_2D, _zstencil, 0);

    // check status
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        Log::Error("Can't create Frame Buffer: %i %i", _width, _height);
        return false;
    }

    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    return true;
}

void nsGLRenderTexture::UnloadFromGPU() {
    ++_bindingVersion;
    _depthView.Invalidate();
    if (_fbo) {
        Log::Info("...release render texture: %ix%i", _width, _height);

        glDeleteFramebuffers(1, &_fbo);
        _fbo = 0;
    }
    if (_zstencil) {
        glDeleteTextures(1, &_zstencil);
        _zstencil = 0;
    }
    if (_texture) {
        glDeleteTextures(1, &_texture);
        _texture = 0;
    }
}

void nsGLRenderTexture::GetSize(int &width, int &height) {
    width = _width;
    height = _height;
}

bool nsGLRenderTexture::nsDepthView::Bind() {
    if (!_owner._fbo && !_owner.UploadToGPU()) return false;
    glBindTexture(GL_TEXTURE_2D, _owner._zstencil);
    return true;
}

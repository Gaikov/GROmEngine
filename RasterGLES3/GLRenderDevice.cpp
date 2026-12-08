//
// Created by Roman on 10/07/2019.
//

#include "nsLib/math/ScissorRect.h"
#include "GLRenderDevice.h"
#include "GLTexture.h"
#include "GLVertexBuffer.h"
#include "GLUtils.h"
#include "Core/Config.h"
#include "Core/RenderStats.h"
#include "Core/sys.h"

static GLRenderDevice *g_shared = nullptr;

IRenDevice *GetRenDevice()
{
	if (!g_shared)
	{
        g_shared = new GLRenderDevice();
	}
	return g_shared;
}

GLRenderDevice::GLRenderDevice() :
		_quadBuff(nullptr),
		_projMatrix(1),
		_viewMatrix(1) {
}

static GLADapiproc getProcAddr(const char *name) {
	return App_GetPlatform()->GetProcAddr(name);
}

bool GLRenderDevice::Init(void *wnd)
{
	Log::Info("*****************************************");
	Log::Info("+       initializing GL renderer        +");
	Log::Info("*****************************************");

	if (!gladLoadGLES2(getProcAddr)) {
		Sys_FatalError("Failed to initialize GLAD");
		return false;
	}

	GLint stencilBits = 0;
	glGetIntegerv(GL_STENCIL_BITS, &stencilBits);
	Log::Info("stencil bits: %i", stencilBits);

    g_cfg->RegCmd("r_restart", [this](int, const char *[]) { _queryRestart = true; });
    g_cfg->RegCmd("r_texkeys", [this](int argc, const char* argv[]) {_textures.DumpKeys();});

	Log::Info("GL Vendor: %s", glGetString(GL_VENDOR));
	Log::Info("GL Renderer: %s", glGetString(GL_RENDERER));
	Log::Info("GL Version: %s", glGetString(GL_VERSION));
    _textureFormat = GLTexture::GetUploadFormat();
    Log::Info("GLES3 texture formats: GL_RGBA8, GL_RGBA4 (startup quality %d bits)", _textureFormat == GL_RGBA4 ? 16 : 32);

	_quadBuff = dynamic_cast<GLVertexBuffer *>(VerticesCreate(4, 6, true, false));

	// 3 |-------| 2
	//   |      /|
	//   |    /  |
	//   |  /    |
	//   |/      |
	// 0 |-------| 1

	auto i = _quadBuff->GetWriteIndices();
	i[0] = 0;
	i[1] = 1;
	i[2] = 2;

	i[3] = 0;
	i[4] = 2;
	i[5] = 3;

	_shaders.Init();
    _stencils.Init();
	_renderTextures.Init();

	return PrepareOpenGL();
}

bool GLRenderDevice::PrepareOpenGL() {
    _modes.ApplyConfiguredMode(*App_GetPlatform());
    if (Sys_IsExit()) {
        return false;
    }
    auto width = 0, height = 0;
    App_GetPlatform()->GetClientSize(width, height);
    glViewport(0, 0, width, height);
    GL_CHECK_R("glViewport", false)

	_shaders.programs.Bind(nullptr, true);
	InitSamplers();

	_renderTextureBound = false;
	glFrontFace(GL_CCW);
	GL_CHECK_R("glFrontFace", false)
	ApplyProjectionMatrix();

    ResetScissorRect();
	glDepthFunc(GL_LEQUAL);

	return true;
}

void GLRenderDevice::CleanupOpenGL() {
	ReleaseSamplers();
	_shaders.Apply(nullptr);
	_textures.BindTexture(nullptr);
    _textures.BindTexture(nullptr, 1);
	_shaders.programs.Bind(nullptr, true);
}

void GLRenderDevice::Release() {
    _scissorEnabled = false;
    _scissorRect = {};
	Log::Info("*****************************************");
	Log::Info("+         releasing GL renderer         +");
	Log::Info("*****************************************");

	CleanupOpenGL();
	_sceneActive = false;

	_shaders.Release();

	Log::Info("...releasing textures");
	_textures.ReleaseAll();

	Log::Info("...releasing render textures");
	_renderTextures.Release();

	Log::Info("...releasing vertex buffers: %i", _allocatedVBS.size());
	for (const auto vb : _allocatedVBS) {
		delete vb;
	}
	_allocatedVBS.clear();

	delete g_shared;
	g_shared = nullptr;
}

const rasterConfig_t *GLRenderDevice::GetCurrentConfig()
{
	return &_modes.GetConfig();
}

void GLRenderDevice::SetColor(const float *c)
{
	_currentColor = c;
}

ITexture *GLRenderDevice::TextureLoad(const char *filename, texfmt_t fmt, int flags)
{
	return _textures.GetTexture(filename, flags);
}

const char * GLRenderDevice::TextureGetPath(ITexture *t) {
	if (const auto tex = dynamic_cast<const GLTexture *>(t)) {
		return tex->GetPath();
	}
	return nullptr;
}

ITexture *GLRenderDevice::TextureGenerate(int width, int height, const void *data, texfmt_t fmt, bool mipmap)
{
	auto bmData = nsBitmapData::Create(width, height);
	bmData->SetData(data);
	return _textures.CreateFromBitmapData(bmData);
}

void GLRenderDevice::TextureRelease(ITexture *texture)
{
	auto t = dynamic_cast<GLTexture *>(texture);
	if (t)
	{
		_textures.ReleaseResource(t);
	}
}

void GLRenderDevice::TextureBind(ITexture *texture, unsigned slot) {
    assert(slot < 2);
    if (slot >= 2) return;
    const auto t = dynamic_cast<nsGLBaseTexture *>(texture);
    _textures.BindTexture(t, slot);
    if (slot == 0) _shaders.programs.SetTextureBound(_textures.HasBoundTexture());
    ApplySampler();
}

void GLRenderDevice::TextureTranform(const float *offs2, const float *scale2) {
    nsMatrix m;
    m.Identity();
    if (offs2) m.SetPos(offs2);
    if (scale2) m.Scale(scale2[0], scale2[1], 1);
	_shaders.programs.SetTextureMatrix(m);
}

IRenState *GLRenderDevice::StateLoad(const char *fileName)
{
	return _shaders.GetResource(fileName, 0);
}

const char * GLRenderDevice::StateGetPath(IRenState *state) {
	if (const auto shader = dynamic_cast<const GLShader *>(state)) {
		return shader->GetPath();
	}
	return nullptr;
}

void GLRenderDevice::StateRelease(IRenState *state)
{
	auto shader = dynamic_cast<GLShader *>(state);
	_shaders.ReleaseResource(shader);
}

void GLRenderDevice::StateApply(IRenState *state)
{
	auto shader = dynamic_cast<GLShader *>(state);
	_shaders.Apply(shader);
	ApplySampler();
}

void GLRenderDevice::SetScissorRect(const nsRect &rect) {
    int width, height;
    if (const auto target = GetRenderTarget()) target->GetSize(width, height);
    else App_GetPlatform()->GetClientSize(width, height);
    _scissorRect = nsScissorRect::Normalize(rect, width, height);
    _scissorEnabled = true;
    ApplyScissor();
}

void GLRenderDevice::ResetScissorRect() {
    _scissorEnabled = false;
    _scissorRect = {};
    ApplyScissor();
}

nsRect GLRenderDevice::ToGLScissorRect(const nsRect &rect, int targetHeight, bool renderTexture) {
    // Render textures already flip projection Y to the engine texture convention.
    return {rect.x, renderTexture ? rect.y : float(targetHeight) - rect.y - rect.height, rect.width, rect.height};
}

void GLRenderDevice::ApplyScissor() {
    if (!_scissorEnabled) {
        glDisable(GL_SCISSOR_TEST);
        return;
    }
    int width, height;
    if (const auto target = GetRenderTarget()) target->GetSize(width, height);
    else App_GetPlatform()->GetClientSize(width, height);
    const auto rect = ToGLScissorRect(_scissorRect, height, _renderTextureBound);
    glEnable(GL_SCISSOR_TEST);
    glScissor(int(rect.x), int(rect.y), int(rect.width), int(rect.height));
}

void GLRenderDevice::ClearScene(uint flags, const nsColor &color) {
    GLbitfield glBits = 0;
    if (flags & CLR_CBUFF) {
        glClearColor(color.r, color.g, color.b, color.a);
        glBits |= GL_COLOR_BUFFER_BIT;
    }
    if (flags & CLR_ZBUFF) {
        glBits |= GL_DEPTH_BUFFER_BIT;
        glDepthMask(GL_TRUE);
    }
    if (CLR_STENCIL & flags) {
        glBits |= GL_STENCIL_BUFFER_BIT;
    }
    if (_scissorEnabled) glDisable(GL_SCISSOR_TEST);
    glClear(glBits);
    if (_scissorEnabled) ApplyScissor();
    GL_CHECK_HOT_R("glClear",)
}

bool GLRenderDevice::BeginScene() {
    if (Sys_IsExit()) {
        return false;
    }
    if (_queryRestart) {
        _queryRestart = false;
        CleanupOpenGL();
        if (!PrepareOpenGL()) {
            return false;
        }
    }

    if (const auto format = GLTexture::GetUploadFormat(); format != _textureFormat) {
        _textureFormat = format;
        _textures.UnloadFromGPU();
    }
    UpdateTextureFilter();
    ResetScissorRect();
	int w, h;
	App_GetPlatform()->GetClientSize(w, h);
	glViewport(0, 0, w, h);
	++_frameSerial;
	_sceneActive = true;

	return true;
}

//---------------------------------------------------------
// GLRenderDevice::CaptureScreen:
//---------------------------------------------------------
nsBitmapData::tSP GLRenderDevice::CaptureScreen() {
	if (!_sceneActive) {
		return nullptr;
	}

	int width = 0;
	int height = 0;
	App_GetPlatform()->GetClientSize(width, height);
	if (width <= 0 || height <= 0) {
		return nullptr;
	}

	auto bitmap = nsBitmapData::Create(width, height);
	GLint readFramebuffer = 0;
	GLint packAlignment = 0;
	glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &readFramebuffer);
	glGetIntegerv(GL_PACK_ALIGNMENT, &packAlignment);
	glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
	glPixelStorei(GL_PACK_ALIGNMENT, 1);

	while (glGetError() != GL_NO_ERROR) {}
	glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, bitmap->GetWriteData());
	const auto readError = glGetError();

	glPixelStorei(GL_PACK_ALIGNMENT, packAlignment);
	glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(readFramebuffer));
	if (readError != GL_NO_ERROR) {
		Log::Error("Unable to read screen pixels: GL error 0x%x", readError);
		return nullptr;
	}

	auto pixels = bitmap->GetWriteData();
	for (auto y = 0; y < height / 2; ++y) {
		auto top = pixels + y * width;
		auto bottom = pixels + (height - y - 1) * width;
		for (auto x = 0; x < width; ++x) {
			std::swap(top[x], bottom[x]);
		}
	}
	for (auto index = 0; index < width * height; ++index) {
		pixels[index].a = 255;
	}

	return bitmap;
}

void GLRenderDevice::EndScene()
{
	glFlush();
	_sceneActive = false;
}

void GLRenderDevice::ApplyProjectionMatrix()
{
	nsMatrix projView = _viewMatrix * _projMatrix;
	if (_renderTextureBound) {
		// OpenGL framebuffers have a bottom-left origin, while engine textures
		// use V=0 for the top row. Flip clip-space Y while writing so render
		// textures have the same orientation as bitmap-backed textures.
		nsMatrix flipY;
		flipY.Identity();
		flipY._22 = -1;
		projView = projView * flipY;
	}
	_shaders.programs.SetProjViewMatrix(projView);
}

void GLRenderDevice::LoadProjMatrix(const float *m)
{
	_projMatrix = m;
	ApplyProjectionMatrix();
}

void GLRenderDevice::LoadViewMartix(const float *m)
{
	_viewMatrix = m;
	ApplyProjectionMatrix();
}

void GLRenderDevice::LoadMatrix(const float *m)
{
	_shaders.programs.SetModelMatrix(m);
}

void GLRenderDevice::DrawLinedSprite(float x1, float y1, float x2, float y2, float width, float height)
{
	nsVec2 p1(x1, y1);
	nsVec2 dir = (nsVec2(x2, y2) - p1) * 0.5f;
	p1 += dir;
	dir.Norm();

	nsVec2 down = dir.GetRight();

	p1 -= dir * width * 0.5f;
	p1 -= down * height * 0.5f;

	dir         = dir * width;
	down        = down * height;

	vbVertex_t spr[4];
	spr[1].SetUV(0, 1);
	spr[2].SetUV(1, 1);
	spr[3].SetUV(1, 0);

	spr[0].v.x = p1.x;
	spr[0].v.y = p1.y;

	nsVec2 tmp = p1 + down;
	spr[1].v.x = tmp.x;
	spr[1].v.y = tmp.y;

	tmp = tmp + dir;
	spr[2].v.x = tmp.x;
	spr[2].v.y = tmp.y;

	tmp = p1 + dir;
	spr[3].v.x = tmp.x;
	spr[3].v.y = tmp.y;

	DrawQuad(spr);
}

IVertexBuffer *GLRenderDevice::VerticesCreate(uint vertsCount, uint indexCount, bool dynamic, bool useColors) {
	const auto vb = new GLVertexBuffer(&_textures, vertsCount, indexCount, dynamic, useColors);
	_allocatedVBS.push_back(vb);
	return vb;
}

void GLRenderDevice::VerticesRelease(IVertexBuffer *vb)
{
	auto glvb = dynamic_cast<GLVertexBuffer *>(vb);

	const auto it = std::find(_allocatedVBS.begin(), _allocatedVBS.end(), vb);
	if (it != _allocatedVBS.end()) {
		_allocatedVBS.erase(it);
		delete glvb;
	}
}

void GLRenderDevice::VerticesDraw(IVertexBuffer *vb)
{
    if (_scissorEnabled && (_scissorRect.width <= 0 || _scissorRect.height <= 0)) return;
    _textures.ApplyBindings();
    _shaders.programs.SetTextureBound(_textures.HasBoundTexture());
    ApplySampler();
	const auto glvb = dynamic_cast<GLVertexBuffer *>(vb);
	glvb->UseColor(_currentColor);
	glvb->Draw(_frameSerial);
}

void GLRenderDevice::DrawSprite3D(const nsVec3 &pos, float width, float height, float angle)
{
	auto   x        = _viewMatrix.GetViewX();
	auto   y        = _viewMatrix.GetViewY();

	if (angle != 0.0f)
	{
		nsMatrix m;
		m.AxisRotate(y.Cross(x), angle);
		y *= m;
		x *= m;
	}

	nsVec3 down     = -y * width;
	nsVec3 right    = x * height;
	nsVec3 origin   = pos - right / 2.0f;
	origin -= down / 2.0f;

	nsVec3     zero;
	auto       c    = 0xffffffff;
	vbVertex_t v[4] =
			           {
					           {origin,                zero, c, 0, 0},
					           {origin + down,         zero, c, 0, 1},
					           {origin + down + right, zero, c, 1, 1},
					           {origin + right,        zero, c, 1, 0}
			           };

	LoadMatrix(nsMatrix::identity);
	DrawQuad(v);
}

void GLRenderDevice::DrawChar3D(const rchar_t *ch, const nsVec3 &pos, float sx, float sy)
{
	if (!ch) return;

	float      w = ch->size[0] * sx;
	float      h = ch->size[1] * sy;
	vbVertex_t v[4];
	v[0].tu  = ch->coord[0];
	v[0].tv  = ch->coord[1] + ch->tex_size[1];

	v[1].tu  = ch->coord[0] + ch->tex_size[0];
	v[1].tv  = ch->coord[1] + ch->tex_size[1];

	v[2].tu  = ch->coord[0] + ch->tex_size[0];
	v[2].tv  = ch->coord[1];

	v[3].tu  = ch->coord[0];
	v[3].tv  = ch->coord[1];

	v[0].v.x = pos.x;
	v[0].v.y = pos.y;
	v[0].v.z = pos.z;

	v[1].v.x = pos.x + w;
	v[1].v.y = pos.y;
	v[1].v.z = pos.z;

	v[2].v.x = pos.x + w;
	v[2].v.y = pos.y + h;
	v[2].v.z = pos.z;

	v[3].v.x = pos.x;
	v[3].v.y = pos.y + h;
	v[3].v.z = pos.z;

	DrawQuad(v);
}

void
GLRenderDevice::DrawPlaneSprite(const nsVec3 &p1, const nsVec3 &p2, float width, uint wrap_count)
{
	nsVec3 l, w, dir;

	dir = -_viewMatrix.GetViewZ();

	l   = p2 - p1;

	w   = dir.Cross(l);
	w.Norm();
	w *= width / 2.0f;

	vbVertex_t v[4];
	v[0].tu = 0;
	v[0].tv = 0;
	v[1].tu = 0;
	v[1].tv = (float) wrap_count;
	v[2].tu = 1;
	v[2].tv = (float) wrap_count;
	v[3].tu = 1;
	v[3].tv = 0;

	v[0].c  = v[1].c = v[2].c = v[3].c = 0xffffffff;

	v[0].v  = p2 - w;
	v[1].v  = p1 - w;
	v[2].v  = p1 + w;
	v[3].v  = p2 + w;

	LoadMatrix(nsMatrix::identity);
	DrawQuad(v);
}

void GLRenderDevice::DrawQuad(vbVertex_t v[4])
{
    if (_scissorEnabled && (_scissorRect.width <= 0 || _scissorRect.height <= 0)) return;
    _textures.ApplyBindings();
    _shaders.programs.SetTextureBound(_textures.HasBoundTexture());
    ApplySampler();
	vbVertex_t *drawVerts = _quadBuff->GetWriteVertices();
	for (int   i          = 0; i < 4; i++)
	{
		drawVerts[i] = v[i];
	}

	_quadBuff->UseColor(_currentColor);
	_quadBuff->Draw(_frameSerial);
}

void GLRenderDevice::InvalidateResources() {
    ResetScissorRect();
    _queryRestart = true;
	_renderTextureBound = false;
	_textures.UnloadFromGPU();
	_renderTextures.UnloadFromGPU();
	for (const auto vb : _allocatedVBS) {
		vb->Invalidate();
	}
	_shaders.programs.Invalidate();
	ReleaseSamplers();
}

void GLRenderDevice::InitSamplers() {
    if (_samplers[0]) return;

    _trilinearFilter = r_tex_filter->Bool();
    const auto mipFilter = _trilinearFilter ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR_MIPMAP_NEAREST;
    glGenSamplers(SamplerCount, _samplers);
    for (auto state = 0u; state < GLShader::SamplerStateCount; ++state) {
        const auto nearest = (state & GLShader::SamplerNearest) != 0;
        const auto wrapU = (state & GLShader::SamplerClampU) ? GL_CLAMP_TO_EDGE : GL_REPEAT;
        const auto wrapV = (state & GLShader::SamplerClampV) ? GL_CLAMP_TO_EDGE : GL_REPEAT;
        const auto filter = nearest ? GL_NEAREST : GL_LINEAR;
        const auto minMipFilter = nearest ? GL_NEAREST_MIPMAP_NEAREST : mipFilter;
        for (const auto mipmapped : {false, true}) {
            const auto sampler = _samplers[GetSamplerArrayIndex(state, mipmapped)];
            glSamplerParameteri(sampler, GL_TEXTURE_MIN_FILTER, mipmapped ? minMipFilter : filter);
            glSamplerParameteri(sampler, GL_TEXTURE_MAG_FILTER, filter);
            glSamplerParameteri(sampler, GL_TEXTURE_WRAP_S, wrapU);
            glSamplerParameteri(sampler, GL_TEXTURE_WRAP_T, wrapV);
        }
    }
    for (auto &sampler : _boundSamplers) sampler = 0;
}

void GLRenderDevice::UpdateTextureFilter() {
    const auto trilinear = r_tex_filter->Bool();
    if (_trilinearFilter == trilinear) return;

    _trilinearFilter = trilinear;
    const auto mipFilter = trilinear ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR_MIPMAP_NEAREST;
    for (auto state = 0u; state < GLShader::SamplerStateCount; ++state) {
        if (state & GLShader::SamplerNearest) continue;
        const auto sampler = _samplers[GetSamplerArrayIndex(state, true)];
        glSamplerParameteri(sampler, GL_TEXTURE_MIN_FILTER, mipFilter);
    }
}

void GLRenderDevice::ReleaseSamplers() {
	if (_samplers[0]) {
		glBindSampler(0, 0);
        glBindSampler(1, 0);
		glDeleteSamplers(SamplerCount, _samplers);
		for (auto &sampler : _samplers) sampler = 0;
	}
    for (auto &sampler : _boundSamplers) sampler = 0;
}

void GLRenderDevice::ApplySampler() {
    for (auto slot = 0u; slot < 2; ++slot) {
        const GLuint sampler = _textures.HasBoundTexture(slot)
            ? _samplers[GetSamplerArrayIndex(_shaders.GetSamplerIndex(), _textures.HasBoundMipmappedTexture(slot))]
            : 0;
        if (_boundSamplers[slot] == sampler) continue;
        glBindSampler(slot, sampler);
        _boundSamplers[slot] = sampler;
        nsRenderStats::AddSamplerBind();
    }
}

IRenderTexture * GLRenderDevice::RenderTextureCreate(const int width, const int height, const texfmt_t fmt) {
	return _renderTextures.Create(*this, width, height, fmt);
}

void GLRenderDevice::RenderTextureBind(IRenderTexture *rt) {
	const auto target = dynamic_cast<nsGLRenderTexture *>(rt);
	_renderTextures.Bind(target);
	_renderTextureBound = GetRenderTarget() != nullptr;
    ResetScissorRect();

	// The clip-space Y flip reverses triangle winding. Keep the engine's
	// front-face convention unchanged for render states with culling enabled.
	glFrontFace(_renderTextureBound ? GL_CW : GL_CCW);
	GL_CHECK_HOT_R("glFrontFace",)

	// Binding a target changes the effective projection even when the caller
	// keeps the same projection matrix across render passes.
	ApplyProjectionMatrix();
}

void GLRenderDevice::RenderTextureRelease(IRenderTexture *target) {
    if (!target) return;
    if (GetRenderTarget() == target) RenderTextureBind(nullptr);
    for (auto slot = 0u; slot < 2; ++slot) {
        const auto bound = _textures.GetBoundTexture(slot);
        if (bound == dynamic_cast<nsGLBaseTexture *>(target)
            || bound == dynamic_cast<nsGLBaseTexture *>(target->GetDepthTexture())) TextureBind(nullptr, slot);
    }
    _renderTextures.Remove(dynamic_cast<nsGLRenderTexture *>(target));
}

IStencilState *GLRenderDevice::StencilLoad(const char *fileName) {
    return _stencils.GetResource(fileName, 0);
}

void GLRenderDevice::StencilRelease(IStencilState *state) {
    _stencils.ReleaseResource(dynamic_cast<nsGLStencilState *>(state), false);
}

void GLRenderDevice::StencilApply(IStencilState *state) {
    _stencils.Apply(dynamic_cast<nsGLStencilState*>(state));
}

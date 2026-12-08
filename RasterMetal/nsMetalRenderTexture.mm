//
// Created by OpenCode
//

#include "nsMetalRenderTexture.h"
#include "nsMetalRenderDevice.h"
#include "nsLib/log.h"

nsMetalRenderTexture::nsMetalRenderTexture(nsMetalRenderDevice &raster, int width, int height, texfmt_t fmt)
    : _raster(raster), _width(width), _height(height), _fmt(fmt) {
    _depthView.reset(new nsMetalRenderTexture(this));
}

nsMetalRenderTexture::~nsMetalRenderTexture() {
    ReleaseGPU();
}

bool nsMetalRenderTexture::Upload() {
    if (_colorTexture && _depthStencilTexture) return true;
    ReleaseGPU();
    if (_width <= 0 || _height <= 0) return false;

    MTLTextureDescriptor *colorDesc = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatBGRA8Unorm
                                                                                         width:_width
                                                                                        height:_height
                                                                                     mipmapped:NO];
    colorDesc.usage = MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead;
    const auto device = _raster.GetMetalDevice();
    _colorTexture = [device newTextureWithDescriptor:colorDesc];

    MTLTextureDescriptor *depthDesc = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatDepth32Float_Stencil8
                                                                                         width:_width
                                                                                        height:_height
                                                                                     mipmapped:NO];
    depthDesc.usage = MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead;
    _depthStencilTexture = [device newTextureWithDescriptor:depthDesc];

    if (!_colorTexture || !_depthStencilTexture) {
        Log::Error("Metal: failed to create render texture: %ix%i", _width, _height);
        ReleaseGPU();
        return false;
    }
    return true;
}

void nsMetalRenderTexture::ReleaseGPU() {
    _colorTexture = nil;
    _depthStencilTexture = nil;
}

void nsMetalRenderTexture::EnsureSize(int width, int height) {
    if (_width == width && _height == height) return;
    const auto active = _raster.GetRenderTarget() == this;
    if (active) _raster.RenderTextureBind(nullptr);

    _width = width;
    _height = height;
    ReleaseGPU();
    if (active && Upload()) _raster.RenderTextureBind(this);
}

void nsMetalRenderTexture::GetSize(int &width, int &height) {
    if (_depthOwner) { _depthOwner->GetSize(width, height); return; }
    width = _width;
    height = _height;
}

uint64_t nsMetalRenderTexture::GetId() {
    if (_depthOwner) return reinterpret_cast<uint64_t>(_depthOwner->GetDepthStencilTexture());
    Upload();
    return reinterpret_cast<uint64_t>(_colorTexture);
}

id<MTLTexture> nsMetalRenderTexture::GetColorTexture() {
    Upload();
    return _colorTexture;
}

id<MTLTexture> nsMetalRenderTexture::GetDepthStencilTexture() {
    Upload();
    return _depthStencilTexture;
}

bool nsMetalRenderTexture::Bind(id<MTLRenderCommandEncoder> encoder, int index) {
    if (_depthOwner) {
        auto texture = _depthOwner->GetDepthStencilTexture();
        [encoder setFragmentTexture:texture atIndex:index];
        return texture != nil;
    }
    if (!Upload()) return false;
    [encoder setFragmentTexture:_colorTexture atIndex:index];
    return true;
}

void nsMetalRenderTexture::Invalidate() {
    ReleaseGPU();
}

//
// Created by OpenCode
//
#pragma once

#include "Engine/RenDevice.h"
#include "nsMetalTexture.h"

#import <Metal/Metal.h>
#include <memory>

class nsMetalRenderDevice;

class nsMetalRenderTexture final : public IRenderTexture {
public:
    nsMetalRenderTexture(nsMetalRenderDevice &raster, int width, int height, texfmt_t fmt);
    ~nsMetalRenderTexture() override;

    void EnsureSize(int width, int height) override;
    void GetSize(int &width, int &height) override;
    uint64_t GetId() override;
    ITexture *GetDepthTexture() override { return _depthView.get(); }

    id<MTLTexture> GetColorTexture();
    id<MTLTexture> GetDepthStencilTexture();
    bool Bind(id<MTLRenderCommandEncoder> encoder, int index);
    void Invalidate();

private:
    explicit nsMetalRenderTexture(nsMetalRenderTexture *owner) : _raster(owner->_raster), _depthOwner(owner) {}
    nsMetalRenderDevice &_raster;
    nsMetalRenderTexture *_depthOwner = nullptr;
    std::unique_ptr<nsMetalRenderTexture> _depthView;
    id<MTLTexture> _colorTexture = nil;
    id<MTLTexture> _depthStencilTexture = nil;
    int _width = 0;
    int _height = 0;
    texfmt_t _fmt = TF_RGBA;

    bool Upload();
    void ReleaseGPU();
};

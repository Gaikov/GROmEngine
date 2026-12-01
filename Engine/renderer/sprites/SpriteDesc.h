// Copyright (c) 2003-2024, Roman Gaikov. All rights reserved.
//--------------------------------------------------------------------------------------------------
// file SpriteDesc.h
// author Roman Gaikov
//--------------------------------------------------------------------------------------------------
#pragma once

#include "nsLib/comm_types.h"
#include "nsLib/Vec2.h"
#include "nsLib/color.h"
#include "Engine/RenDevice.h"
#include "Engine/renderer/QuadsBuffer.h"
#include "nsLib/math/Rect.h"

struct script_state_t;
class nsVisualAssetsContext;
class nsScriptSaver;

struct nsSpriteDesc
{
    inline nsSpriteDesc() :
            tex(nullptr),
            tex2(1, 1) {}

	ITexture	*tex;
	nsVec2		pos;
	nsVec2		center;
	nsVec2		size;
	nsColor		color;
	nsVec2		tex1, tex2;
	bool        premultiplyAlpha = false;

    nsSpriteDesc& ResetSize();
    nsSpriteDesc& ComputeCenter();
    void GetBounds(nsRect &rect) const;
	void FlipY();
	void FlipX();

    void Draw(IRenDevice *dev) const;
    void Parse(script_state_t *ss, nsVisualAssetsContext *assets, const char *name = nullptr);
    void Save(nsScriptSaver &saver, const nsVisualAssetsContext *assets, const char *name = nullptr) const;
    static void PrepareRenderBuffer(IRenDevice *dev);
    static void ReleaseRenderBuffer();

private:
    static nsQuadsBuffer    *_buff;
};

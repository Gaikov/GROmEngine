//
// Created by Roman on 8/1/2024.
//

#include "VisualSceneRender2d.h"
#include "EngineContext.h"
#include "display/container/VisualContainer2d.h"
#include "display/context/VisualMaskManager.h"
#include "display/layouts/LayoutUpdater.h"
#include "renderer/sprites/SpriteDesc.h"

void nsVisualSceneRender2d::PrepareScene(const nsVisualContainer2d &sceneRoot) {
    std::size_t maskedNodes = !sceneRoot.masks.empty();
    sceneRoot.IterateRecursive([&](const nsVisualObject2d *node) {
        maskedNodes += !node->masks.empty();
        return true;
    });

    auto &context = nsEngineContext::Shared()->GetContext2D();
    context.GetMaskManager()->Reserve(maskedNodes);
    nsSpriteDesc::PrepareRenderBuffer(sceneRoot._device);
}

void nsVisualSceneRender2d::DrawScene(nsVisualObject2d *sceneRoot, bool updateLayouts) {
    auto &context = nsEngineContext::Shared()->GetContext2D();
    if (updateLayouts && context.updateLayouts) {
        nsLayoutUpdater::UpdateLayouts(sceneRoot);
    }

    auto mm = context.GetMaskManager();
    mm->BeginScene();
    sceneRoot->DrawNode(context);
    mm->EndScene();
}

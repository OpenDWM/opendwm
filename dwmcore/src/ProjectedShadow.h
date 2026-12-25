#pragma once

// docs/ProjectedShadow.md: OpenDWM's projected shadows (19041's CProjectedShadowScene, CProjectedShadowCaster and
// CProjectedShadowReceiver): the shadows a light throws of some visuals on others. Casters and receivers are nodes
// (MilNodeSchemas.cpp). Not in the original.

#include "CMilNode.h"

class CComposition;
class CDrawingContext;
class CMilVisual;

namespace ProjectedShadow
{
enum DrawOrder { AboveChildren = 0, BelowChildren = 1 };        // 19041's ProjectedShadowDrawOrder

bool IsReceiver(const CMilVisual &visual);
// The shadows on the visual, in its space.
HRESULT Draw(CDrawingContext *pContext, const CMilVisual &visual, DrawOrder order);
}

class CMilProjectedShadowSceneDuce final : public CMilNodeDuce
{
public:
    CMilProjectedShadowSceneDuce(CComposition *pComposition, const MilNodeSchema *pSchema);
    ~CMilProjectedShadowSceneDuce() override;
    BOOL OnChanged(NotificationEventArgs::Flags flags) override;

    // Each frame: the receivers whose shadows are no longer what they were are drawn anew.
    static void UpdateAll(CComposition *pComposition);

private:
    void Update();

    CComposition *m_pComposition;
    CMilProjectedShadowSceneDuce *m_pNext;      // CComposition::m_pShadowScenes
    UINT64 m_state;                             // a hash of all shadows
    bool m_fChanged;                            // the scene, or what a caster, receiver or light is made of
};

// docs/FilterEffects.md (OpenDWM)

#include "FilterEffectPass.h"
#include "CHwSurfaceRenderTarget.h"
#include "CMetaRenderTarget.h"

// Render targets are meta targets (GetMetaRenderTarget), hardware targets (CHwSurfaceRenderTarget, the only
// CBaseRenderTarget, whose GetType is 1024), or targets that draw nothing (the bounds pass's, 256; the dummy, 512).
HRESULT DrawFilterEffectPass(IRenderTargetInternal *pTarget, const FilterEffectPass &pass)
{
    const DWORD c_typeBaseRenderTarget = 1024;
    if (CMetaRenderTarget *pMeta = pTarget->GetMetaRenderTarget())
        return pMeta->DrawFilterEffectPass(pass);
    if (pTarget->GetType() == c_typeBaseRenderTarget)
        return static_cast<CHwSurfaceRenderTarget *>(static_cast<CBaseRenderTarget *>(pTarget))->DrawFilterEffectPass(pass);
    return S_OK;
}

namespace
{
CHwSurfaceRenderTarget *AsHwTarget(IRenderTargetInternal *pTarget)
{
    const DWORD c_typeBaseRenderTarget = 1024;
    return pTarget && pTarget->GetType() == c_typeBaseRenderTarget
               ? static_cast<CHwSurfaceRenderTarget *>(static_cast<CBaseRenderTarget *>(pTarget)) : nullptr;
}
}

HRESULT CopyTargetPixels(IRenderTargetInternal *pTarget, const RECT &rc, IRenderTargetInternal *pCopy)
{
    CMetaRenderTarget *pMeta = pTarget->GetMetaRenderTarget(), *pMetaCopy = pCopy->GetMetaRenderTarget();
    if (pMeta && pMetaCopy)
        return pMeta->CopyPixels(rc, pMetaCopy);
    CHwSurfaceRenderTarget *pFrom = AsHwTarget(pTarget), *pTo = AsHwTarget(pCopy);
    UINT cx = 0, cy = 0;
    if (!pFrom || !pTo || FAILED(pFrom->GetSize(&cx, &cy)))
        return S_OK;
    const RECT rcTarget = {0, 0, static_cast<LONG>(cx), static_cast<LONG>(cy)};
    RECT rcPart;
    if (!IntersectRect(&rcPart, &rc, &rcTarget))
        return S_OK;
    return pFrom->CopyRectTo(rcPart, pTo, {rcPart.left - rc.left, rcPart.top - rc.top});
}

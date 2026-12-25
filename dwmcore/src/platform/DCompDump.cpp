// PORT10: the decoded trees under the hwnd targets, into dwmcore's log (DCompDump.h; docs/dcomp-plan.md D2g).

#include "platform/DCompDump.h"

#include <windows.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "CComposition.h"
#include "CMilCompositionBrushDuce.h"
#include "CMILMatrix.h"
#include "CMilAnimationDuce.h"
#include "CMilSharedSectionDuce.h"
#include "CMilCompositionSurfaceBitmapDuce.h"
#include "CMilGeometryDuce.h"
#include "CMilKeyframeAnimationDuce.h"
#include "CMilKeyframeSequence.h"
#include "CMilPathGeometryDuce.h"
#include "CMilPrimitiveGroupDuce.h"
#include "CMilSlaveHandleTable.h"
#include "CMilTransformDuce.h"
#include "CMilTransformGroupDuce.h"
#include "CMilVisual.h"
#include "CShapeBase.h"
#include "CWindowNode.h"
#include "Matrix3D.h"
#include "SharedVisuals.h"
#include "platform/DCompDecoder.h"
#include "platform/Log.h"

namespace
{
const UINT c_cMaxTargets = 64;
const UINT c_cMaxLinesPerTarget = 400;
const UINT c_cMaxDepth = 48;
const UINT c_cMaxAnimations = 200;
const UINT c_cOpcodes = 704;               // above every build's

bool s_fRead;
DWORD s_value;
DWORD s_tLastPoll;
UINT s_cLines;

// _vsnwprintf only (Log.cpp): no other printf is the original's import.
void Format(wchar_t *psz, size_t cch, const wchar_t *pszFormat, ...)
{
    va_list args;
    va_start(args, pszFormat);
    int c = _vsnwprintf(psz, cch - 1, pszFormat, args);
    va_end(args);
    if (c < 0)
        c = static_cast<int>(cch) - 1;
    *(psz + c) = 0;
}

// pszText after what psz holds, cut to cch.
void Append(wchar_t *psz, size_t cch, const wchar_t *pszText)
{
    size_t ich = wcslen(psz);
    if (ich + 1 < cch)
        Format(psz + ich, cch - ich, L"%s", pszText);
}

UINT Id(const void *p)
{
    return static_cast<UINT>(reinterpret_cast<UINT_PTR>(p));
}

// The trace (Trace): the value that started it, and how many commands it still logs.
DWORD s_traceValue;
UINT s_cTrace;

UINT TraceU32(const BYTE *p, UINT cb, UINT ib)
{
    UINT u = 0;
    if (ib + sizeof(u) <= cb)
        memcpy(&u, p + ib, sizeof(u));
    return u;
}

// The resource of a handle as the dump names it, 0 when the channel has none.
UINT TraceId(CMilSlaveHandleTable *pTable, UINT h)
{
    if (!pTable || !h)
        return 0;
    MIL_RESOURCE_TYPE type = pTable->GetObjectType(h);
    return type != TYPE_NULL ? Id(pTable->GetResource(h, type)) : 0;
}

// The visual in its parent's space, as the walkers compose it (CMilVisual::GetTransform3D, GetOffset3D).
void LocalMatrix(CMilVisual *pVisual, CMILMatrix *pMatrix)
{
    if (FAILED(pVisual->GetTransform3D(pMatrix)))
        pMatrix->SetToIdentity();
    CMILMatrix offset;
    pVisual->GetOffset3D(&offset);
    pMatrix->Multiply(offset);
    CMILMatrix correction;                  // D5c: a transform parent's correction, as the walkers push it first
    if (pVisual->GetTransformParentCorrection(nullptr, &correction))
        pMatrix->Multiply(correction);
}

// The visual's space to the top of its tree.
void TopMatrix(CMilVisual *pVisual, CMILMatrix *pMatrix)
{
    LocalMatrix(pVisual, pMatrix);
    for (CMilVisual *p = pVisual->GetParent(); p; p = p->GetParent())
    {
        CMILMatrix local;
        LocalMatrix(p, &local);
        pMatrix->Multiply(local);
    }
}

// rc's bounding box under the matrix (projected: Matrix3D::TransformBounds), as "l,t,r,b".
void FormatRect(wchar_t *psz, size_t cch, const CMilRectF &rc, const CMILMatrix &m)
{
    CMilRectF rcOut;
    Matrix3D::TransformBounds(m, rc, &rcOut);
    Format(psz, cch, L"%.0f,%.0f,%.0f,%.0f", rcOut.left, rcOut.top, rcOut.right, rcOut.bottom);
}

// A SpriteVisual's brush (CMilCompositionBrushDuce.h): its kind, a colour's or an effect's tint, and the inputs of an
// effect, a mask and a nine-grid, appended to psz.
void FormatBrush(wchar_t *psz, size_t cch, const CMilCompositionBrushDuce *pBrush, UINT depth)
{
    size_t ich = wcslen(psz);
    if (ich + 1 >= cch)
        return;
    wchar_t *pszEnd = psz + ich;
    const size_t cchEnd = cch - ich;
    if (!pBrush)
    {
        Format(pszEnd, cchEnd, L"-");
    }
    else if (depth > 4)
    {
        Format(pszEnd, cchEnd, L"...");
    }
    else if (pBrush->IsOfType(TYPE_COLORBRUSH))
    {
        const D3DCOLORVALUE &c = static_cast<const CMilColorBrushDuce *>(pBrush)->m_color;
        Format(pszEnd, cchEnd, L"color %.2f,%.2f,%.2f,%.2f", c.r, c.g, c.b, c.a);
    }
    else if (pBrush->IsOfType(TYPE_SURFACEBRUSH))
    {
        // Its surface: a primitive group, none (no handle, or one of a type the decoder did not create), no buffer yet,
        // or the buffer.
        const CMilSurfaceBrushDuce *pSurfaceBrush = static_cast<const CMilSurfaceBrushDuce *>(pBrush);
        const CMilCompositionSurfaceBitmapDuce *pSurface = pSurfaceBrush->m_pSurface;
        IMILBitmapSource *pBitmap = pSurface ? pSurface->GetBitmapNoRef() : nullptr;
        UINT width = 0, height = 0;
        if (CMilPrimitiveGroupDuce *pGroup = pSurfaceBrush->m_pGroup)
            Format(pszEnd, cchEnd, L"surface group %08X (%u states), source %d,%d,%d,%d", Id(pGroup), pGroup->m_cStates,
                   pSurfaceBrush->m_rcSource[0], pSurfaceBrush->m_rcSource[1], pSurfaceBrush->m_rcSource[2],
                   pSurfaceBrush->m_rcSource[3]);
        else if (!pSurface)
            Format(pszEnd, cchEnd, L"surface (none)");
        else if (!pBitmap || FAILED(pBitmap->GetSize(&width, &height)))
            Format(pszEnd, cchEnd, L"surface %08X (no buffer)", Id(pSurface));
        else
            Format(pszEnd, cchEnd, L"surface %08X %ux%u", Id(pSurface), width, height);
    }
    else if (pBrush->IsOfType(TYPE_WINDOWBACKDROPBRUSH))
    {
        Format(pszEnd, cchEnd, L"window backdrop");
    }
    else if (pBrush->IsOfType(TYPE_BACKDROPBRUSH))
    {
        Format(pszEnd, cchEnd, L"backdrop");
    }
    else if (pBrush->IsOfType(TYPE_MASKBRUSH))
    {
        const CMilMaskBrushDuce *pMask = static_cast<const CMilMaskBrushDuce *>(pBrush);
        Format(pszEnd, cchEnd, L"mask(");
        FormatBrush(psz, cch, pMask->m_pSource, depth + 1);
        Append(psz, cch, L"; ");
        FormatBrush(psz, cch, pMask->m_pMask, depth + 1);
        Append(psz, cch, L")");
    }
    else if (pBrush->IsOfType(TYPE_NINEGRIDBRUSH))
    {
        Format(pszEnd, cchEnd, L"ninegrid(");
        FormatBrush(psz, cch, static_cast<const CMilNineGridBrushDuce *>(pBrush)->m_pSource, depth + 1);
        Append(psz, cch, L")");
    }
    else if (pBrush->IsOfType(TYPE_EFFECTBRUSH))
    {
        const CMilEffectBrushDuce *pEffect = static_cast<const CMilEffectBrushDuce *>(pBrush);
        D3DCOLORVALUE tint;
        if (pEffect->TryGetTintColor(&tint))
            Format(pszEnd, cchEnd, L"effect tint %.2f,%.2f,%.2f,%.2f (", tint.r, tint.g, tint.b, tint.a);
        else
            Format(pszEnd, cchEnd, L"effect (");
        for (UINT i = 0; i < CMilEffectBrushDuce::c_cMaxInputs; i++)
        {
            if (!pEffect->m_rgpInputs[i])
                continue;
            wchar_t szIndex[8];
            Format(szIndex, ARRAYSIZE(szIndex), L"%u: ", i);
            Append(psz, cch, szIndex);
            FormatBrush(psz, cch, pEffect->m_rgpInputs[i], depth + 1);
            Append(psz, cch, L"; ");
        }
        Append(psz, cch, L")");
    }
    else
    {
        Format(pszEnd, cchEnd, L"brush");
    }
}

// The content: a primitive group (its states, surfaces and masks, bounds), a surface bitmap (its buffer), a brush, or
// other.
void FormatContent(wchar_t *psz, size_t cch, CMilSlaveResource *pContent, const CMILMatrix &world)
{
    wchar_t szRect[64];
    if (!pContent)
    {
        Format(psz, cch, L"-");
    }
    else if (pContent->IsOfType(TYPE_PRIMITIVEGROUP))
    {
        CMilPrimitiveGroupDuce *pGroup = static_cast<CMilPrimitiveGroupDuce *>(pContent);
        FormatRect(szRect, ARRAYSIZE(szRect), pGroup->GetBounds(), world);
        Format(psz, cch, L"group %u states, %u/%u/%u surfaces/masks/resources, bounds %.0f,%.0f,%.0f,%.0f at %s",
               pGroup->m_cStates, pGroup->m_cSurfaces, pGroup->m_cMaskSurfaces, pGroup->m_cSurfaceResources,
               pGroup->GetBounds().left, pGroup->GetBounds().top, pGroup->GetBounds().right,
               pGroup->GetBounds().bottom, szRect);
    }
    else if (pContent->IsOfType(TYPE_COMPOSITIONSURFACEBITMAP))
    {
        IMILBitmapSource *pBitmap = static_cast<CMilCompositionSurfaceBitmapDuce *>(pContent)->GetBitmapNoRef();
        UINT width = 0, height = 0;
        if (!pBitmap || FAILED(pBitmap->GetSize(&width, &height)))
        {
            Format(psz, cch, L"surface, no buffer");
            return;
        }
        FormatRect(szRect, ARRAYSIZE(szRect), CMilRectF(0.0f, 0.0f, (float)width, (float)height), world);
        Format(psz, cch, L"surface %ux%u at %s", width, height, szRect);
    }
    else if (pContent->IsOfType(TYPE_COMPOSITIONBRUSH))
    {
        Format(psz, cch, L"brush ");
        FormatBrush(psz, cch, static_cast<CMilCompositionBrushDuce *>(pContent), 0);
    }
    else
    {
        Format(psz, cch, L"other content");
    }
}

void FormatClip(wchar_t *psz, size_t cch, CMilGeometryDuce *pClip, const CMILMatrix &world)
{
    CShapeBase *pShape = nullptr;
    CMilRectF rc;
    if (!pClip)
    {
        Format(psz, cch, L"-");
        return;
    }
    if (FAILED(pClip->GetShapeData(&pShape)) || !pShape || FAILED(pShape->GetTightBounds(rc)))
    {
        Format(psz, cch, L"?");
        return;
    }
    wchar_t szRect[64];
    FormatRect(szRect, ARRAYSIZE(szRect), rc, world);
    Format(psz, cch, L"%.0f,%.0f,%.0f,%.0f at %s", rc.left, rc.top, rc.right, rc.bottom, szRect);
}

// A group's states (the first few): which surface and mask each uses, and its first primitive with its layer; then the
// buffer sizes of its surface resources (the header's counts split them into surfaces, then masks).
void DumpGroup(CMilPrimitiveGroupDuce *pGroup, int indent)
{
    for (UINT i = 0; i < pGroup->m_cStates && i < 4; ++i)
    {
        const PrimitiveBuffer::DrawingState &state = *(pGroup->m_pStates + i);
        wchar_t szFirst[160], szMaps[240];
        Format(szFirst, ARRAYSIZE(szFirst), L"-");
        szMaps[0] = 0;
        UINT64 cbFirst = sizeof(PrimitiveBuffer::Primitive) + (state.cLayers ? sizeof(PrimitiveBuffer::Layer) : 0);
        if (state.cPrimitives && static_cast<UINT64>(state.ibPrimitives) + cbFirst <= pGroup->m_cbPrimitives)
        {
            PrimitiveBuffer::Primitive p;
            PrimitiveBuffer::Layer l = {};
            memcpy(&p, pGroup->m_pbPrimitives + state.ibPrimitives, sizeof(p));
            if (state.cLayers)
                memcpy(&l, pGroup->m_pbPrimitives + state.ibPrimitives + sizeof(p), sizeof(l));
            Format(szFirst, ARRAYSIZE(szFirst), L"%.0f,%.0f,%.0f,%.0f M %.3g %.3g %.3g %.3g %.1f %.1f; colour %.2f %.2f "
                   L"%.2f %.2f", p.left, p.top, p.right, p.bottom, p.m11, p.m12, p.m21, p.m22, p.dx, p.dy,
                   l.color[0], l.color[1], l.color[2], l.color[3]);
            Format(szMaps, ARRAYSIZE(szMaps), L"surface %.4g %.4g %.4g %.4g %.4g %.4g clamp %.4g %.4g %.4g %.4g; mask "
                   L"%.4g %.4g %.4g %.4g %.4g %.4g clamp %.4g %.4g %.4g %.4g", l.surface[0], l.surface[1],
                   l.surface[2], l.surface[3], l.surface[4], l.surface[5], l.surface[6], l.surface[7], l.surface[8],
                   l.surface[9], l.mask[0], l.mask[1], l.mask[2], l.mask[3], l.mask[4], l.mask[5], l.mask[6],
                   l.mask[7], l.mask[8], l.mask[9]);
        }
        PlatformLog::Write(L"dump: %*s  state %u: flags %X, %u layers, %u primitives, surface %d, mask %d; first %s", indent,
                           L"", i, state.flags, state.cLayers, state.cPrimitives, static_cast<int>(state.iSurface),
                           static_cast<int>(state.iMask), szFirst);
        if (szMaps[0])
            PlatformLog::Write(L"dump: %*s    %s", indent, L"", szMaps);
    }
    wchar_t szSizes[160];
    size_t cch = 0;
    szSizes[0] = 0;
    for (UINT i = 0; i < pGroup->m_cSurfaceResources && i < 8 && cch + 24 < ARRAYSIZE(szSizes); ++i)
    {
        IMILBitmapSource *pBitmap = (*(pGroup->m_rgpSurfaces + i))->GetBitmapNoRef();
        UINT width = 0, height = 0;
        if (pBitmap)
            pBitmap->GetSize(&width, &height);
        Format(szSizes + cch, ARRAYSIZE(szSizes) - cch, pBitmap ? L" %ux%u" : L" none", width, height);
        while (szSizes[cch])
            ++cch;
    }
    if (pGroup->m_cSurfaceResources)
        PlatformLog::Write(L"dump: %*s  resources:%s", indent, L"", szSizes);
}

void DumpTransform(CMilTransformDuce *pTransform, int indent, UINT level);

void DumpSubtree(CMilVisual *pVisual, const CMILMatrix &parent, double parentOpacity, UINT depth)
{
    if (s_cLines >= c_cMaxLinesPerTarget)
    {
        if (s_cLines++ == c_cMaxLinesPerTarget)
            PlatformLog::Write(L"dump:   (more)");
        return;
    }
    ++s_cLines;
    CMILMatrix world;
    LocalMatrix(pVisual, &world);
    world.Multiply(parent);
    double opacity = parentOpacity * pVisual->GetRenderOpacity();
    wchar_t szTransform[96], szClip[96], szContent[384];
    CMILMatrix transform;
    if (!pVisual->HasTransform())
        Format(szTransform, ARRAYSIZE(szTransform), L"-");
    else if (FAILED(pVisual->GetTransform3D(&transform)))
        Format(szTransform, ARRAYSIZE(szTransform), L"?");
    else
        Format(szTransform, ARRAYSIZE(szTransform), L"%.3g %.3g %.3g %.3g %.1f %.1f w %.3g %.3g %.3g", transform.m[0],
               transform.m[1], transform.m[4], transform.m[5], transform.m[12], transform.m[13], transform.m[3],
               transform.m[7], transform.m[15]);
    FormatClip(szClip, ARRAYSIZE(szClip), pVisual->m_pClip, world);
    FormatContent(szContent, ARRAYSIZE(szContent), pVisual->m_pContent, world);
    UINT cChildren = static_cast<UINT>(pVisual->m_children.GetCount());
    PlatformLog::Write(L"dump: %*s%08X off %.1f,%.1f size %.0f,%.0f op %.2f/%.2f T %s clip %s; %s; %u children",
                       static_cast<int>(depth < 20 ? depth : 20) * 2, L"", Id(pVisual), pVisual->m_offsetX,
                       pVisual->m_offsetY, pVisual->m_layout.layoutWidth, pVisual->m_layout.layoutHeight,
                       pVisual->GetRenderOpacity(), opacity, szTransform, szClip, szContent, cChildren);
    if (pVisual->HasTransformParent())      // D5c / 19041 non-ancestor
        PlatformLog::Write(L"dump: %*s  transform parent %08X%s", static_cast<int>(depth < 20 ? depth : 20) * 2, L"",
                           Id(pVisual->m_pTransformParent),
                           pVisual->m_fTransformParentAllowNonAncestor ? L" (non-ancestor)" : L"");
    if (pVisual->m_pBackgroundTreatment)    // 19041 VISUAL_SETWINDOWBACKGROUNDTREATMENT (0x1B3)
    {
        wchar_t szTreatment[256] = {};
        FormatBrush(szTreatment, ARRAYSIZE(szTreatment), pVisual->m_pBackgroundTreatment, 0);
        PlatformLog::Write(L"dump: %*s  window background treatment: %s", static_cast<int>(depth < 20 ? depth : 20) * 2,
                           L"", szTreatment);
    }
    // D3: which transform, and a group's children (an animation's binding names one of them).
    if (CMilTransformDuce *pTransform = pVisual->m_pTransform)
        DumpTransform(pTransform, static_cast<int>(depth < 20 ? depth : 20) * 2 + 2, 0);
    if (pVisual->m_pContent && pVisual->m_pContent->IsOfType(TYPE_PRIMITIVEGROUP))
        DumpGroup(static_cast<CMilPrimitiveGroupDuce *>(pVisual->m_pContent),
                  static_cast<int>(depth < 20 ? depth : 20) * 2);
    if (depth >= c_cMaxDepth)
        return;
    for (UINT i = 0; i < cChildren; ++i)
    {
        if (CMilVisual *pChild = pVisual->m_children[i])
            DumpSubtree(pChild, world, opacity, depth + 1);
    }
}

// D3: a 2D transform: its id and matrix, and a group's children.
void DumpTransform(CMilTransformDuce *pTransform, int indent, UINT level)
{
    const CMILMatrix *p = nullptr;
    wchar_t szMatrix[96];
    if (SUCCEEDED(pTransform->GetMatrix(&p)) && p)
        Format(szMatrix, ARRAYSIZE(szMatrix), L"%.4g %.4g %.4g %.4g %.6g %.6g", p->m[0], p->m[1], p->m[4], p->m[5],
               p->m[12], p->m[13]);
    else
        Format(szMatrix, ARRAYSIZE(szMatrix), L"?");
    bool fGroup = pTransform->IsOfType(TYPE_TRANSFORMGROUP);
    PlatformLog::Write(L"dump: %*s  transform %08X%s: %s", indent, L"", Id(pTransform),
                       fGroup ? L" (group)" : pTransform->IsOfType(TYPE_MANIPULATIONTRANSFORM) ? L" (manipulation)" : L"",
                       szMatrix);
    if (fGroup && level < 3)
    {
        CMilTransformGroupDuce *pGroup = static_cast<CMilTransformGroupDuce *>(pTransform);
        for (UINT i = 0; i < pGroup->m_cChildren && i < 8; ++i)
        {
            if (CMilTransformDuce *pChild = *(pGroup->m_rgpChildren + i))
                DumpTransform(pChild, indent + 2, level + 1);
        }
    }
}

// D3: an animation, by its kernel channel and handle: its state and time, its handoff, its first primitives and its
// bindings (a visual's id is the trees').
void DumpAnimation(CMilAnimationDuce *pAnimation, UINT channel, UINT handle)
{
    double msPerTick = 1000.0 / static_cast<double>(pAnimation->m_pComposition->m_qpcFrequency.QuadPart);
    UINT64 now = pAnimation->m_pComposition->GetFrameTime();
    INT64 t = pAnimation->m_offset;
    if (!(pAnimation->m_flags & CMilAnimationDuce::Paused))
        t += static_cast<INT64>(now - pAnimation->m_qpcReference);
    PlatformLog::Write(L"dump: animation %u/%u %08X: flags %X%s, begins %+.1f ms, time %.1f ms (offset %.1f ms, "
                       L"reference %+.1f ms); handoff %u, %.3g over %.1f ms, source %08X; %u primitives, %u bindings",
                       channel, handle, Id(pAnimation), pAnimation->m_flags,
                       pAnimation->m_fRegistered ? L" registered" : L"",
                       static_cast<double>(static_cast<INT64>(pAnimation->m_qpcBegin - now)) * msPerTick,
                       static_cast<double>(t) * msPerTick, static_cast<double>(pAnimation->m_offset) * msPerTick,
                       static_cast<double>(static_cast<INT64>(pAnimation->m_qpcReference - now)) * msPerTick,
                       pAnimation->m_handoffType, pAnimation->m_handoffValue,
                       static_cast<double>(pAnimation->m_handoffDuration) * msPerTick, Id(pAnimation->m_pHandoffSource),
                       pAnimation->m_cbPrimitives / 32, pAnimation->m_bindings.GetCount());
    const BYTE *pb = pAnimation->m_pSection
                         ? pAnimation->m_pSection->Resolve(pAnimation->m_ibPrimitives, pAnimation->m_cbPrimitives)
                         : nullptr;
    for (UINT i = 0; pb && i < pAnimation->m_cbPrimitives / 32 && i < 16; ++i)
    {
        MilAnimationPrimitive p;
        memcpy(&p, pb + i * sizeof(p), sizeof(p));
        PlatformLog::Write(L"dump:   primitive %u: type %u at %.1f ms: %.4g %.4g %.4g %.4g", i, p.type,
                           static_cast<double>(p.time) * msPerTick, p.rgf[0], p.rgf[1], p.rgf[2], p.rgf[3]);
    }
    for (UINT i = 0; i < pAnimation->m_bindings.GetCount() && i < 8; ++i)
    {
        const CMilAnimationDuce::Binding &binding = pAnimation->m_bindings[i];
        PlatformLog::Write(L"dump:   binding %08X type 0x%X property %u", Id(binding.pTarget), binding.type,
                           binding.property);
    }
}

// A keyframe animation (D7e3): its target, playback and time, its engine's delay, iterations and direction, its
// first keyframes and its value.
void DumpKeyframeAnimation(CMilKeyframeAnimationDuce *pAnimation, UINT channel, UINT handle)
{
    double msPerTick = 1000.0 / static_cast<double>(pAnimation->m_pComposition->m_qpcFrequency.QuadPart);
    UINT64 now = pAnimation->m_pComposition->GetFrameTime();
    PlatformLog::Write(L"dump: keyframe animation %u/%u %08X: target %u property %u, playback %u (pending %u), rate %g, "
                       L"begins %+.1f ms, %u expressions; value %.4g %.4g %.4g",
                       channel, handle, Id(pAnimation), pAnimation->m_fHasTarget ? pAnimation->m_hTarget : 0,
                       pAnimation->m_property, pAnimation->m_playback, pAnimation->m_pendingPlayback,
                       pAnimation->m_playbackRate,
                       static_cast<double>(static_cast<INT64>(pAnimation->m_qpcBegin - now)) * msPerTick,
                       pAnimation->m_expressions.GetCount(), pAnimation->m_output.rgf[0], pAnimation->m_output.rgf[1],
                       pAnimation->m_output.rgf[2]);
    CMilKeyframeSequence *pSequence = pAnimation->m_pAnimation;
    if (!pSequence)
        return;
    PlatformLog::Write(L"dump:   flags %X, delay %d of %d ms, iterations %d (%d left), stop %u, %d ms, at %d",
                       pSequence->m_flags, pSequence->m_delayElapsed, pSequence->m_delay, pSequence->m_iterations,
                       pSequence->m_remaining, pSequence->m_stopBehavior, pSequence->m_duration,
                       pSequence->m_position);
    for (UINT i = 0; i < pSequence->m_keyframes.GetCount() && i < 16; ++i)
    {
        const CMilKeyframeSequence::Keyframe &k = pSequence->m_keyframes[i];
        PlatformLog::Write(L"dump:   keyframe %u: %d ms%s%s %.4g %.4g %.4g, interpolation %X %.3g %.3g %.3g %.3g", i, k.time,
                           k.fExpression ? L" expression" : L"", k.fStartingValue ? L" starting value" : L"",
                           k.rgValue[0], k.rgValue[1], k.rgValue[2], k.interpolation, k.rgParameters[0],
                           k.rgParameters[1], k.rgParameters[2], k.rgParameters[3]);
    }
}

// The node that holds the visual as one of its targets, in the slot's visual (CWindowNode::m_rgDCompTargets), and the
// slot; nullptr for any other visual.
CWindowNode *TargetNode(CMilVisual *pVisual, UINT *pSlot)
{
    CMilVisual *pSlotVisual = pVisual->GetParent();
    CMilVisual *pParent = pSlotVisual ? pSlotVisual->GetParent() : nullptr;
    if (!pParent || !pParent->IsOfType(TYPE_WINDOWNODE))
        return nullptr;
    CWindowNode *pNode = static_cast<CWindowNode *>(pParent);
    for (UINT slot = 0; slot < 2; ++slot)
    {
        if (pNode->m_rgDCompTargets[slot].pTarget == pVisual)
        {
            *pSlot = slot;
            return pNode;
        }
    }
    return nullptr;
}

void DumpTarget(CWindowNode *pNode, UINT slot, UINT channel, UINT handle)
{
    CMilVisual *pTarget = pNode->m_rgDCompTargets[slot].pTarget;
    CMILMatrix node;
    TopMatrix(pNode, &node);
    const RECT &rcClient = pNode->m_rcClient;
    const RECT &rcContent = pNode->m_rcContent;
    PlatformLog::Write(L"dump: target %08X (kernel channel %u handle %u, %s) under node %08X: client %d,%d,%d,%d content "
                       L"%d,%d,%d,%d, node origin at %.0f,%.0f",
                       Id(pTarget), channel, handle, slot ? L"topmost" : L"bottom", Id(pNode), rcClient.left,
                       rcClient.top, rcClient.right, rcClient.bottom, rcContent.left, rcContent.top, rcContent.right,
                       rcContent.bottom, node.m[12], node.m[13]);
    // The node's sprite clip (the window's region, or the sprite's clip): what 10240 clips a target to (D2g).
    wchar_t szClip[96];
    if (pNode->m_pSpriteClip)
        FormatClip(szClip, ARRAYSIZE(szClip), pNode->m_pSpriteClip, node);
    else
        Format(szClip, ARRAYSIZE(szClip), L"none");
    PlatformLog::Write(L"dump:   sprite clip %s (follows the window: %d)", szClip, pNode->m_fSpriteClipFollowsWindow);
    // The node and its ancestors, with the opacity they leave to the target.
    double opacity = 1.0;
    UINT cUp = 0;
    for (CMilVisual *p = pNode; p && cUp < 64; p = p->GetParent(), ++cUp)
    {
        opacity *= p->GetRenderOpacity();
        // Its place among its siblings: the walkers draw children in order, so a higher index is in front.
        UINT index = 0, cSiblings = 0;
        if (CMilVisual *pParent = p->GetParent())
        {
            cSiblings = static_cast<UINT>(pParent->m_children.GetCount());
            while (index < cSiblings && pParent->m_children[index] != p)
                ++index;
        }
        PlatformLog::Write(L"dump:   up %08X%s off %.1f,%.1f op %.2f, %u children, child %u of %u%s", Id(p),
                           p->IsOfType(TYPE_WINDOWNODE) ? L" (window node)" : L"", p->m_offsetX, p->m_offsetY,
                           p->GetRenderOpacity(), static_cast<UINT>(p->m_children.GetCount()), index, cSiblings,
                           p->GetParent() ? L"" : L": the top");
    }
    s_cLines = 0;
    DumpSubtree(pNode->m_rgDCompTargets[slot].pVisual, node, opacity, 0);     // the slot's place and clip, then the target
}
}

void DCompDump::Poll()
{
    DWORD t = GetTickCount();
    if (s_fRead && t - s_tLastPoll < 1000)
        return;
    s_tLastPoll = t;
    DWORD value = 0;
    DWORD cb = sizeof(value);
    if (RegGetValueW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\OpenDWM", L"DumpDComp", RRF_RT_REG_DWORD, nullptr, &value, &cb) !=
        ERROR_SUCCESS)
        value = 0;
    DWORD trace = 0;
    cb = sizeof(trace);
    if (RegGetValueW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\OpenDWM", L"TraceDComp", RRF_RT_REG_DWORD, nullptr, &trace, &cb) !=
        ERROR_SUCCESS)
        trace = 0;
    bool fChanged = s_fRead && value != s_value;
    bool fTrace = s_fRead && trace != s_traceValue && trace;
    if (!s_fRead)
    {
        DWORD atStart = 0;
        cb = sizeof(atStart);
        if (RegGetValueW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\OpenDWM", L"TraceDCompAtStart", RRF_RT_REG_DWORD, nullptr,
                         &atStart, &cb) == ERROR_SUCCESS && atStart)
        {
            s_cTrace = atStart;
            PlatformLog::Write(L"trace: the first %u transform, binding, manipulation and surface commands", atStart);
        }
    }
    s_fRead = true;
    s_value = value;
    s_traceValue = trace;
    if (fChanged)
        Dump();
    if (fTrace)
    {
        s_cTrace = trace;
        PlatformLog::Write(L"trace: the next %u transform, binding and manipulation commands", trace);
    }
}

void DCompDump::TraceLine(const wchar_t *pszFormat, ...)
{
    if (!s_cTrace)
        return;
    --s_cTrace;
    wchar_t sz[400];
    va_list args;
    va_start(args, pszFormat);
    int c = _vsnwprintf(sz, ARRAYSIZE(sz) - 1, pszFormat, args);
    va_end(args);
    if (c < 0)
        c = ARRAYSIZE(sz) - 1;
    *(sz + c) = 0;
    PlatformLog::Write(L"trace: %s", sz);
}

void DCompDump::Trace(UINT channel, const BYTE *pCommand, UINT cbCommand)
{
    if (!s_cTrace || cbCommand < 8)
        return;
    UINT op = TraceU32(pCommand, cbCommand, 0);
    bool fTraced = false;
    switch (op)
    {
    case 0x12:  // CHANNEL_CREATERESOURCE, CHANNEL_DELETERESOURCE {handle, type}: transforms and animations
    case 0x13:
    {
        UINT type = TraceU32(pCommand, cbCommand, 8);
        fTraced = (type >= 25 && type <= 30) || (type >= 54 && type <= 60) || type == 75;
        break;
    }
    case 0x2B: case 0x2C: case 0x76: case 0x77: case 0x7D: case 0x80: case 0xB0: case 0xB1: case 0xEC: case 0xEE:
    case 0xEF: case 0xF0: case 0xF1: case 0xF3: case 0xF4:
    case 0x90: case 0x9C: case 0x9D:    // composition surface bitmaps, a primitive group's surfaces
        fTraced = true;
        break;
    }
    if (!fTraced)
        return;
    --s_cTrace;
    CMilSlaveHandleTable *pTable = DCompDecoder::ChannelTable(channel);
    wchar_t szWords[200] = {0};
    size_t ich = 0;
    for (UINT ib = 8; ib + 4 <= cbCommand && ib < 8 + 4 * 14 && ich < ARRAYSIZE(szWords) - 12; ib += 4)
    {
        UINT u = TraceU32(pCommand, cbCommand, ib);
        // Floats for the commands made of them (transforms' values), else hex.
        if (op == 0xB0 || op == 0xEF || op == 0xF0 || op == 0xF1 || op == 0xF3)
        {
            float f;
            memcpy(&f, &u, sizeof(f));
            Format(szWords + ich, ARRAYSIZE(szWords) - ich, L" %g", (double)f);
        }
        else
        {
            Format(szWords + ich, ARRAYSIZE(szWords) - ich, L" %X", u);
        }
        ich += wcslen(szWords + ich);
    }
    UINT h = TraceU32(pCommand, cbCommand, 4);
    // The resource of the handle, and of a second one (a transform, a parent, a binding's target), as the dump names them.
    UINT h2 = (op == 0x2B || op == 0x2C || op == 0x76 || op == 0x77) ? TraceU32(pCommand, cbCommand, 8) : 0;
    PlatformLog::Write(L"trace: ch %u op 0x%X h%u=%08X%s%08X:%s", channel, op, h, TraceId(pTable, h),
                       h2 ? L" second=" : L" ", h2 ? TraceId(pTable, h2) : 0, szWords);
}

void DCompDump::Dump()
{
    CMilVisual *rgpDone[c_cMaxTargets];
    UINT cDone = 0;
    PlatformLog::Write(L"dump: the hwnd targets' trees (DumpDComp %u)", s_value);
    for (UINT channel = 1; channel < DCompDecoder::ChannelLimit(); ++channel)
    {
        CMilSlaveHandleTable *pTable = DCompDecoder::ChannelTable(channel);
        if (!pTable)
            continue;
        UINT cHandles = pTable->m_table.GetCapacity();
        for (UINT h = 1; h < cHandles; ++h)
        {
            CMilVisual *pVisual = static_cast<CMilVisual *>(pTable->GetResource(h, TYPE_VISUAL));
            UINT slot = 0;
            CWindowNode *pNode = pVisual ? TargetNode(pVisual, &slot) : nullptr;
            if (!pNode)
                continue;
            bool fDone = false;
            for (UINT i = 0; i < cDone; ++i)
                fDone = fDone || rgpDone[i] == pVisual;
            if (fDone || cDone == c_cMaxTargets)
                continue;
            rgpDone[cDone++] = pVisual;
            DumpTarget(pNode, slot, channel, h);
        }
    }
    PlatformLog::Write(L"dump: %u targets", cDone);
    SharedVisuals::Dump();

    UINT cAnimations = 0;
    for (UINT channel = 1; channel < DCompDecoder::ChannelLimit(); ++channel)
    {
        CMilSlaveHandleTable *pTable = DCompDecoder::ChannelTable(channel);
        if (!pTable)
            continue;
        UINT cHandles = pTable->m_table.GetCapacity();
        for (UINT h = 1; h < cHandles && cAnimations < c_cMaxAnimations; ++h)
        {
            if (CMilSlaveResource *p = pTable->GetResource(h, TYPE_ANIMATION))
            {
                DumpAnimation(static_cast<CMilAnimationDuce *>(p), channel, h);
                ++cAnimations;
            }
            else if (CMilSlaveResource *pKeyframes = pTable->GetResource(h, TYPE_KEYFRAMEANIMATION))
            {
                DumpKeyframeAnimation(static_cast<CMilKeyframeAnimationDuce *>(pKeyframes), channel, h);
                ++cAnimations;
            }
        }
    }
    PlatformLog::Write(L"dump: %u animations", cAnimations);

    // The commands dropped as unsupported, by the build's opcode.
    for (UINT op = 0; op < c_cOpcodes; ++op)
    {
        if (UINT64 c = DCompDecoder::UnsupportedCount(op))
            PlatformLog::Write(L"dump: command 0x%X unsupported: %llu", op, c);
    }
}

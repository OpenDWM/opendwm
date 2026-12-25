// docs/CMilSlaveRenderData.md

#include "CMilSlaveRenderData.h"
#include "CCapturedGlassColorizationParameters.h"
#include "CDrawingContext.h"
#include "CMilSolidColorBrushDuce.h"
#include "CSwRenderTargetGetBounds.h"
#include "IDrawingContext.h"
#include "TMilSlaveValue.h"
#include "CComposition.h"
#include "CMilDataStreamReader.h"
#include "CMilScheduleManager.h"
#include "CMilSlaveHandleTable.h"

// 0x7FF4E0E22C8 CMilSlaveRenderData::CMilSlaveRenderData
CMilSlaveRenderData::CMilSlaveRenderData(CComposition *pComposition)
{
    m_pScheduleRecord = nullptr;
    m_pComposition = pComposition;
}

// 0x7FF4E0F0C20 CMilSlaveRenderData::~CMilSlaveRenderData
CMilSlaveRenderData::~CMilSlaveRenderData()
{
    DestroyRenderData();
}

// 0x7FF4E0B563C CMilSlaveRenderData::IsOfType
bool CMilSlaveRenderData::IsOfType(MIL_RESOURCE_TYPE type) const
{
    return type == TYPE_RENDERDATA;
}

// 0x7FF4E0DBC34 CMilSlaveRenderData::DestroyRenderData
// Drops the resources and the instructions.
void CMilSlaveRenderData::DestroyRenderData()
{
    for (UINT i = 0; i < m_resources.GetCount(); i++)
    {
        UnRegisterNotifierInternal(m_resources[i]);
        m_resources[i] = nullptr;
    }
    m_resources.SetCount(0);
    if (m_pScheduleRecord)
        m_pComposition->GetScheduleManager()->Unschedule(&m_pScheduleRecord);
    m_stream.Reset();
}

// 0x7FF4E0DBCC0 CMilSlaveRenderData::ProcessUpdate
// Replaces the content with the command's instructions (cbData bytes after the command; empty when 0).
HRESULT CMilSlaveRenderData::ProcessUpdate(CMilSlaveHandleTable *pTable, const MILCMD_RENDERDATA *pCmd,
                                           const void *pvData, UINT cbData)
{
    HRESULT hr = S_OK;
    DestroyRenderData();

    if (pCmd->cbData)
    {
        if (cbData != pCmd->cbData)
        {
            hr = UCEERR_MALFORMEDPACKET;
            DoStackCapture(hr, 84);
            DestroyRenderData();
            return hr;
        }

        m_stream.Reset();
        hr = m_stream.AddBlockData(pvData, cbData);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 92);
        }
        else
        {
            hr = GetHandles(pTable);
            if (FAILED(hr))
                DoStackCapture(hr, 98);
        }
        if (FAILED(hr))
        {
            DestroyRenderData();
            return hr;
        }
    }

    NotifyOnChanged(NotificationEventArgs::None);
    return hr;
}

// PORT10: not in the original (docs/dcomp-plan.md D2h). The content of dwmcore's own visual that draws a visual of another
// tree (CWindowNode::CopyDCompTargets: a node clone's view of its source's DirectComposition target, as 10240's
// CHwndBitmap draws one, 10240 dwmcore 0x180006F90): the one record a client's DrawVisual is (udwm's
// CDrawVisualTreeInstruction), the visual resource 1, its notifier registered as GetHandles registers it.
HRESULT CMilSlaveRenderData::SetDrawVisual(CMilVisual *pVisual)
{
    DestroyRenderData();
    const UINT rgRecord[3] = {sizeof(rgRecord), MilRenderDataOp::DrawVisual, 1};
    HRESULT hr = m_resources.Add(nullptr);
    if (SUCCEEDED(hr))
        hr = RegisterNotifier(pVisual);
    if (SUCCEEDED(hr))
    {
        hr = m_resources.Add(pVisual);
        if (FAILED(hr))
            UnRegisterNotifierInternal(pVisual);
    }
    if (SUCCEEDED(hr))
        hr = m_stream.AddBlockData(rgRecord, sizeof(rgRecord));
    if (FAILED(hr))
    {
        DestroyRenderData();
        DoStackCapture(hr, 40401);
        return hr;
    }
    NotifyOnChanged(NotificationEventArgs::None);
    return hr;
}

namespace
{
    // The resource fields of an instruction: the DWORD index in the record (0 = the op) and the type.
    struct RenderDataField
    {
        UINT index;
        MIL_RESOURCE_TYPE type;
        UINT line;
    };

    struct RenderDataInstruction
    {
        UINT op;
        UINT cbMinimum;             // the record's bytes after its size DWORD; 0: not checked
        UINT lineSize;
        int depth;                  // +1 push, -1 pop
        UINT cFields;
        RenderDataField rgFields[9];
    };

    const RenderDataInstruction c_rgRenderDataInstructions[] =
    {
        { MilRenderDataOp::DrawBitmap, 12, 208, 0, 1, { { 1, TYPE_BITMAPSOURCE, 211 } } },
        { MilRenderDataOp::DrawGlass, 40, 219, 0, 9,
          { { 1, TYPE_GEOMETRY, 223 }, { 2, TYPE_GEOMETRY, 224 }, { 3, TYPE_GEOMETRY, 225 }, { 4, TYPE_GEOMETRY, 226 },
            { 5, TYPE_COLORRESOURCE, 227 }, { 6, TYPE_COLORRESOURCE, 228 }, { 7, TYPE_DOUBLERESOURCE, 229 },
            { 8, TYPE_DOUBLERESOURCE, 230 }, { 9, TYPE_DOUBLERESOURCE, 231 } } },
        { MilRenderDataOp::DrawMesh2D, 12, 248, 0, 2, { { 1, TYPE_GEOMETRY2D, 252 }, { 2, TYPE_IMAGESOURCE, 253 } } },
        { MilRenderDataOp::DrawOcclusionRect, 36, 239, 0, 0, {} },
        { MilRenderDataOp::DrawVisual, 8, 261, 0, 1, { { 1, TYPE_VISUAL, 265 } } },
        { MilRenderDataOp::DrawRectangle, 44, 56, 0, 1, { { 9, TYPE_BRUSH, 60 } } },
        { MilRenderDataOp::DrawRectangleAnimate, 44, 70, 0, 2, { { 9, TYPE_BRUSH, 74 }, { 10, TYPE_RECTRESOURCE, 75 } } },
        { MilRenderDataOp::DrawGeometry, 12, 85, 0, 2, { { 1, TYPE_BRUSH, 89 }, { 2, TYPE_GEOMETRY, 90 } } },
        { MilRenderDataOp::DrawImage, 44, 100, 0, 1, { { 9, TYPE_IMAGESOURCE, 104 } } },
        { MilRenderDataOp::DrawImageAnimate, 44, 114, 0, 2,
          { { 9, TYPE_IMAGESOURCE, 118 }, { 10, TYPE_RECTRESOURCE, 119 } } },
        { MilRenderDataOp::DrawGlyphRun, 12, 129, 0, 2, { { 1, TYPE_BRUSH, 133 }, { 2, TYPE_GLYPHRUN, 134 } } },
        { MilRenderDataOp::DrawScene3D, 12, 144, 0, 1, { { 1, TYPE_SCENE3D, 148 } } },
        { MilRenderDataOp::PushClip, 12, 158, 1, 1, { { 1, TYPE_GEOMETRY, 162 } } },
        { MilRenderDataOp::PushOpacity, 0, 0, 1, 0, {} },
        { MilRenderDataOp::PushOpacityAnimate, 20, 176, 1, 1, { { 3, TYPE_DOUBLERESOURCE, 180 } } },
        { MilRenderDataOp::PushTransform, 12, 190, 1, 1, { { 1, TYPE_TRANSFORM, 194 } } },
        { MilRenderDataOp::Pop, 0, 0, -1, 0, {} },
    };
}

// 0x7FF4E0DEC8C CMilSlaveRenderData::GetHandles
// Replaces the handles of every instruction by resource-list indices (registering on each resource) and checks the
// sizes and the push/pop balance. An unknown instruction is traced and skipped.
HRESULT CMilSlaveRenderData::GetHandles(CMilSlaveHandleTable *pTable)
{
    HRESULT hr;
    m_stream.LinkCurrentBlock();
    CMilDataBlockReader reader(m_stream.GetBlockList());

    // Index 0: the NULL resource.
    IFC(m_resources.Add(nullptr), 27);

    {
        int depth = 0;
        UINT op;
        void *pvRecord;
        UINT cbRecord;
        hr = reader.GetFirstItemSafe(&op, &pvRecord, &cbRecord);
        if (FAILED(hr))
            IFCFAIL(hr, 35);

        while (hr == S_OK)
        {
            const RenderDataInstruction *pInstruction = nullptr;
            for (UINT i = 0; i < ARRAYSIZE(c_rgRenderDataInstructions); i++)
            {
                if (c_rgRenderDataInstructions[i].op == op)
                {
                    pInstruction = &c_rgRenderDataInstructions[i];
                    break;
                }
            }

            if (!pInstruction)
            {
                DoStackCapture(UCEERR_MALFORMEDPACKET, 49);
            }
            else
            {
                if (pInstruction->cbMinimum && cbRecord < pInstruction->cbMinimum)
                    IFCFAIL(UCEERR_MALFORMEDPACKET, pInstruction->lineSize);
                UINT *pdw = static_cast<UINT *>(pvRecord);
                for (UINT i = 0; i < pInstruction->cFields; i++)
                {
                    const RenderDataField &field = pInstruction->rgFields[i];
                    IFC(AddHandleToArrayAndReplace(&pdw[field.index], field.type, &m_resources, pTable), field.line);
                }
                depth += pInstruction->depth;
            }

            hr = reader.GetNextItemSafe(&op, &pvRecord, &cbRecord);
            if (FAILED(hr))
                IFCFAIL(hr, 275);
        }

        if (hr == 1)
            hr = S_OK;
        if (depth != 0)
            IFCFAIL(UCEERR_MALFORMEDPACKET, 294);
    }

Cleanup:
    return hr;
}

// 0x7FF4E0B8974 CMilSlaveRenderData::Draw
// Replays the instructions into the context. The render state is applied before each one.
HRESULT CMilSlaveRenderData::Draw(IDrawingContext *pContext)
{
    CMilSlaveResource **ppResources = m_resources.GetDataBuffer();
    UINT cResources = m_resources.GetCount();
    m_stream.LinkCurrentBlock();
    CMilDataBlockReader reader(m_stream.GetBlockList());
    CRenderDataDrawFrame *pFrame = nullptr;
    IDrawingContext *pCurrent = pContext;
    int depth = 0;
    UINT op;
    UINT cbRecord;
    void *pvRecord;

    HRESULT hr = reader.GetFirstItemSafe(&op, &pvRecord, &cbRecord);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 494);
        return hr;
    }

    UINT line = 0;
    while (hr == S_OK)
    {
        pCurrent->ApplyRenderState();
        const UINT *pdw = static_cast<const UINT *>(pvRecord);
        const MilPointAndSizeD *prc = reinterpret_cast<const MilPointAndSizeD *>(pdw + 1);

        switch (op)
        {
        case MilRenderDataOp::DrawImage:
            hr = pCurrent->DrawImage(ppResources[pdw[9]], prc, nullptr);
            line = 597;
            break;
        case MilRenderDataOp::DrawBitmap:
            hr = pCurrent->DrawBitmap(ppResources[pdw[1]]);
            line = 624;
            break;
        case MilRenderDataOp::DrawGlass:
            hr = DrawGlass(pCurrent, ppResources, cResources, pvRecord);
            line = 537;
            break;
        case MilRenderDataOp::DrawMesh2D:
            hr = pCurrent->DrawMesh2D(reinterpret_cast<CMilGeometry2DDuce *>(ppResources[pdw[1]]),
                                      reinterpret_cast<CMilImageSource *>(ppResources[pdw[2]]));
            line = 650;
            break;
        case MilRenderDataOp::DrawOcclusionRect:
            hr = pCurrent->DrawOcclusionRectangle(*prc);
            line = 662;
            break;
        case MilRenderDataOp::DrawVisual:
            hr = pCurrent->DrawVisual(reinterpret_cast<CMilVisual *>(ppResources[pdw[1]]));
            line = 674;
            break;
        case MilRenderDataOp::DrawRectangle:
            hr = pCurrent->DrawRectangle(*prc, reinterpret_cast<CMilBrushDuce *>(ppResources[pdw[9]]), nullptr);
            line = 553;
            break;
        case MilRenderDataOp::DrawRectangleAnimate:
            hr = pCurrent->DrawRectangle(*prc, reinterpret_cast<CMilBrushDuce *>(ppResources[pdw[9]]), ppResources[pdw[10]]);
            line = 569;
            break;
        case MilRenderDataOp::DrawGeometry:
            hr = pCurrent->DrawGeometry(reinterpret_cast<CMilBrushDuce *>(ppResources[pdw[1]]),
                                        reinterpret_cast<CMilGeometryDuce *>(ppResources[pdw[2]]));
            line = 583;
            break;
        case MilRenderDataOp::DrawImageAnimate:
            hr = pCurrent->DrawImage(ppResources[pdw[9]], prc, ppResources[pdw[10]]);
            line = 612;
            break;
        case MilRenderDataOp::DrawGlyphRun:
            hr = pCurrent->DrawGlyphRun(reinterpret_cast<CMilBrushDuce *>(ppResources[pdw[1]]),
                                        reinterpret_cast<CGlyphRunResource *>(ppResources[pdw[2]]));
            line = 688;
            break;
        case MilRenderDataOp::DrawScene3D:
            hr = pCurrent->DrawScene3D(reinterpret_cast<CMilScene3DDuce *>(ppResources[pdw[1]]));
            line = 636;
            break;
        case MilRenderDataOp::PushClip:
            hr = pCurrent->PushClip(reinterpret_cast<CMilGeometryDuce *>(ppResources[pdw[1]]));
            line = 758;
            if (SUCCEEDED(hr))
                ++depth;
            break;
        case MilRenderDataOp::PushOpacity:
        {
            double rOpacity;
            memcpy(&rOpacity, pdw + 1, sizeof(rOpacity));
            hr = pCurrent->PushOpacity(rOpacity, nullptr);
            line = 704;
            if (SUCCEEDED(hr))
                ++depth;
            break;
        }
        case MilRenderDataOp::PushOpacityAnimate:
        {
            double rOpacity;
            memcpy(&rOpacity, pdw + 1, sizeof(rOpacity));
            hr = pCurrent->PushOpacity(rOpacity, ppResources[pdw[3]]);
            line = 724;
            if (SUCCEEDED(hr))
                ++depth;
            break;
        }
        case MilRenderDataOp::PushTransform:
            hr = pCurrent->PushTransform(reinterpret_cast<CMilTransformDuce *>(ppResources[pdw[1]]));
            line = 741;
            if (SUCCEEDED(hr))
                ++depth;
            break;
        case MilRenderDataOp::Pop:
            if (depth > 0)
            {
                --depth;
                hr = pCurrent->Pop();
                line = 778;
            }
            else
            {
                hr = EndBoundingFrame(&depth, &pFrame, &pCurrent, pContext);
                line = 786;
            }
            break;
        default:
            hr = S_OK;
            break;
        }

        if (FAILED(hr))
            goto Failed;

        hr = reader.GetNextItemSafe(&op, &pvRecord, &cbRecord);
        if (FAILED(hr))
        {
            line = 812;
            goto Failed;
        }
    }

    if (hr == S_FALSE)
        hr = S_OK;
    goto Done;

Failed:
    DoStackCapture(hr, line);

Done:
    if (pFrame)
        pFrame->Release();
    return hr;
}

// 0x7FF4E0B9C00 CMilSlaveRenderData::DrawGlass
// The record: p0-p3 geometries, p4-p5 colours, p6-p8 doubles.
HRESULT CMilSlaveRenderData::DrawGlass(IDrawingContext *pContext, CMilSlaveResource **ppResources, UINT cResources,
                                       const void *pRecord)
{
    UNREFERENCED_PARAMETER(cResources);
    const UINT *pdw = static_cast<const UINT *>(pRecord);
    const double rZero = 0.0;
    CCapturedGlassColorizationParameters parameters;

    double rValue = 0.0;
    HRESULT hr = GetDoubleCurrentValue(&rZero, ppResources[pdw[7]], &rValue);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 906);
        return hr;
    }
    double rClamped = rValue;
    if (rValue < 0.0)
        rClamped = 0.0;
    else if (rValue > 1.2)
        rClamped = 1.2;
    parameters.m_glassWeight = (float)rClamped;

    hr = GetDoubleCurrentValue(&rZero, ppResources[pdw[8]], &rValue);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 914);
        return hr;
    }
    rClamped = rValue;
    if (rValue < 0.0)
        rClamped = 0.0;
    else if (rValue > 1.2)
        rClamped = 1.2;
    parameters.m_afterglowWeight = (float)rClamped;

    hr = GetDoubleCurrentValue(&rZero, ppResources[pdw[9]], &rValue);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 922);
        return hr;
    }
    rClamped = 0.0;
    if (rValue >= 0.0)
        rClamped = rValue > 1.2 ? 1.2 : rValue;
    parameters.m_opacityTerm = (float)rClamped;

    D3DCOLORVALUE black = {0.0f, 0.0f, 0.0f, 0.0f};
    D3DCOLORVALUE color;
    hr = GetColorCurrentValue(&black, ppResources[pdw[5]], &color);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 942);
        return hr;
    }
    parameters.SetscRGBGlassColor(&color);

    hr = GetColorCurrentValue(&black, ppResources[pdw[6]], &color);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 961);
        return hr;
    }
    parameters.SetscRGBAfterglowColor(&color);

    hr = pContext->DrawGlass(reinterpret_cast<CMilGeometryDuce *>(ppResources[pdw[1]]), reinterpret_cast<CMilGeometryDuce *>(ppResources[pdw[2]]),
                             reinterpret_cast<CMilGeometryDuce *>(ppResources[pdw[3]]), reinterpret_cast<CMilGeometryDuce *>(ppResources[pdw[4]]),
                             &parameters);
    if (FAILED(hr))
        DoStackCapture(hr, 976);
    return hr;
}

// 0x7FF4E14F9D4 CMilSlaveRenderData::EndBoundingFrame
// A pop below the frame's depth ends a bounding frame: its bounds go out, and the outer context draws them. Nothing in this
// binary begins such a frame: the check of the depth in GetHandles keeps the stream from getting here, so a missing frame
// is refused instead of dereferenced.
HRESULT CMilSlaveRenderData::EndBoundingFrame(int *pDepth, CRenderDataDrawFrame **ppFrame, IDrawingContext **ppContext,
                                              IDrawingContext *pBaseContext)
{
    CRenderDataDrawFrame *pFrame = *ppFrame;
    if (!pFrame)
        return E_FAIL;

    CRenderDataDrawFrame *pParent = pFrame->m_pParent;
    int depth = pFrame->m_depth;
    CSwRenderTargetGetBounds *pTarget = pFrame->m_pTarget;
    CDrawingContext *pContext = pFrame->m_pContext;
    if (pParent)
        InterlockedIncrement(&pParent->m_cRef);

    CMilRectF *prcBounds = pFrame->m_prcBounds;
    *prcBounds = pTarget->GetAccumulatedBounds();
    if (prcBounds->right < prcBounds->left || prcBounds->bottom < prcBounds->top)
        prcBounds->left = prcBounds->top = prcBounds->right = prcBounds->bottom = 0.0f;
    pContext->EndFrame(false);

    if (*ppFrame)
    {
        (*ppFrame)->Release();
        *ppFrame = nullptr;
    }

    IDrawingContext *pOuter = pBaseContext;
    *ppFrame = pParent;
    if (pParent)
        pOuter = pParent->m_pContext;
    *ppContext = pOuter;
    *pDepth = depth;

    HRESULT hr = S_OK;
    if (pOuter)
    {
        MilPointAndSizeD rc;
        rc.X = prcBounds->left;
        rc.Y = prcBounds->top;
        rc.Width = prcBounds->right - prcBounds->left;
        rc.Height = prcBounds->bottom - prcBounds->top;

        D3DCOLORVALUE white = {1.0f, 1.0f, 1.0f, 1.0f};
        CMilSolidColorBrushDuce *pBrush = nullptr;
        hr = CMilSolidColorBrushDuce::CreateFromColor(&pBrush, m_pComposition, white);
        if (SUCCEEDED(hr))
            hr = pOuter->DrawRectangle(rc, pBrush, nullptr);
        if (pBrush)
            pBrush->Release();
    }
    return hr;
}

// 0x7FF4E14F960 CRenderDataDrawFrame::Release
ULONG CRenderDataDrawFrame::Release()
{
    LONG cRef = InterlockedDecrement(&m_cRef);
    if (!cRef)
    {
        if (m_pTarget)
            m_pTarget->Release();
        if (m_pContext)
            m_pContext->Release();
        if (m_pParent)
            m_pParent->Release();
        WPF::g_pProcessHeap->Free(this);
    }
    return cRef;
}

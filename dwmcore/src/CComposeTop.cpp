// docs/CComposeTop.md

#include "CComposeTop.h"
#include "CDrawingContext.h"
#include "CMilGeometryDuce.h"
#include "CMilImageSource.h"
#include "CRectangle.h"
#include "CShape.h"
#include "MilMath.h"

CComposeTop::CComposeTop()
    : m_fHasNewContent(false), m_fContentRendered(false), m_pSource(nullptr), m_pGeometry(nullptr), m_pLifetimeClip(nullptr)
{
}

CComposeTop::~CComposeTop()
{
    if (m_pSource)
        m_pSource->Release();
    if (m_pGeometry)
        m_pGeometry->Release();
    if (m_pLifetimeClip)
        delete m_pLifetimeClip;
}

// 0x7FF4E10B638 CComposeTop::Render
HRESULT CComposeTop::Render(CDrawingContext *pContext, CMilRectF *prcOverdraw)
{
    HRESULT hr = S_OK;
    if (m_fHasNewContent)
    {
        CShapeBase *pShape;
        hr = m_pGeometry->GetShapeData(&pShape);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 190);
            return hr;
        }
        hr = RenderWorker(pContext, pShape, prcOverdraw);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 194);
            return hr;
        }
        m_fContentRendered = true;
        m_fHasNewContent = false;
    }
    return hr;
}

// 0x7FF4E10B690 CComposeTop::NewContentRendered
void CComposeTop::NewContentRendered()
{
    if (m_fContentRendered)
        AddClipToLifetime();
}

// 0x7FF4E10B6C0 CComposeTop::SubtractOverdraw
HRESULT CComposeTop::SubtractOverdraw(const MilRectF *prc)
{
    HRESULT hr = S_OK;
    if (m_pLifetimeClip)
    {
        CParallelogram rectangle;
        void *pv = WPF::g_pProcessHeap->Alloc(sizeof(CShape));
        CShape *pResult = pv ? new (pv) CShape() : nullptr;
        if (!pResult)
        {
            DoStackCapture(E_OUTOFMEMORY, 81);
            return E_OUTOFMEMORY;
        }

        rectangle.m_figure.Set(*prc);
        hr = CShapeBase::Combine(m_pLifetimeClip, &rectangle, MilCombineMode::Exclude, pResult, nullptr, &m_matInverse, 0.25, false);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 93);
        }
        else
        {
            bool fEmpty = pResult->IsEmpty();
            delete m_pLifetimeClip;
            if (fEmpty)
            {
                m_pLifetimeClip = nullptr;
            }
            else
            {
                m_pLifetimeClip = pResult;
                pResult = nullptr;
            }
        }
        if (pResult)
            delete pResult;
    }
    return hr;
}

// 0x7FF4E10EDB0 CComposeTop::FullRender
HRESULT CComposeTop::FullRender(CDrawingContext *pContext)
{
    HRESULT hr = S_OK;
    if (m_fHasNewContent || m_fContentRendered)
        AddClipToLifetime();
    m_fHasNewContent = false;
    if (m_pLifetimeClip)
    {
        hr = RenderWorker(pContext, m_pLifetimeClip, nullptr);
        if (FAILED(hr))
            DoStackCapture(hr, 237);
    }
    return hr;
}

// 0x7FF4E11C5E0 CComposeTop::AddNewContent
void CComposeTop::AddNewContent(CMilImageSource *pSource, CMilGeometryDuce *pGeometry, const CMILMatrix &matrix)
{
    if (m_pSource)
        m_pSource->Release();
    m_pSource = pSource;
    if (pSource)
        pSource->AddRef();
    if (m_pGeometry)
        m_pGeometry->Release();
    m_pGeometry = pGeometry;
    if (pGeometry)
        pGeometry->AddRef();
    memcpy(&m_matrix, &matrix, sizeof(m_matrix));
    static_cast<CBaseMatrix &>(m_matInverse).Invert(matrix);
    m_fHasNewContent = true;
}

// 0x7FF4E11CCAC CComposeTop::AddClipToLifetime
HRESULT CComposeTop::AddClipToLifetime()
{
    HRESULT hr;
    CShape *pResult = nullptr;
    CShapeBase *pShape;
    UINT line;

    if (!m_pLifetimeClip)
    {
        void *pv = WPF::g_pProcessHeap->Alloc(sizeof(CShape));
        m_pLifetimeClip = pv ? new (pv) CShape() : nullptr;
        if (!m_pLifetimeClip)
        {
            hr = E_OUTOFMEMORY;
            line = 138;
            goto Failed;
        }
    }

    hr = m_pGeometry->GetShapeData(&pShape);
    if (FAILED(hr))
    {
        line = 141;
        goto Failed;
    }

    {
        void *pv = WPF::g_pProcessHeap->Alloc(sizeof(CShape));
        pResult = pv ? new (pv) CShape() : nullptr;
        if (!pResult)
        {
            hr = E_OUTOFMEMORY;
            line = 144;
            goto Failed;
        }
    }

    hr = CShapeBase::Combine(m_pLifetimeClip, pShape, MilCombineMode::Union, pResult, nullptr, nullptr, 0.25, false);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 149);
    }
    else
    {
        delete m_pLifetimeClip;
        m_pLifetimeClip = pResult;
        pResult = nullptr;
        if (m_pGeometry)
        {
            m_pGeometry->Release();
            m_pGeometry = nullptr;
        }
    }
    if (pResult)
        delete pResult;
    goto Done;

Failed:
    DoStackCapture(hr, line);

Done:
    m_fContentRendered = false;
    return hr;
}

// 0x7FF4E11CE30 CComposeTop::RenderWorker
HRESULT CComposeTop::RenderWorker(CDrawingContext *pContext, CShapeBase *pShape, CMilRectF *prcBounds)
{
    CMilRectF rcBounds(0.0f, 0.0f, 0.0f, 0.0f);
    IMILBitmapSource *pBitmap = nullptr;

    HRESULT hr = pShape->GetTightBounds(rcBounds, &m_matrix, 0.0, false, true);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 266);
        goto Done;
    }
    hr = m_pSource->GetBitmapSource(&pBitmap);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 268);
        goto Done;
    }
    if (pBitmap)
    {
        MilRenderOptions options = {};
        options.fields = 0x10;
        options.interpolationMode = MilBitmapInterpolationMode::NearestNeighbor;
        hr = pContext->PushRenderOptions(&options);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 284);
        }
        else
        {
            hr = pContext->PushTransform(&m_matrix, false);
            if (FAILED(hr))
            {
                DoStackCapture(hr, 290);
            }
            else
            {
                pContext->ApplyRenderState();
                hr = pContext->FillShapeWithBitmap(pBitmap, &IdentityMatrix, pShape, nullptr,
                                                   TMILFlagsEnum<MilSourceModification::FlagsEnum>(1), nullptr, (MilBitmapWrapMode::Enum)0);
                if (FAILED(hr))
                    DoStackCapture(hr, 302);
                pContext->PopTransform();
            }
            pContext->PopRenderOptions();
        }
        pBitmap->Release();
    }

Done:
    if (prcBounds)
        *prcBounds = rcBounds;
    return hr;
}

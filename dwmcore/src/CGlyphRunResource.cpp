// docs/CGlyphRunResource.md

#include "CGlyphRunResource.h"
#include "CGlyphRunRealization.h"
#include "CMilSlaveGlyphCache.h"
#include "CMilSlaveHandleTable.h"
#include <math.h>

// 0x7FF4E0F3BAC CGlyphRunResource::CGlyphRunResource
// Counts the live glyph runs (the storage's destructor counts them down).
CGlyphRunResource::CGlyphRunResource(CComposition *pComposition) : m_realizations(m_rgpInlineRealizations, 2)
{
    UNREFERENCED_PARAMETER(pComposition);
    InterlockedIncrement(&g_uiCMILGlyphRunCount);
}

// 0x7FF4E0F1E68 CGlyphRunResource::~CGlyphRunResource
CGlyphRunResource::~CGlyphRunResource()
{
    FreeRealizations();
    if (m_pGlyphCache)
    {
        m_pGlyphCache->Release();
        m_pGlyphCache = nullptr;
    }
}

// 0x7FF4E0F1540 CGlyphRunResource::IsOfType
bool CGlyphRunResource::IsOfType(MIL_RESOURCE_TYPE type) const
{
    return type == TYPE_GLYPHRUN;
}

// (inlined in the destructor and Disable)
void CGlyphRunResource::FreeRealizations()
{
    for (UINT i = 0; i < m_realizations.GetCount(); i++)
    {
        CGlyphRunRealization *pRealization = m_realizations[i];
        if (pRealization)
        {
            delete pRealization;
            m_realizations[i] = nullptr;
        }
    }
}

// 0x7FF4E0F1B54 CGlyphRunResource::Disable
// The handle is going (CComposition::ReleaseResource): the realizations go now.
void CGlyphRunResource::Disable()
{
    FreeRealizations();
    m_cRealizations = 0;
}

// 0x7FF4E0F3728 CGlyphRunResource::ProcessCreate
HRESULT CGlyphRunResource::ProcessCreate(CMilSlaveHandleTable *pTable, const MILCMD_GLYPHRUN_CREATE *pCmd,
                                         const void *pvData, UINT cbData)
{
    UNREFERENCED_PARAMETER(pvData);
    HRESULT hr;
    CMilSlaveGlyphCache *pGlyphCache =
        static_cast<CMilSlaveGlyphCache *>(pTable->GetResource(pCmd->hGlyphCache, TYPE_GLYPHCACHE));
    if (!pGlyphCache)
        IFCFAIL(UCEERR_MALFORMEDPACKET, 127);
    IFC(m_storage.InitStorage(pCmd, cbData + sizeof(MILCMD_GLYPHRUN_CREATE)), 135);

    if (m_pGlyphCache)
        m_pGlyphCache->Release();
    m_pGlyphCache = pGlyphCache;
    pGlyphCache->AddRef();

Cleanup:
    return hr;
}

// 0x7FF4E0F3C0C CGlyphRunResource::ProcessAddRealization
// A missing glyph bitmap is a malformed command.
HRESULT CGlyphRunResource::ProcessAddRealization(CMilSlaveHandleTable *pTable,
                                                 const MILCMD_GLYPHRUN_ADDREALIZATION *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    HRESULT hr = AddRealization(pCmd->realizationIndex, pCmd->faceIndex);
    if (hr == MILERR_GLYPHBITMAPMISSED)
        hr = UCEERR_MALFORMEDPACKET;
    if (FAILED(hr))
        DoStackCapture(hr, 175);
    else
        NotifyOnChanged(NotificationEventArgs::None);
    return hr;
}

// 0x7FF4E0F3C5C CGlyphRunResource::AddRealization
// Indices are below 1000; the list grows with NULL slots to cover the index. The realization is at scale 1.
HRESULT CGlyphRunResource::AddRealization(UINT index, UINT faceIndex)
{
    HRESULT hr = S_OK;
    if (index >= 1000)
        IFCFAIL(UCEERR_MALFORMEDPACKET, 234);

    while (index >= m_realizations.GetCount())
        IFC(m_realizations.Add(nullptr), 239);

    {
        CGlyphRunRealization *pRealization = HeapNew<CGlyphRunRealization>(1.0f, 1.0f, faceIndex);
        if (!pRealization)
            IFCFAIL(E_OUTOFMEMORY, 243);

        hr = pRealization->CalculateBoundingRect(this);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 245);
            delete pRealization;
        }
        else
        {
            // Oddity, kept: a realization already at the index is overwritten (not freed) and counted again.
            m_realizations[index] = pRealization;
            m_cRealizations++;
        }
    }

Cleanup:
    return hr;
}

// 0x7FF4E14FC00 CGlyphRunResource::ProcessRemoveRealization
HRESULT CGlyphRunResource::ProcessRemoveRealization(CMilSlaveHandleTable *pTable,
                                                    const MILCMD_GLYPHRUN_REMOVEREALIZATION *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    HRESULT hr = RemoveRealization(pCmd->realizationIndex);
    if (SUCCEEDED(hr))
        NotifyOnChanged(NotificationEventArgs::None);
    else
        DoStackCapture(hr, 202);
    return hr;
}

// 0x7FF4E14FC48 CGlyphRunResource::RemoveRealization
HRESULT CGlyphRunResource::RemoveRealization(UINT index)
{
    HRESULT hr;
    if (index >= m_realizations.GetCount())
        IFCFAIL(UCEERR_MALFORMEDPACKET, 279);
    {
        CGlyphRunRealization *pRealization = m_realizations[index];
        if (!pRealization)
            IFCFAIL(UCEERR_MALFORMEDPACKET, 286);
        m_realizations[index] = nullptr;
        delete pRealization;
        m_cRealizations--;
        hr = S_OK;
    }
Cleanup:
    return hr;
}

// 0x7FF4E0D5034 CGlyphRunResource::InspectScaleQuality
// How close a realization's scale is to the desired one (1 when equal; smaller the further apart), in each direction.
double CGlyphRunResource::InspectScaleQuality(double scaleX, double desiredX, double scaleY, double desiredY)
{
    return (scaleY + desiredY) * (scaleY + desiredY) * ((scaleX + desiredX) * (scaleX + desiredX)) /
           (((scaleY - desiredY) * (scaleY - desiredY) + (scaleY + desiredY) * (scaleY + desiredY)) *
            ((scaleX - desiredX) * (scaleX - desiredX) + (scaleX + desiredX) * (scaleX + desiredX)));
}

// 0x7FF4E0D4F30 CGlyphRunResource::GetBounds
// The bounds of the realization that best fits the matrix's scale (empty without realizations).
void CGlyphRunResource::GetBounds(CRectF<CoordinateSpace::LocalRenderingHPC> *prcBounds, const CBaseMatrix *pMatrix)
{
    prcBounds->left = prcBounds->top = prcBounds->right = prcBounds->bottom = 0.0f;
    if (!m_cRealizations)
        return;

    double m11 = pMatrix->m[0];
    double m12 = pMatrix->m[1];
    double m21 = pMatrix->m[4];
    double m22 = pMatrix->m[5];
    double scaleX = sqrt(m12 * m12 + m11 * m11);
    double scaleY = sqrt(m22 * m22 + m21 * m21);
    double bestQuality = 0.0;
    for (UINT i = 0; i < m_realizations.GetCount(); i++)
    {
        const CGlyphRunRealization *pRealization = m_realizations[i];
        if (pRealization)
        {
            double quality = InspectScaleQuality(pRealization->m_scaleX, scaleX, pRealization->m_scaleY, scaleY);
            if (quality > bestQuality)
            {
                bestQuality = quality;
                const MilRectF &rc = pRealization->m_rcBounds;
                prcBounds->left = rc.left;
                prcBounds->top = rc.top;
                prcBounds->right = rc.right;
                prcBounds->bottom = rc.bottom;
            }
        }
    }
}

// 0x7FF4E0D5130 CGlyphRunResource::GetAvailableScale
// The realization closest to the scale in *pScaleX, *pScaleY: its scale, face and the face's flags and signature.
// false when there is none.
bool CGlyphRunResource::GetAvailableScale(float *pScaleX, float *pScaleY, UINT *pFaceIndex, UINT *pFaceFlags,
                                          UINT64 *pSignature, CGlyphRunRealization **ppRealization)
{
    double bestQuality = 0.0;
    double desiredX = *pScaleX;
    double desiredY = *pScaleY;
    for (UINT i = 0; i < m_realizations.GetCount(); i++)
    {
        CGlyphRunRealization *pRealization = m_realizations[i];
        if (pRealization)
        {
            float scaleX = pRealization->m_scaleX;
            float scaleY = pRealization->m_scaleY;
            double quality = InspectScaleQuality(scaleX, desiredX, scaleY, desiredY);
            if (quality > bestQuality)
            {
                *pScaleX = scaleX;
                *pScaleY = scaleY;
                *pFaceIndex = pRealization->m_faceIndex;
                *pFaceFlags = m_pGlyphCache->GetFaceFlags(*pFaceIndex);
                *pSignature = m_pGlyphCache->GetFaceSignature(*pFaceIndex);
                *ppRealization = pRealization;
                bestQuality = quality;
            }
        }
    }
    return bestQuality != 0.0;
}

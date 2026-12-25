// docs/CMilGeometryModel3DDuce.md

#include "CMilGeometryModel3DDuce.h"
#include "CModelWalker.h"
#include "CMilMeshGeometry3DDuce.h"
#include "CMilBrushDuce.h"
#include "CMilSlaveHandleTable.h"
#include "CMILMesh3D.h"
#include "CMilPointAndSize3F.h"
#include "MilMath.h"

// 0x7FF4E0E6714 CMilGeometryModel3DDuce::~CMilGeometryModel3DDuce
CMilGeometryModel3DDuce::~CMilGeometryModel3DDuce()
{
    CMilGeometryModel3DDuce::UnRegisterNotifiers();
}

// 0x7FF4E0E60A4 CMilGeometryModel3DDuce::IsOfType
bool CMilGeometryModel3DDuce::IsOfType(MIL_RESOURCE_TYPE type) const
{
    return type == TYPE_GEOMETRYMODEL3D || type == TYPE_MODEL3D;
}

// 0x7FF4E0E619C CMilGeometryModel3DDuce::UnRegisterNotifiers
void CMilGeometryModel3DDuce::UnRegisterNotifiers()
{
    UnRegisterNotifier(m_pTransform);
    UnRegisterNotifier(m_pGeometry);
    UnRegisterNotifier(m_pMaterial);
}

// 0x7FF4E0E6E04 CMilGeometryModel3DDuce::ProcessUpdate
HRESULT CMilGeometryModel3DDuce::ProcessUpdate(CMilSlaveHandleTable *pTable, const MILCMD_GEOMETRYMODEL3D *pCmd)
{
    HRESULT hr = S_OK;
    MILCMD_GEOMETRYMODEL3D cmd = *pCmd;

    UnRegisterNotifiers();
    if (cmd.hTransform)
    {
        m_pTransform = static_cast<CMilTransform3DDuce *>(pTable->GetResource(cmd.hTransform, TYPE_TRANSFORM3D));
        if (!m_pTransform)
            IFCFAIL(UCEERR_MALFORMEDPACKET, 638);
    }
    else
    {
        m_pTransform = nullptr;
    }
    if (cmd.hGeometry)
    {
        m_pGeometry = static_cast<CMilMeshGeometry3DDuce *>(pTable->GetResource(cmd.hGeometry, TYPE_GEOMETRY3D));
        if (!m_pGeometry)
            IFCFAIL(UCEERR_MALFORMEDPACKET, 658);
    }
    else
    {
        m_pGeometry = nullptr;
    }
    if (cmd.hMaterial)
    {
        m_pMaterial = static_cast<CMilBrushDuce *>(pTable->GetResource(cmd.hMaterial, TYPE_BRUSH));
        if (!m_pMaterial)
            IFCFAIL(UCEERR_MALFORMEDPACKET, 678);
    }
    else
    {
        m_pMaterial = nullptr;
    }
    IFC(RegisterNotifiers(pTable), 688);

Cleanup:
    if (FAILED(hr))
        UnRegisterNotifiers();
    NotifyOnChanged(NotificationEventArgs::None);
    return hr;
}

// 0x7FF4E0E6EC8 CMilGeometryModel3DDuce::RegisterNotifiers
HRESULT CMilGeometryModel3DDuce::RegisterNotifiers(CMilSlaveHandleTable *pTable)
{
    UNREFERENCED_PARAMETER(pTable);
    HRESULT hr;
    IFC(RegisterNotifier(m_pTransform), 712);
    IFC(RegisterNotifier(m_pGeometry), 713);
    IFC(RegisterNotifier(m_pMaterial), 714);
Cleanup:
    return hr;
}

// 0x7FF4E0E8468 CMilGeometryModel3DDuce::Render
HRESULT CMilGeometryModel3DDuce::Render(CModelRenderWalker *pWalker)
{
    return pWalker->RenderGeometryModel3D(this);
}

// 0x7FF4E1518CC CMilGeometryModel3DDuce::GetDepthSpan
// Widens [flNear, flFar] by the depths (-z/w) of the mesh bounds' corners under pTransform.
HRESULT CMilGeometryModel3DDuce::GetDepthSpan(CMILMatrix *pTransform, float &flNear, float &flFar)
{
    HRESULT hr = S_OK;
    CMILMesh3D *pMesh = nullptr;
    if (!m_pGeometry)
        return S_OK;

    hr = m_pGeometry->GetRealization(&pMesh);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 48);
    }
    else if (!pMesh)
    {
        return hr;
    }
    else
    {
        CMilPointAndSize3F bounds;
        hr = pMesh->GetBounds(&bounds);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 56);
        }
        else
        {
            D2DVector4 corners[8];
            bounds.ToD2DVector4Array(corners);
            D3DXVec4TransformArray(corners, sizeof(D2DVector4), corners, sizeof(D2DVector4),
                                   static_cast<const D2DMatrix *>(pTransform), 8);
            for (UINT i = 0; i < 8; ++i)
            {
                float depth = -(corners[i].z / corners[i].w);
                if (depth > flFar)
                    flFar = depth;
                if (flNear > depth)
                    flNear = depth;
            }
        }
    }
    if (pMesh)
        pMesh->Release();
    return hr;
}

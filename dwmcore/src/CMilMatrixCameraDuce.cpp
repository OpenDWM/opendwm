// docs/CMilMatrixCameraDuce.md

#include "CMilMatrixCameraDuce.h"
#include "CMilTransform3DDuce.h"
#include "CMilSlaveHandleTable.h"

// 0x7FF4E0E68B8 CMilMatrixCameraDuce::~CMilMatrixCameraDuce
CMilMatrixCameraDuce::~CMilMatrixCameraDuce()
{
    CMilMatrixCameraDuce::UnRegisterNotifiers();
}

// 0x7FF4E0E6078 CMilMatrixCameraDuce::IsOfType
bool CMilMatrixCameraDuce::IsOfType(MIL_RESOURCE_TYPE type) const
{
    return type == TYPE_MATRIXCAMERA || type == TYPE_CAMERA;
}

// 0x7FF4E0E6124 CMilMatrixCameraDuce::UnRegisterNotifiers
void CMilMatrixCameraDuce::UnRegisterNotifiers()
{
    UnRegisterNotifier(m_pTransform);
}

// 0x7FF4E0E6488 CMilMatrixCameraDuce::ProcessUpdate
HRESULT CMilMatrixCameraDuce::ProcessUpdate(CMilSlaveHandleTable *pTable, const MILCMD_MATRIXCAMERA *pCmd)
{
    HRESULT hr = S_OK;
    MILCMD_MATRIXCAMERA cmd = *pCmd;

    UnRegisterNotifiers();
    if (cmd.hTransform)
    {
        m_pTransform = static_cast<CMilTransform3DDuce *>(pTable->GetResource(cmd.hTransform, TYPE_TRANSFORM3D));
        if (!m_pTransform)
            IFCFAIL(UCEERR_MALFORMEDPACKET, 345);
    }
    else
    {
        m_pTransform = nullptr;
    }
    memcpy(&m_viewMatrix, &cmd.viewMatrix, sizeof(m_viewMatrix));
    memcpy(&m_projectionMatrix, &cmd.projectionMatrix, sizeof(m_projectionMatrix));
    IFC(RegisterNotifiers(pTable), 357);

Cleanup:
    if (FAILED(hr))
        UnRegisterNotifiers();
    NotifyOnChanged(NotificationEventArgs::None);
    return hr;
}

// 0x7FF4E0E652C CMilMatrixCameraDuce::RegisterNotifiers
HRESULT CMilMatrixCameraDuce::RegisterNotifiers(CMilSlaveHandleTable *pTable)
{
    UNREFERENCED_PARAMETER(pTable);
    return TraceHR(RegisterNotifier(m_pTransform), 381);
}

// 0x7FF4E0E8EE4 CMilMatrixCameraDuce::GetViewTransform
HRESULT CMilMatrixCameraDuce::GetViewTransform(CMILMatrix *pViewMatrix) const
{
    *pViewMatrix = m_viewMatrix;
    return TraceHR(PrependInverseTransform(m_pTransform, pViewMatrix), 78);
}

// 0x7FF4E0E77F0 CMilMatrixCameraDuce::ApplyToContextState
// The projection goes to the context state's projection (+0xC0) and the view to its view transform (+0x80). The
// viewport and clip planes are ignored: the matrices are used as given.
HRESULT CMilMatrixCameraDuce::ApplyToContextState(CContextState *pState, float viewportWidth, float viewportHeight,
                                                  bool fUseComputedPlanes, float flNear, float flFar,
                                                  bool &fRenderRequired) const
{
    UNREFERENCED_PARAMETER(viewportWidth);
    UNREFERENCED_PARAMETER(viewportHeight);
    UNREFERENCED_PARAMETER(fUseComputedPlanes);
    UNREFERENCED_PARAMETER(flNear);
    UNREFERENCED_PARAMETER(flFar);

    // CContextState is a layer 9 class; its two matrices are read by offset (docs/CMilMatrixCameraDuce.md).
    BYTE *pbState = reinterpret_cast<BYTE *>(pState);
    memcpy(pbState + 0xC0, &m_projectionMatrix, sizeof(CMILMatrix));
    HRESULT hr = GetViewTransform(reinterpret_cast<CMILMatrix *>(pbState + 0x80));
    if (FAILED(hr))
        DoStackCapture(hr, 44);
    else
        fRenderRequired = true;
    return hr;
}

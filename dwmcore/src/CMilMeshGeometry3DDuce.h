#pragma once

// docs/CMilMeshGeometry3DDuce.md: a 3D triangle mesh (opcode 127): positions, texture coordinates, indices and blend
// colours, realised on demand into a CMILMesh3D that is kept until the next update.

#include "CMilSlaveResource.h"
#include "D2DVector3.h"

class CMILMesh3D;

class CMilMeshGeometry3DDuce : public CMilSlaveResource
{
public:
    explicit CMilMeshGeometry3DDuce(CComposition *pComposition) { UNREFERENCED_PARAMETER(pComposition); }
    ~CMilMeshGeometry3DDuce() override;

    // Vtable 0x7FF4E1776B0.
    bool IsOfType(MIL_RESOURCE_TYPE type) const override;                               // +0x30
    void UnRegisterNotifiers() override;                                                // +0x38
    virtual HRESULT GetRealization(CMILMesh3D **ppMesh);                                // +0x48 AddRef'd

    HRESULT ProcessUpdate(CMilSlaveHandleTable *pTable, const MILCMD_MESHGEOMETRY3D *pCmd, const void *pvData,
                          UINT cbData);
    HRESULT RegisterNotifiers(CMilSlaveHandleTable *pTable) { UNREFERENCED_PARAMETER(pTable); return S_OK; }
    void ClearRealization();

private:
    HRESULT Realize(CMILMesh3D **ppMesh);

public:
    CMILMesh3D *m_pRealization;         // +0x20
    UINT m_cbPositions;                 // +0x28
    D2DVector3 *m_pPositions;           // +0x30
    UINT m_cbTextureCoordinates;        // +0x38
    MilPoint2D *m_pTextureCoordinates;  // +0x40
    UINT m_cbIndices;                   // +0x48
    UINT *m_pIndices;                   // +0x50
    UINT m_cbColors;                    // +0x58
    DWORD *m_pColors;                   // +0x60
};
static_assert(offsetof(CMilMeshGeometry3DDuce, m_cbPositions) == 0x28, "CMilMeshGeometry3DDuce layout");
static_assert(offsetof(CMilMeshGeometry3DDuce, m_pColors) == 0x60, "CMilMeshGeometry3DDuce layout");
static_assert(sizeof(CMilMeshGeometry3DDuce) == 0x68, "CMilMeshGeometry3DDuce layout");

#pragma once

// docs/CMilGeometryModel3DDuce.md: a 3D model drawing one mesh with one brush (opcode 126); Flip3D's window quads.

#include "CMilModel3DDuce.h"

class CMilMeshGeometry3DDuce;
class CMilBrushDuce;

class CMilGeometryModel3DDuce : public CMilModel3DDuce
{
public:
    explicit CMilGeometryModel3DDuce(CComposition *pComposition) : m_pGeometry(nullptr), m_pMaterial(nullptr)
    {
        UNREFERENCED_PARAMETER(pComposition);
    }
    ~CMilGeometryModel3DDuce() override;

    // Vtable 0x7FF4E177640.
    bool IsOfType(MIL_RESOURCE_TYPE type) const override;                               // +0x30
    void UnRegisterNotifiers() override;                                                // +0x38
    HRESULT Render(CModelRenderWalker *pWalker) override;                               // +0x58
    HRESULT GetDepthSpan(CMILMatrix *pTransform, float &flNear, float &flFar) override; // +0x68

    HRESULT ProcessUpdate(CMilSlaveHandleTable *pTable, const MILCMD_GEOMETRYMODEL3D *pCmd);
    HRESULT RegisterNotifiers(CMilSlaveHandleTable *pTable);

    CMilMeshGeometry3DDuce *m_pGeometry;    // +0x28 type Geometry3D; the mesh is its only class
    CMilBrushDuce *m_pMaterial;             // +0x30 (guess: name)
};
static_assert(offsetof(CMilGeometryModel3DDuce, m_pGeometry) == 0x28, "CMilGeometryModel3DDuce layout");
static_assert(sizeof(CMilGeometryModel3DDuce) == 0x38, "CMilGeometryModel3DDuce layout");

#pragma once

// docs/ClipTransform.md: OpenDWM: a DirectComposition clip's own transform (10240's CGeometry +0x38, which
// GEOMETRY_SETTRANSFORM sets), held by OpenDWM's clips (CMilRectangleGeometryDuce, CMilGeometryGroupDuce) and applied
// to their shape. Not in the original.

#include "CMILMatrix.h"

class CMilSlaveHandleTable;
class CMilSlaveResource;
class CShape;
class CShapeBase;
struct MILCMD_GEOMETRY_SETTRANSFORM;
struct MILCMD_GEOMETRY_SETTRANSFORMRESOURCE;

class ClipTransform
{
public:
    ClipTransform() : m_fSet(false), m_pTransform(nullptr) {}

    // 10240's CGeometry::ProcessSetTransform (0x180107A8C): the command's 3x2 matrix, as floats.
    void Set(CMilSlaveResource *pOwner, const MILCMD_GEOMETRY_SETTRANSFORM &cmd);

    // 19041's CGeometry::ProcessSetTransform (0x1800D52F0): a transform resource (2D or 3D, or nullptr).
    HRESULT SetResource(CMilSlaveHandleTable *pTable, CMilSlaveResource *pOwner,
                        const MILCMD_GEOMETRY_SETTRANSFORMRESOURCE &cmd);

    void UnRegister(CMilSlaveResource *pOwner);

    // The shape under the transform (10240's CGeometry::GetShapeDataNoRef 0x180058BBC): a new shape the caller owns
    // when there is a transform and it is not the identity; nullptr otherwise, the shape standing as it is. The size is the
    // visual's, which an anchor point is relative to.
    HRESULT Apply(const CShapeBase &shape, CShape **ppTransformed, float width = 0.0f, float height = 0.0f) const;

private:
    bool m_fSet;
    CMILMatrix m_matrix;
    CMilSlaveResource *m_pTransform;        // 19041: a registered 2D or 3D transform resource, or nullptr
};

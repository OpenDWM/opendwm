#pragma once

// docs/CMilGeometryDuce.md: the abstract 2D geometry resource. It caches its shape at +0x20; OnChanged marks the cache
// dirty and GetShapeData rebuilds it with GetShapeDataCore.

#include "CMilSlaveResource.h"
#include "CShapeBase.h"

class CMilGeometryDuce : public CMilSlaveResource
{
public:
    // Vtable 0x7FF4E176F30.
    bool IsOfType(MIL_RESOURCE_TYPE type) const override;                               // +0x30

protected:
    BOOL OnChanged(NotificationEventArgs::Flags flags) override;                        // +0x40
    virtual HRESULT GetShapeDataCore(CShapeBase **ppShape) = 0;                         // +0x48

public:
    HRESULT GetShapeData(CShapeBase **ppShape);
    HRESULT GetBoundsSafe(CMilRectF *prcBounds);
    // OpenDWM (docs/CMilNode.md): the geometry a vector shape draws: its outline with its curves, under its transform and
    // trimmed. The caller's.
    virtual HRESULT BuildOutline(CShape **ppShape)
    {
        *ppShape = nullptr;
        return E_NOTIMPL;
    }

protected:
    // The factory creates every geometry with its cache dirty.
    explicit CMilGeometryDuce(CComposition *pComposition)
    {
        UNREFERENCED_PARAMETER(pComposition);
        SetDirty();
    }

public:
    CShapeBase *m_pShape;       // +0x20 the cached shape (owned by the subclass)
};
static_assert(offsetof(CMilGeometryDuce, m_pShape) == 0x20, "CMilGeometryDuce layout");
static_assert(sizeof(CMilGeometryDuce) == 0x28, "CMilGeometryDuce layout");

// 0x7FF4E0B9B9C GetGeometryCurrentValue: the geometry's shape, or NULL when there is no geometry.
HRESULT GetGeometryCurrentValue(CMilGeometryDuce *pGeometry, CShapeBase **ppShape);

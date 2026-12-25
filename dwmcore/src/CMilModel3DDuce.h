#pragma once

// docs/CMilModel3DGroupDuce.md: the abstract 3D model (type 0x04): a group, an ambient light or a geometry model, each
// with an optional 3D transform at +0x20. The binary has no vtable of its own for it; the defaults below are the
// folded bodies its subclasses' vtables share.

#include "CMilSlaveResource.h"
#include "CMilTransform3DDuce.h"

class CMILMatrix;
class CPrerenderWalker;
class CModelRenderWalker;

class CMilModel3DDuce : public CMilSlaveResource
{
public:
    // 0x7FF4E0E784C (named CMilModel3DGroupDuce::GetTransform, shared by every model)
    virtual CMilTransform3DDuce *GetTransform() { return m_pTransform; }               // +0x48
    virtual HRESULT PreRender(CPrerenderWalker *pWalker, CMILMatrix *pTransform)         // +0x50 0x7FF4E0B44A8
    {
        UNREFERENCED_PARAMETER(pWalker);
        UNREFERENCED_PARAMETER(pTransform);
        return S_OK;
    }
    virtual HRESULT Render(CModelRenderWalker *pWalker)                                  // +0x58 0x7FF4E0B44A8
    {
        UNREFERENCED_PARAMETER(pWalker);
        return S_OK;
    }
    virtual void PostRender(CModelRenderWalker *pWalker) { UNREFERENCED_PARAMETER(pWalker); }  // +0x60 0x7FF4E0B44CC
    virtual HRESULT GetDepthSpan(CMILMatrix *pTransform, float &flNear, float &flFar)    // +0x68 0x7FF4E0B44A8
    {
        UNREFERENCED_PARAMETER(pTransform);
        UNREFERENCED_PARAMETER(flNear);
        UNREFERENCED_PARAMETER(flFar);
        return S_OK;
    }

protected:
    CMilModel3DDuce() : m_pTransform(nullptr) {}

public:
    CMilTransform3DDuce *m_pTransform;  // +0x20
};
static_assert(offsetof(CMilModel3DDuce, m_pTransform) == 0x20, "CMilModel3DDuce layout");

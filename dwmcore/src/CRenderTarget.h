#pragma once

// docs/CRenderTarget.md: the abstract server-side render target (type 0x17): a root visual drawn with a drawing
// context that is created on first use. The command slots +0x60..+0x90 are the target commands' handlers; the base
// answers E_UNEXPECTED.

#include "CMilSlaveResource.h"

class CDrawingContext;
class CMilVisual;

class CRenderTarget : public CMilSlaveResource
{
public:
    // Vtable 0x7FF4E176AA0.
    ~CRenderTarget() override;                                                          // +0x18
    bool IsOfType(MIL_RESOURCE_TYPE type) const override;                               // +0x30
    virtual HRESULT Render(bool *pfPresentNeeded) { UNREFERENCED_PARAMETER(pfPresentNeeded); return E_NOTIMPL; }  // +0x48
    virtual HRESULT Present() { return S_OK; }                                          // +0x50 0x7FF4E0B44A8
    virtual HRESULT NotifyInvalidDisplaySet() { return S_OK; }                          // +0x58 0x7FF4E0B44A8
    virtual HRESULT ProcessSetRoot(CMilSlaveHandleTable *pTable, const MILCMD_TARGET_SETROOT *pCmd);       // +0x60
    virtual HRESULT ProcessSetClearColor(CMilSlaveHandleTable *pTable, const MILCMD_TARGET_SETCLEARCOLOR *pCmd)  // +0x68
    {
        UNREFERENCED_PARAMETER(pTable);
        UNREFERENCED_PARAMETER(pCmd);
        return E_UNEXPECTED;
    }
    virtual HRESULT ProcessInvalidate(CMilSlaveHandleTable *pTable, const MILCMD_TARGET_INVALIDATE *pCmd,
                                      const void *pvData, UINT cbData)                  // +0x70
    {
        UNREFERENCED_PARAMETER(pTable);
        UNREFERENCED_PARAMETER(pCmd);
        UNREFERENCED_PARAMETER(pvData);
        UNREFERENCED_PARAMETER(cbData);
        return E_UNEXPECTED;
    }
    virtual HRESULT ProcessOp72(CMilSlaveHandleTable *pTable, const MILCMD_TARGET_OP72 *pCmd)  // +0x78 (guess: name)
    {
        UNREFERENCED_PARAMETER(pTable);
        UNREFERENCED_PARAMETER(pCmd);
        return E_UNEXPECTED;
    }
    virtual HRESULT ProcessUpdateWindowSettings(CMilSlaveHandleTable *pTable,
                                                const MILCMD_TARGET_UPDATEWINDOWSETTINGS *pCmd)  // +0x80
    {
        UNREFERENCED_PARAMETER(pTable);
        UNREFERENCED_PARAMETER(pCmd);
        return E_UNEXPECTED;
    }
    virtual HRESULT InvalidateRect(RECT *prc) { UNREFERENCED_PARAMETER(prc); return E_UNEXPECTED; }  // +0x88
    virtual HRESULT ReleaseTargetForDisplayChange() = 0;                                // +0x90

    // 0x7FF4E146754: opcode 27's handler, called directly by the dispatcher on a visual.
    static HRESULT ProcessSetFlags(CMilSlaveHandleTable *pTable, const MILCMD_TARGET_SETFLAGS *pCmd)
    {
        UNREFERENCED_PARAMETER(pTable);
        UNREFERENCED_PARAMETER(pCmd);
        return E_UNEXPECTED;
    }

protected:
    using CMilSlaveResource::Initialize;

    // 0x7FF4E102790 CRenderTarget::CRenderTarget
    explicit CRenderTarget(CComposition *pComposition)
        : m_pComposition(pComposition), m_pRoot(nullptr), m_pDrawingContext(nullptr)
    {
    }

    HRESULT Initialize(CComposition *pComposition);
    HRESULT GetDrawingContext(CDrawingContext **ppContext, bool fUnused);
    void ReleaseDrawingContext();

public:
    CComposition *m_pComposition;           // +0x20 no reference
    CMilVisual *m_pRoot;                    // +0x28
    CDrawingContext *m_pDrawingContext;     // +0x30
};
static_assert(sizeof(CRenderTarget) == 0x38, "CRenderTarget layout");

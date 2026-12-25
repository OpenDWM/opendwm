#pragma once

// docs/ResponseItem.md: a reply that waits for presents (CPresentHistory): every outstanding DX surface update holds
// a "DX surface reference"; when the last one is dropped the item is queued, and after the next present
// (CPresentHistory::ProcessPostPresentResponse) PresentComplete sends the reply. A failure is sent once (SendFailure).

#include "CMILRefCountBase.h"

class CPresentHistory;

class ResponseItem : public CMILRefCountBase
{
public:
    explicit ResponseItem(CPresentHistory *pPresentHistory);
    ~ResponseItem() override;

    // Vtable (ResponseItem::`vftable' 0x7FF4E175668): CMILRefCountBase's, then:
    virtual HRESULT PresentComplete() = 0;                  // +0x18
protected:
    virtual HRESULT SendFailure(HRESULT hr) = 0;            // +0x20

public:
    void AddDxSurfaceReference() { m_cDxSurfaceReferences++; }
    void ReleaseDxSurfaceReference()
    {
        if (m_cDxSurfaceReferences-- == 1)
            DxSurfaceReferenceReachedZero();
    }
    void AdjustCaptureRef(UINT cReferences);
    // Sends the first failure (inlined everywhere in the binary; line 95 is the original's).
    void SetFailure(HRESULT hr);
    HRESULT GetFailure() const { return m_hrFailure; }

private:
    void DxSurfaceReferenceReachedZero();

protected:
    CPresentHistory *m_pPresentHistory;     // +0x10
    LONG m_cDxSurfaceReferences;            // +0x18 1 for the creator
    HRESULT m_hrFailure;                    // +0x1C the failure sent, or S_OK
};
static_assert(sizeof(ResponseItem) == 0x20, "ResponseItem layout");

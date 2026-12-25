#pragma once

// docs/CMilSharedSectionDuce.md: OpenDWM's shared section (type 0x4F04, command 0x4F08), 10240's CSharedSection: a
// view of a section another process writes, from which primitive groups take their content, animations their
// primitives and keyframes, expressions their programs; and in which expressions keep their caches. Not in the
// original.

#include "CMilSlaveResource.h"

class CMilSharedSectionDuce : public CMilSlaveResource
{
public:
    explicit CMilSharedSectionDuce(CComposition *pComposition) { UNREFERENCED_PARAMETER(pComposition); }
    ~CMilSharedSectionDuce() override;

    bool IsOfType(MIL_RESOURCE_TYPE type) const override;

    HRESULT ProcessUpdate(CMilSlaveHandleTable *pTable, const MILCMD_SHAREDSECTION *pCmd);

    // cb bytes at ib of the view; nullptr when the view does not hold them all (10240's
    // CSharedSection::ResolveAllocation 0x1800DD550).
    const BYTE *Resolve(UINT ib, UINT cb) const;
    // The same, for dwmcore to write; nullptr for a read-only view too.
    BYTE *ResolveWritable(UINT ib, UINT cb) const;

private:
    void Unmap();

public:
    BYTE *m_pbView;             // nullptr: no view
    UINT m_cbView;
    bool m_fWritable;           // mapped for writing (else read-only)
};

#pragma once

// docs/CMILObject.md: a CMILCOMBase with a non-owning pointer to the factory that created it.

#include "CMILCOMBase.h"

class CMILFactory;

class CMILObject : public CMILCOMBase
{
public:
    explicit CMILObject(CMILFactory *pFactory) : m_pFactory(pFactory) {}
    ~CMILObject() override {}

    // Vtable 0x7FF4E178190.
    DECLARE_MIL_COM_BASE
    HRESULT HrFindInterface(REFIID riid, void **ppv) override;

protected:
    CMILFactory *m_pFactory;    // +0x10 not AddRef'd
};
static_assert(sizeof(CMILObject) == 0x18, "CMILObject layout");

#pragma once

// docs/CMILCOMBase.md: COM-style refcount and QueryInterface base. Concrete classes implement QueryInterface, AddRef
// and Release with the Internal* helpers, and HrFindInterface for their own interfaces.

#include "WPF.h"

class CMILCOMBase
{
public:
    DECLARE_PROCESS_HEAP_DELETE

    CMILCOMBase() : m_cRef(0) {}

    // Vtable 0x7FF4E17ACA8.
    virtual HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void **ppv) = 0;     // +0x00
    virtual ULONG STDMETHODCALLTYPE AddRef() = 0;                                      // +0x08
    virtual ULONG STDMETHODCALLTYPE Release() = 0;                                     // +0x10
    virtual ~CMILCOMBase() {}                                                          // +0x18
    virtual HRESULT HrFindInterface(REFIID riid, void **ppv) = 0;                      // +0x20

    ULONG InternalAddRef();
    ULONG InternalRelease();
    HRESULT InternalQueryInterface(REFIID riid, void **ppv);

protected:
    volatile LONG m_cRef;       // +0x08 -1 after the last Release ("freed")
};
static_assert(sizeof(CMILCOMBase) == 0x10, "CMILCOMBase layout");

// The IUnknown methods of a class that derives from CMILCOMBase (the folded thunks 0x7FF4E0B5748, 0x7FF4E0B10A8 and
// 0x7FF4E0B2C70 in the original's vtables).
#define DECLARE_MIL_COM_BASE                                                                                  \
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void **ppv) override                               \
    {                                                                                                         \
        return InternalQueryInterface(riid, ppv);                                                             \
    }                                                                                                         \
    ULONG STDMETHODCALLTYPE AddRef() override { return InternalAddRef(); }                                    \
    ULONG STDMETHODCALLTYPE Release() override { return InternalRelease(); }

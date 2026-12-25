#pragma once

// docs/CColorReduce.md: the base of the palette generators (IColorReduce): a plain (non-interlocked) refcount.

#include "WPF.h"

struct IColorReduce : public IUnknown
{
    virtual HRESULT AddPixels(BYTE *pbPixels, int cPixels) = 0;                             // +0x18
    virtual HRESULT AddPixelCounts(BYTE *pbPixels, WORD *pCounts, int cPixels) = 0;         // +0x20
    virtual LOGPALETTE *GenerateLOGPALETTE() = 0;                                           // +0x28
    virtual HRESULT Reset() = 0;                                                            // +0x30
};

class CColorReduce : public IColorReduce
{
public:
    DECLARE_PROCESS_HEAP_DELETE

    CColorReduce() : m_cRef(0) {}

    // Vtable 0x7FF4E183620.
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void **ppv) override;
    ULONG STDMETHODCALLTYPE AddRef() override;
    ULONG STDMETHODCALLTYPE Release() override;
    virtual ~CColorReduce() {}                                                              // +0x38

protected:
    UINT m_cRef;            // +0x08
};
static_assert(sizeof(CColorReduce) == 0x10, "CColorReduce layout");

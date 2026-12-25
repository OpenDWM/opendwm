// docs/CHwColorComponentSource.md

#include "CHwColorComponentSource.h"
#include "Instrumentation.h"

// 0x7FF4E104B54 CHwColorComponentSource::Create
// (0x7FF4E104BC0 CHwColorComponentSource::CHwColorComponentSource is the inline constructor.)
HRESULT CHwColorComponentSource::Create(CHwColorComponentSource **const ppSource)
{
    CHwColorComponentSource *pSource = HeapNew<CHwColorComponentSource>();
    if (!pSource)
    {
        DoStackCapture(E_OUTOFMEMORY, 42);
        return E_OUTOFMEMORY;
    }
    pSource->AddRef();
    *ppSource = pSource;
    return S_OK;
}

// 0x7FF4E0D4200 CHwColorComponentSource::GetSourceType
TMILFlagsEnum<CHwColorSource::TypeFlagsEnum> CHwColorComponentSource::GetSourceType() const
{
    return Programmatic;
}

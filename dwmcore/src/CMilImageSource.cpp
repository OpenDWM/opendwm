// docs/CMilImageSource.md

#include "CMilImageSource.h"

// 0x7FF4E14B800 CMilImageSource::IsOfType
bool CMilImageSource::IsOfType(MIL_RESOURCE_TYPE type) const
{
    return type == TYPE_IMAGESOURCE;
}

// 0x7FF4E14B810 CMilImageSource::HrFindInterface
// IDWMPixelFormat answers the +0x20 interface; other IIDs E_NOTIMPL.
HRESULT CMilImageSource::HrFindInterface(REFIID riid, void **ppv)
{
    if (!ppv)
        return E_INVALIDARG;
    if (riid != IID_IDWMPixelFormat)
        return E_NOTIMPL;
    *ppv = static_cast<IDWMPixelFormat *>(this);
    return S_OK;
}

// 0x7FF4E0BA48C CMilImageSource::IsBitmapContent (the folded `return true`, in the header)
// 0x7FF4E0B441C CMilImageSource::IsDynamic (the folded `return false`, in the header)

// 0x7FF4E14F940 CMilImageSource::GetBitmapSource
HRESULT CMilImageSource::GetBitmapSource(IMILBitmapSource **ppSource)
{
    if (ppSource)
        *ppSource = nullptr;
    return S_OK;
}

// 0x7FF4E0EF3F0 GetBitmapCurrentValue
HRESULT GetBitmapCurrentValue(CMilImageSource *pImageSource, IMILBitmapSource **ppSource)
{
    HRESULT hr = S_OK;
    *ppSource = nullptr;
    if (pImageSource)
    {
        hr = pImageSource->GetBitmapSource(ppSource);
        if (FAILED(hr))
            DoStackCapture(hr, 110);
    }
    return hr;
}

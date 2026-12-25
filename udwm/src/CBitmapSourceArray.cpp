#include "CBitmapSourceArray.h"
#include "CBitmapSource.h"
#include "Globals.h"

// 0x7FF72FA7A98 CBitmapSourceArray::ReleaseContents
void CBitmapSourceArray::ReleaseContents(bool fShrink)
{
    for (UINT i = 0; i < m_cCount; ++i)
        ReleaseInterface((*this)[i]);
    m_cCount = 0;
    if (fShrink)
        ShrinkToSize(sizeof(CBitmapSource *));
}

// 0x7FF72FA9D40 CBitmapSourceArray::operator==
// Same count and the same pointers.
bool CBitmapSourceArray::operator==(const CBitmapSourceArray &other)
{
    if (m_cCount != other.m_cCount)
        return false;
    for (UINT i = 0; i < m_cCount; ++i)
    {
        if ((*this)[i] != other[i])
            return false;
    }
    return true;
}

// 0x7FF72FA9DA4 CBitmapSourceArray::CopyAndAddRef
HRESULT CBitmapSourceArray::CopyAndAddRef(const CBitmapSourceArray &source)
{
    ReleaseContents(false);

    HRESULT hr = AddMultipleAndSet(sizeof(CBitmapSource *), source.m_cCount, source.m_pData);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x38E);
        return hr;
    }

    for (UINT i = 0; i < m_cCount; ++i)
        (*this)[i]->AddRef();
    return hr;
}

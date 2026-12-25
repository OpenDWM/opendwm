#pragma once

#include "DynArrayImpl.h"

class CBitmapSource;

// docs/CBitmapSourceArray.md: an array of referenced CBitmapSource pointers (frame part and button image sets).
class CBitmapSourceArray : public DynArray<CBitmapSource *>
{
public:
    void ReleaseContents(bool fShrink);
    bool operator==(const CBitmapSourceArray &other);
    HRESULT CopyAndAddRef(const CBitmapSourceArray &source);
};
static_assert(sizeof(CBitmapSourceArray) == 0x20, "CBitmapSourceArray layout");

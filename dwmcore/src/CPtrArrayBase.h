#pragma once

// docs/CPtrArrayBase.md: a pointer list in one tagged word. 0: empty; p | 1: one element p; b | 2: a heap block b
// with b[0] = count, b[1] = capacity and the elements from b[2]. Elements must be 4-byte aligned.

#include "dwmcore.h"

class CPtrArrayBase
{
protected:
    CPtrArrayBase() : m_data(0) {}

    UINT_PTR operator[](SIZE_T index) const;
    void Clear();
    bool Remove(UINT_PTR element);
    HRESULT InsertAt(UINT_PTR element, SIZE_T index);

    SIZE_T GetCount() const
    {
        return (m_data & 2) ? *(const SIZE_T *)(m_data & ~(UINT_PTR)3) : (m_data & 1);
    }

    UINT_PTR m_data;    // +0x00
};
static_assert(sizeof(CPtrArrayBase) == 8, "CPtrArrayBase layout");

template <typename T>
class CPtrArray : public CPtrArrayBase
{
public:
    ~CPtrArray() { Clear(); }

    SIZE_T GetCount() const { return CPtrArrayBase::GetCount(); }
    T *operator[](SIZE_T index) const { return reinterpret_cast<T *>(CPtrArrayBase::operator[](index)); }
    HRESULT Add(T *p) { return InsertAt(reinterpret_cast<UINT_PTR>(p), GetCount()); }
    HRESULT InsertAt(T *p, SIZE_T index) { return CPtrArrayBase::InsertAt(reinterpret_cast<UINT_PTR>(p), index); }
    bool Remove(T *p) { return CPtrArrayBase::Remove(reinterpret_cast<UINT_PTR>(p)); }
    void Clear() { CPtrArrayBase::Clear(); }

private:
    using CPtrArrayBase::InsertAt;
};

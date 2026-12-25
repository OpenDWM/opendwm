// docs/CLazyMemBlock.md

#include "CLazyMemBlock.h"
#include "WPF.h"

// 0x7FF4E0F1600 CLazyMemBlock::Clean
void CLazyMemBlock::Clean()
{
    if (m_pv)
    {
        WPF::g_pProcessHeap->Free(m_pv);
        m_pv = nullptr;
        m_cb = 0;
    }
}

// 0x7FF4E0F1634 CLazyMemBlock::Reallocate
void *CLazyMemBlock::Reallocate(UINT cb)
{
    if (m_pv)
        WPF::g_pProcessHeap->Free(m_pv);
    m_pv = WPF::g_pProcessHeap->Alloc(cb);
    m_cb = m_pv ? cb : 0;
    return m_pv;
}

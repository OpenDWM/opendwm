#pragma once

// docs/CLazyMemBlock.md: a scratch buffer from the process heap, allocated on demand. Reallocate discards the contents.

#include "dwmcore.h"

class CLazyMemBlock
{
public:
    CLazyMemBlock() : m_pv(nullptr), m_cb(0) {}
    ~CLazyMemBlock() { Clean(); }

    // A buffer of at least cb bytes (NULL when the allocation fails).
    void *GetMem(UINT cb) { return cb <= m_cb ? m_pv : Reallocate(cb); }
    UINT GetSize() const { return m_cb; }
    void Clean();

private:
    void *Reallocate(UINT cb);

    void *m_pv;     // +0x00
    UINT m_cb;      // +0x08 0 when there is no block
};
static_assert(sizeof(CLazyMemBlock) == 0x10, "CLazyMemBlock layout");

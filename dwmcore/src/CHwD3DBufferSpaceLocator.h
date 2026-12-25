#pragma once

// docs/CHwD3DBufferSpaceLocator.md: the ring allocator of a dynamic D3D buffer (the device's vertex and index buffers):
// each lock takes the next aligned chunk with WRITE_NO_OVERWRITE, and wraps to the start with WRITE_DISCARD.

#include "dwmcore.h"
#include <d3d10_1.h>

class CHwD3DBufferSpaceLocator
{
public:
    UINT GetNextUsableNumberOfElements(UINT cbElement) const;

    friend struct DeviceTestAccess;     // tests/DeviceDiffTests.cpp

protected:
    explicit CHwD3DBufferSpaceLocator(UINT cbBuffer);

    void AdvanceToNextChunk(UINT cElements, UINT cbElement, D3D10_MAP *const pMapType, UINT *const puFirstElement);

    UINT m_cbOffset;            // +0x00 start of the current chunk
    UINT m_cbLastChunk;         // +0x04 size of the current chunk
    UINT m_cbElement;           // +0x08 element size of the current chunk
    UINT m_cbBuffer;            // +0x0C the buffer's size
};
static_assert(sizeof(CHwD3DBufferSpaceLocator) == 0x10, "CHwD3DBufferSpaceLocator layout");

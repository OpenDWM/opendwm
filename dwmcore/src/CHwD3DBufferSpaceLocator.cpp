// docs/CHwD3DBufferSpaceLocator.md

#include "CHwD3DBufferSpaceLocator.h"

// 0x7FF4E103E70 CHwD3DBufferSpaceLocator::CHwD3DBufferSpaceLocator
CHwD3DBufferSpaceLocator::CHwD3DBufferSpaceLocator(UINT cbBuffer) : m_cbOffset(0), m_cbLastChunk(0), m_cbBuffer(cbBuffer)
{
}

// 0x7FF4E0BF67C CHwD3DBufferSpaceLocator::AdvanceToNextChunk
// The next chunk starts after the last one, aligned to the new element size; it wraps (and discards) when it would not
// fit. *puFirstElement is the chunk's first element.
void CHwD3DBufferSpaceLocator::AdvanceToNextChunk(UINT cElements, UINT cbElement, D3D10_MAP *const pMapType,
                                                  UINT *const puFirstElement)
{
    m_cbOffset += m_cbLastChunk;
    if (m_cbOffset % cbElement)
        m_cbOffset = cbElement + m_cbOffset - m_cbOffset % cbElement;
    m_cbElement = cbElement;
    m_cbLastChunk = cbElement * cElements;
    if (cbElement * cElements + m_cbOffset > m_cbBuffer)
    {
        m_cbOffset = 0;
        *pMapType = D3D10_MAP_WRITE_DISCARD;
    }
    else
    {
        *pMapType = D3D10_MAP_WRITE_NO_OVERWRITE;
    }
    *puFirstElement = m_cbOffset / cbElement;
}

// 0x7FF4E0E9E58 CHwD3DBufferSpaceLocator::GetNextUsableNumberOfElements
// How many elements (a multiple of 3) the next lock can take without wrapping, or the whole buffer when fewer than 3 are
// left.
UINT CHwD3DBufferSpaceLocator::GetNextUsableNumberOfElements(UINT cbElement) const
{
    UINT c = (m_cbBuffer - m_cbLastChunk - m_cbOffset) / cbElement;
    if (c < 3)
        c = m_cbBuffer / cbElement;
    return 3 * (c / 3);
}

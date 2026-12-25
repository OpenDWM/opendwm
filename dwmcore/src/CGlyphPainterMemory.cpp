// docs/CGlyphPainterMemory.md

#include "CGlyphPainterMemory.h"

// 0x7FF4E0C2A5C CGlyphPainterMemory::CleanHuge
// Frees the alpha-map buffer when it has grown past 16 KB.
void CGlyphPainterMemory::CleanHuge()
{
    if (m_alphaMap.GetSize() > 0x4000)
        m_alphaMap.Clean();
}

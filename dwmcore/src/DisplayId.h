#pragma once

// docs/CDisplay.md: the identifier of a display (its index in the display set), passed by value. None (-1) means
// "no particular display"; Invalid (-2) is never a display.

#include "dwmcore.h"

class DisplayId
{
public:
    UINT m_value;

    // 0x7FF4E0E9E24 DisplayId::operator uint
    bool operator==(const DisplayId &other) const { return m_value == other.m_value; }
    bool operator!=(const DisplayId &other) const { return m_value != other.m_value; }

    static const DisplayId None;        // 0x7FF4E18CF5C
    static const DisplayId Invalid;     // 0x7FF4E1922C0
};
static_assert(sizeof(DisplayId) == 4, "DisplayId layout");

inline const DisplayId DisplayId::None = { 0xFFFFFFFF };
inline const DisplayId DisplayId::Invalid = { 0xFFFFFFFE };

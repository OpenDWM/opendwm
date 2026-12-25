// docs/CColorKey.md

#include "CColorKey.h"

// 0x7FF4E0B5ACC CColorKey::CColorKey
CColorKey::CColorKey()
{
    m_min.r = m_min.g = m_min.b = m_min.a = 1.0f;
    m_max.r = m_max.g = m_max.b = m_max.a = 0.0f;
}

// 0x7FF4E0D9D10 CColorKey::IsNonEmpty
bool CColorKey::IsNonEmpty() const
{
    return m_max.a >= m_min.a && m_max.r >= m_min.r && m_max.g >= m_min.g && m_max.b >= m_min.b;
}

// 0x7FF4E0EF320 CColorKey::IsNonEmptyOverNormalizedRange
// Non-empty and overlapping [0, 1] in every channel.
bool CColorKey::IsNonEmptyOverNormalizedRange() const
{
    return IsNonEmpty() && m_min.r <= 1.0f && m_min.g <= 1.0f && m_min.b <= 1.0f && m_min.a <= 1.0f &&
           m_max.r >= 0.0f && m_max.g >= 0.0f && m_max.b >= 0.0f && m_max.a >= 0.0f;
}

// 0x7FF4E0E0A18 CColorKey::operator==
// Two empty keys are equal whatever their bounds.
bool CColorKey::operator==(const CColorKey &other) const
{
    if (!IsNonEmpty() && !other.IsNonEmpty())
        return true;
    return m_min.r == other.m_min.r && m_min.g == other.m_min.g && m_min.b == other.m_min.b &&
           m_min.a == other.m_min.a && m_max.r == other.m_max.r && m_max.g == other.m_max.g &&
           m_max.b == other.m_max.b && m_max.a == other.m_max.a;
}

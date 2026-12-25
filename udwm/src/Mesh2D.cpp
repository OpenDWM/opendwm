#include "Mesh2D.h"

// 0x7FF72FA84A8 Mesh2D::Reset
// Empties every array and frees its memory (ShrinkToSize with a count of 0).
void Mesh2D::Reset()
{
    m_positions.Reset();
    m_texcoords.Reset();
    m_indices.Reset();
    m_colors.Reset();
    m_z = 0.5f;
}

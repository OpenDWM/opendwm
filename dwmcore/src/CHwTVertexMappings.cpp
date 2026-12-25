// docs/CHwTVertexMappings.md

#include "CHwTVertexMappings.h"
#include "CHwTVertexBuffer.h"
#include "CHwConstantColorSource.h"
#include "Instrumentation.h"

// 0x7FF4E0C0260 / 0x7FF4E0CA9B0 CHwTVertexMappings::CHwTVertexMappings
// The constant colour, the texture matrices and the subrectangles are not initialized.
template <class TVertex>
CHwTVertexMappings<TVertex>::CHwTVertexMappings()
{
    m_mvfMapped = 0;
    memset(m_rgWaffleMode, 0, sizeof(m_rgWaffleMode));
    m_fAnyWaffling = false;
    m_matPos2DTransform.m_11 = 1.0f;
    m_matPos2DTransform.m_22 = 1.0f;
    m_matPos2DTransform.m_12 = 0.0f;
    m_matPos2DTransform.m_21 = 0.0f;
    m_matPos2DTransform.m_dx = 0.0f;
    m_matPos2DTransform.m_dy = 0.0f;
}

// 0x7FF4E0C03F4 CHwTVertexMappings::SetTextureMapping (V8 folded with V2)
// Only the identity source mapping (dwSourceCoordIndex -1: from the position) is supported.
template <class TVertex>
HRESULT CHwTVertexMappings<TVertex>::SetTextureMapping(DWORD dwStage, DWORD dwSourceCoordIndex,
                                                      const MILMatrix3x2 *pmatDevicePointToTextureUV)
{
    if (dwSourceCoordIndex != 0xFFFFFFFF)
    {
        DoStackCapture(E_NOTIMPL, 622);
        return E_NOTIMPL;
    }
    if (!pmatDevicePointToTextureUV)
    {
        DoStackCapture(E_NOTIMPL, 623);
        return E_NOTIMPL;
    }
    memcpy(&m_rgmatPointToUV[dwStage], pmatDevicePointToTextureUV, sizeof(MILMatrix3x2));
    m_mvfMapped |= MILVFAttrUV1 << dwStage;
    return S_OK;
}

// 0x7FF4E0D8160 CHwTVertexMappings::SetConstantMapping (V2 folded with V8)
template <class TVertex>
HRESULT CHwTVertexMappings<TVertex>::SetConstantMapping(MilVertexFormatAttribute mvfaDestination,
                                                       const CHwConstantColorSource *pSource)
{
    pSource->GetColor(m_colorStatic);
    m_mvfMapped |= mvfaDestination;
    return S_OK;
}

// 0x7FF4E0D4558 CHwTVertexMappings::SetPositionTransform (V2 folded with V8)
template <class TVertex>
void CHwTVertexMappings<TVertex>::SetPositionTransform(const MILMatrix3x2 &matPositionTransform)
{
    memcpy(&m_matPos2DTransform, &matPositionTransform, sizeof(m_matPos2DTransform));
}

// 0x7FF4E15A320 / 0x7FF4E15AB60 CHwTVertexMappings::SetWaffling
template <class TVertex>
HRESULT CHwTVertexMappings<TVertex>::SetWaffling(DWORD dwStage, const CMilPointAndSizeF *pSubrect,
                                                WaffleModeFlags mode)
{
    m_rgSubrect[dwStage] = *pSubrect;
    m_rgWaffleMode[dwStage] = mode;
    if (!(mode & WaffleModeEnabled))
    {
        m_fAnyWaffling = false;
        for (UINT i = 0; i < c_cStages; i++)
        {
            if (m_rgWaffleMode[i] & WaffleModeEnabled)
            {
                m_fAnyWaffling = true;
                break;
            }
        }
        return S_OK;
    }
    m_fAnyWaffling = true;
    return S_OK;
}

template class CHwTVertexMappings<CD3DVertexXYZDUV2>;
template class CHwTVertexMappings<CD3DVertexXYZDUV8>;

static_assert(sizeof(CHwTVertexMappings<CD3DVertexXYZDUV2>) == 0x88, "CHwTVertexMappings layout");
static_assert(sizeof(CHwTVertexMappings<CD3DVertexXYZDUV8>) == 0x190, "CHwTVertexMappings layout");
static_assert(offsetof(CHwTVertexMappings<CD3DVertexXYZDUV2>, m_rgSubrect) == 0x5C, "CHwTVertexMappings layout");
static_assert(offsetof(CHwTVertexMappings<CD3DVertexXYZDUV8>, m_rgWaffleMode) == 0x16C, "CHwTVertexMappings layout");
static_assert(offsetof(CHwTVertexMappings<CD3DVertexXYZDUV8>, m_fAnyWaffling) == 0x18C, "CHwTVertexMappings layout");

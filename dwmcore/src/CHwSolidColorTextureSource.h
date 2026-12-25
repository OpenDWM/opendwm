#pragma once

// docs/CHwSolidColorTextureSource.md: a constant colour as a 1x1 texture (dynamic B8G8R8A8, refilled when the colour
// changes), for constant sources the builder maps to texture coordinates. Pooled per device
// (CHwSolidColorTextureSourcePool).

#include "CHwTexturedColorSource.h"

class CD3DLockableTexture;

class CHwSolidColorTextureSource : public CHwTexturedColorSource
{
public:
    static HRESULT Create(CD3DDeviceLevel1 *pDevice, CHwSolidColorTextureSource **ppSource);

    // Vtable 0x7FF4E175D50.
    bool IsOpaque() const override;
    HRESULT Realize() override;
    HRESULT SendDeviceStates(DWORD dwStage, DWORD dwSampler) override;

    // Inlined in the binary (CHwConstantColorSource::SendVertexMapping, CHwSolidColorTextureSourcePool::RetrieveTexture).
    void SetColor(const D3DCOLORVALUE &color)
    {
        m_fValidRealization = false;
        m_color = color;
    }

    CHwSolidColorTextureSource(CD3DDeviceLevel1 *pDevice);  // use Create

private:
    ~CHwSolidColorTextureSource() override;

    HRESULT CreateLockableTexture();
    HRESULT FillTexture();

public:
    CD3DLockableTexture *m_pTexture;        // +0x60
    bool m_fValidRealization;               // +0x68 the texture holds m_color
    D3DCOLORVALUE m_color;                  // +0x6C scRGB, not premultiplied (opaque white at first)
};
static_assert(offsetof(CHwSolidColorTextureSource, m_pTexture) == 0x60, "CHwSolidColorTextureSource layout");
static_assert(offsetof(CHwSolidColorTextureSource, m_color) == 0x6C, "CHwSolidColorTextureSource layout");
static_assert(sizeof(CHwSolidColorTextureSource) == 0x80, "CHwSolidColorTextureSource layout");

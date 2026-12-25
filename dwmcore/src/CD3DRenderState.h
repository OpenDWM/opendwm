#pragma once

// docs/CD3DRenderState.md: the device's holder of its CHwRenderStateManager, and the text presets (a base of
// CD3DDeviceLevel1 at +0xF98).

#include "dwmcore.h"
#include <d3d10_1.h>

class CHwRenderStateManager;
class CD3DDeviceLevel1;
struct DisplaySettings;

class CD3DRenderState
{
public:
    void SetAlphaBlendMode(int blendMode, const D3DCOLORVALUE *pBlendFactor);
    void SetRenderState_Text(D3DCOLORVALUE *pColor, const DisplaySettings *pSettings);
    void SetRenderState_ClearTypeText(D3DCOLORVALUE *pColor, const DisplaySettings *pSettings);
    void SetClearTypeOffsets(float rOffsetX, float rOffsetY);

    CHwRenderStateManager *GetRenderStateManager() const { return m_pRenderStateManager; }

protected:
    CD3DRenderState();
    ~CD3DRenderState();

    HRESULT Init(CD3DDeviceLevel1 *pDevice, ID3D10Device *pD3DDevice);

private:
    void SetConstantRegisters(D3DCOLORVALUE *pColor, const DisplaySettings *pSettings);
    void SetTextShaders(UINT uPixelShader);

    CHwRenderStateManager *m_pRenderStateManager;   // +0x00
    CD3DDeviceLevel1 *m_pDevice;                     // +0x08
    BYTE m_reserved10[0x1E0];                       // +0x10 not used by the binary (the device's fields start at +0x1188)
};
static_assert(sizeof(CD3DRenderState) == 0x1F0, "CD3DRenderState layout");

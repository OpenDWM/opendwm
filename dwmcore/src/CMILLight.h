#pragma once

// docs/CMILLightAmbient.md, docs/CMILLightData.md: the ambient light of a drawing context and the lighting state it
// accumulates into (both embedded in CContextState and CDrawingContext).

#include "dwmcore.h"

class CHwPipelineShader;

class CMILLightAmbient
{
public:
    // Vtable 0x7FF4E179C48.
    virtual HRESULT SendShaderData(CHwPipelineShader *pShader, const D3DCOLORVALUE &material, UINT &reg) const;  // +0x00
    virtual void Reserved08() {}        // +0x08 (empty; name unknown; folded: 0x7FF4E0B44CC)

    void Set(const D3DCOLORVALUE *pColor);

    D3DCOLORVALUE m_color;      // +0x08 sRGB
};
static_assert(offsetof(CMILLightAmbient, m_color) == 0x08, "CMILLightAmbient layout");
static_assert(sizeof(CMILLightAmbient) == 0x18, "CMILLightAmbient layout");

// Only the fields Reset and AddAmbientLight touch; the rest belongs to the 3-D lighting code (layer 8 and later).
class CMILLightData
{
public:
    void Reset(bool fUnused);
    void AddAmbientLight(const CMILLightAmbient *pLight);

    bool m_fReserved0;              // +0x00 false
    bool m_fReserved1;              // +0x01 false
    float m_reserved4;              // +0x04 40.0
    BYTE m_reserved8[0x40];         // +0x08
    float m_reserved48[3];          // +0x48 zero
    float m_reserved54;             // +0x54 -FLT_MAX
    BYTE m_reserved58[0x08];        // +0x58
    D3DCOLORVALUE m_ambient;        // +0x60 sum of the ambient lights; alpha 1.0 after Reset
    BYTE m_reserved70[0x18];        // +0x70 the first array (a DynArrayImpl with its count at +0x88)
    UINT m_reserved88;              // +0x88 0
    BYTE m_reserved8C[0x04];        // +0x8C
    BYTE m_reserved90[0x18];        // +0x90 the second array (count at +0xA8)
    UINT m_reservedA8;              // +0xA8 0
    BYTE m_reservedAC[0x04];        // +0xAC
    UINT m_reservedB0;              // +0xB0 0
    UINT m_reservedB4;              // +0xB4 0
    int m_reservedB8;               // +0xB8 -1
};
static_assert(offsetof(CMILLightData, m_ambient) == 0x60, "CMILLightData layout");
static_assert(offsetof(CMILLightData, m_reservedB8) == 0xB8, "CMILLightData layout");

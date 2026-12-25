#pragma once

// docs/CHwDiffuseShader.md: the one-pass shader of a 3-D mesh's material: the HW brush (with its effects) over the
// mesh, source-over (CHwSurfaceRenderTargetSharedData::DeriveHWShader).

#include "CHwFFShader.h"

class CHwDiffuseShader : public CHwFFShader
{
public:
    static HRESULT Create(CD3DDeviceLevel1 *pDevice, CHwBrush *pBrush, IMILEffectList *pEffects,
                          const CHwBrushContext &context, CHwDiffuseShader **ppShader);

    // CHwShader (vtable 0x7FF4E17A680); CMILRefCountBase (0x7FF4E17A6F8 region): the reference count is at +0x40.
    ULONG AddRef() override;
    ULONG Release() override;
    HRESULT Begin(CHwSurfaceRenderTarget *, const CMilRectL &, bool) override { return S_OK; }     // (folded)
    bool IsDiffuse() override { return true; }      // (folded: 0x7FF4E0B44B4)

    explicit CHwDiffuseShader(CD3DDeviceLevel1 *pDevice) : CHwFFShader(pDevice) {}    // use Create

protected:
    HRESULT SetupPassVirtual(IGeometryGenerator *pGeometryGenerator, CHwPipeline *pPipeline,
                             VertexType::Enum *pVertexType, UINT uPass) override;
};
static_assert(sizeof(CHwDiffuseShader) == 0x68, "CHwDiffuseShader layout");

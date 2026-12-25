#pragma once

// docs/CHwFFShader.md: the base of the one-pass "fixed-function" shaders: a HW brush, its effects and the brush
// context, drawn through the shader pipeline (CHwDiffuseShader).

#include "CHwShader.h"
#include "CMILRefCountBase.h"

class CHwBrush;
class CHwBrushContext;
struct IMILEffectList;

class CHwFFShader : public CHwShader, public CMILRefCountBase
{
public:
    // CHwShader (vtable 0x7FF4E17AA48): CreateCompatibleVertexBufferBuilder is E_FAIL (0x7FF4E15D098), End S_OK.
    HRESULT CreateCompatibleVertexBufferBuilder(MilVertexFormat, MilVertexFormatAttribute, CBufferDispenser *,
                                                CHwVertexBuffer::Builder **) override
    {
        return E_FAIL;
    }
    HRESULT End() override { return S_OK; }

protected:
    CHwFFShader(CD3DDeviceLevel1 *pDevice);
    ~CHwFFShader() override;

    HRESULT Init(CHwBrush *pBrush, IMILEffectList *pEffects, const CHwBrushContext &context);

public:
    CHwBrush *m_pBrush;                     // +0x50 the reference passed to Init
    IMILEffectList *m_pEffects;             // +0x58 AddRef'd
    const CHwBrushContext *m_pContext;      // +0x60 the caller's (must outlive the shader's use)
};
static_assert(offsetof(CHwFFShader, m_pBrush) == 0x50, "CHwFFShader layout");
static_assert(sizeof(CHwFFShader) == 0x68, "CHwFFShader layout");

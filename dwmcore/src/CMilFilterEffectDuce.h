#pragma once

// docs/CMilFilterEffectDuce.md: OpenDWM's filter effect (types 0x4F0B-0x4F0E and 0x4F16-0x4F1F, abstract 0x4F0A; 10240's
// CFilterEffect and the fourteen effects derived from it), with its inputs. As a visual's effect (VISUAL_SETEFFECT) it
// applies to what the visual and its children draw. CFilterEffectRenderer draws it (docs/FilterEffects.md). Not in the
// original.

#include "CMilSlaveResource.h"
#include "DynArray.h"
#include "TMilRect.h"
#include "milcore.h"

class CMilFilterEffectDuce : public CMilSlaveResource
{
public:
    // What an input slot reads (GetInput).
    enum class InputKind
    {
        None,               // nothing: transparent
        Content,            // the drawing of the visual whose effect the graph is
        Effect,             // another filter effect's output
        Surface,            // a part of a composition surface's buffer, moved to the origin
        Invalid,            // a resource of another kind, or a handle the table does not know: the graph cannot be drawn
    };

    struct Input
    {
        InputKind kind;
        const CMilFilterEffectDuce *pEffect;            // Effect
        const CMilSlaveResource *pSurface;              // Surface: a composition-surface bitmap
        RECT rcSource;                                  // Surface: its part of the buffer
    };

    // The effect's parameters: the last command of its kind, which holds all of them (10240 copies the same fields).
    union Parameters
    {
        MILCMD_GAUSSIANBLUREFFECT blur;
        MILCMD_COLORMATRIXEFFECT colorMatrix;
        MILCMD_HUEROTATIONEFFECT hueRotation;
        MILCMD_SATURATIONEFFECT saturation;
        MILCMD_BRIGHTNESSEFFECT brightness;
        MILCMD_SHADOWEFFECT shadow;
        MILCMD_TURBULENCEEFFECT turbulence;
        MILCMD_FLOODEFFECT flood;
        MILCMD_ARITHMETICCOMPOSITEEFFECT arithmetic;
        MILCMD_LINEARTRANSFEREFFECT linearTransfer;
        MILCMD_TABLETRANSFEREFFECT tableTransfer;
        MILCMD_COMPOSITEEFFECT composite;
        MILCMD_BLENDEFFECT blend;
        MILCMD_AFFINETRANSFORM2DEFFECT affineTransform;
    };

    CMilFilterEffectDuce(CComposition *pComposition, MIL_RESOURCE_TYPE type);
    ~CMilFilterEffectDuce() override;

    bool IsOfType(MIL_RESOURCE_TYPE type) const override;

    HRESULT ProcessSetInputs(CMilSlaveHandleTable *pTable, const MILCMD_FILTEREFFECT_SETINPUTS *pCmd, const void *pvData,
                             UINT cbData);
    HRESULT ProcessGaussianBlur(CMilSlaveHandleTable *pTable, const MILCMD_GAUSSIANBLUREFFECT *pCmd);
    HRESULT ProcessColorMatrix(CMilSlaveHandleTable *pTable, const MILCMD_COLORMATRIXEFFECT *pCmd);
    HRESULT ProcessHueRotation(CMilSlaveHandleTable *pTable, const MILCMD_HUEROTATIONEFFECT *pCmd);
    HRESULT ProcessSaturation(CMilSlaveHandleTable *pTable, const MILCMD_SATURATIONEFFECT *pCmd);
    HRESULT ProcessBrightness(CMilSlaveHandleTable *pTable, const MILCMD_BRIGHTNESSEFFECT *pCmd);
    HRESULT ProcessShadow(CMilSlaveHandleTable *pTable, const MILCMD_SHADOWEFFECT *pCmd);
    HRESULT ProcessTurbulence(CMilSlaveHandleTable *pTable, const MILCMD_TURBULENCEEFFECT *pCmd);
    HRESULT ProcessFlood(CMilSlaveHandleTable *pTable, const MILCMD_FLOODEFFECT *pCmd);
    HRESULT ProcessArithmeticComposite(CMilSlaveHandleTable *pTable, const MILCMD_ARITHMETICCOMPOSITEEFFECT *pCmd);
    HRESULT ProcessLinearTransfer(CMilSlaveHandleTable *pTable, const MILCMD_LINEARTRANSFEREFFECT *pCmd);
    HRESULT ProcessTableTransfer(CMilSlaveHandleTable *pTable, const MILCMD_TABLETRANSFEREFFECT *pCmd);
    HRESULT ProcessUpdateTable(CMilSlaveHandleTable *pTable, const MILCMD_TABLETRANSFEREFFECT_UPDATETABLE *pCmd,
                               const void *pvData, UINT cbData);
    HRESULT ProcessComposite(CMilSlaveHandleTable *pTable, const MILCMD_COMPOSITEEFFECT *pCmd);
    HRESULT ProcessBlend(CMilSlaveHandleTable *pTable, const MILCMD_BLENDEFFECT *pCmd);
    HRESULT ProcessAffineTransform2D(CMilSlaveHandleTable *pTable, const MILCMD_AFFINETRANSFORM2DEFFECT *pCmd);

    // 10240's SetProperty of each effect: an animated float property (MilProperties::Set).
    HRESULT SetProperty(UINT property, float value);

    MIL_RESOURCE_TYPE GetType() const { return m_type; }
    const Parameters &GetParameters() const { return m_parameters; }
    // A table transfer's table for a channel (0 red .. 3 alpha), and its count (0: the channel is left as it is).
    const float *GetTable(UINT channel, UINT *pcEntries) const;

    // The inputs the effect reads (its D2D effect's input count) and what slot i reads. An effect given no input at all
    // reads the visual's drawing as input 0 (10240's CFilterEffect::GetD2DEffectNoRef 0x180011C44).
    UINT GetInputCount() const;
    Input GetInput(UINT slot) const;

    // The graph's geometry, in effect space (device pixels; docs/FilterEffects.md). GetBoundsFromInputs: the bounds of
    // the output from its inputs' (10240's GetBoundsFromInputs of each effect). GetInputNeeded: the part of input slot
    // needed for rcOutput. GetBounds and GetContentNeeded follow them through the graph from and to the visual's drawing.
    // False for a graph that cannot be drawn: a cycle, or an input that is no filter effect, surface or drawing (10240
    // fails it, and draws nothing).
    CMilRectF GetBoundsFromInputs(const CMilRectF *rgInputBounds) const;
    CMilRectF GetInputNeeded(UINT slot, const CMilRectF &rcOutput) const;
    bool GetBounds(const CMilRectF &rcContent, CMilRectF *prcBounds) const;
    bool GetContentNeeded(const CMilRectF &rcOutput, CMilRectF *prcNeeded) const;
    // Whether a pixel of the output depends on input pixels elsewhere (a blur, a shadow, a transform), so that the visual
    // redraws whole when anything under it changes.
    bool SpreadsPixels() const;

    // The reach of a blur or shadow: three deviations (D2D's kernel radius; 10240's CGaussianBlurEffect::
    // GetBoundsFromInputs 0x180011320).
    float GetBlurReach() const;

    static UINT64 GetUndrawableCount();
    static void CountUndrawable();

private:
    struct InputRecord
    {
        UINT index;
        CMilSlaveResource *pResource;   // registered; nullptr: the visual's drawing, unless fUnknown
        RECT rcSource;
        bool fUnknown;                  // a handle that names no filter effect or composition surface
    };

    void ReleaseInputs();
    template <typename T>
    HRESULT SetParameters(const T *pCmd, T *pParameters);
    bool GetBoundsAtDepth(const CMilRectF &rcContent, UINT depth, CMilRectF *prcBounds) const;
    bool GetContentNeededAtDepth(const CMilRectF &rcOutput, UINT depth, CMilRectF *prcNeeded) const;
    bool SpreadsPixelsAtDepth(UINT depth) const;

    MIL_RESOURCE_TYPE m_type;
    InputRecord *m_rgInputs;
    UINT m_cInputs, m_cInputSlots;
    Parameters m_parameters;
    DynArray<float> m_rgTables[4];      // table transfer
    bool m_rgfTableSet[4];              // UPDATETABLE has set the channel's table (else {0, 1})
};

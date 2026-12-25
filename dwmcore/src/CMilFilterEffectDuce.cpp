// docs/CMilFilterEffectDuce.md (OpenDWM; 10240's CFilterEffect and the effects derived from it)

#include "CMilFilterEffectDuce.h"
#include "CMilSlaveHandleTable.h"
#include "Instrumentation.h"
#include "WPF.h"

#include <math.h>
#include <string.h>

namespace
{
const UINT c_inputRemove = 2;               // MilFilterEffectInput::flags: the input at the index goes
const UINT c_borderModeHard = 1;            // D2D1_BORDER_MODE_HARD
const UINT c_cMaxDepth = 16;                // effects in a chain; deeper is taken for a cycle
const float c_rgDefaultTable[2] = {0.0f, 1.0f};

UINT64 s_cUndrawable;

CMilRectF Inflate(const CMilRectF &rc, float r)
{
    if (rc.IsEmpty())
        return rc;
    return CMilRectF(rc.left - r, rc.top - r, rc.right + r, rc.bottom + r);
}

CMilRectF Intersection(const CMilRectF &a, const CMilRectF &b)
{
    CMilRectF rc(a);
    if (!rc.Intersect(b))
        return CMilRectF(0.0f, 0.0f, 0.0f, 0.0f);
    return rc;
}

CMilRectF Union(const CMilRectF &a, const CMilRectF &b)
{
    if (a.IsEmpty())
        return b;
    CMilRectF rc(a);
    if (!b.IsEmpty())
        rc.Union(b);
    return rc;
}

// The bounds of rc through the 3x2 matrix m (m11, m12, m21, m22, dx, dy: x' = x m11 + y m21 + dx).
CMilRectF TransformBounds(const float (&m)[6], const CMilRectF &rc)
{
    if (rc.IsEmpty())
        return rc;
    const float rgx[4] = {rc.left, rc.right, rc.left, rc.right};
    const float rgy[4] = {rc.top, rc.top, rc.bottom, rc.bottom};
    CMilRectF rcOut(0.0f, 0.0f, 0.0f, 0.0f);
    for (UINT i = 0; i < 4; ++i)
    {
        float x = rgx[i] * m[0] + rgy[i] * m[2] + m[4];
        float y = rgx[i] * m[1] + rgy[i] * m[3] + m[5];
        if (i == 0 || x < rcOut.left)
            rcOut.left = x;
        if (i == 0 || y < rcOut.top)
            rcOut.top = y;
        if (i == 0 || x > rcOut.right)
            rcOut.right = x;
        if (i == 0 || y > rcOut.bottom)
            rcOut.bottom = y;
    }
    return rcOut;
}

bool Invert(const float (&m)[6], float (&inverse)[6])
{
    float det = m[0] * m[3] - m[1] * m[2];
    if (!(fabsf(det) > 1e-12f))
        return false;
    inverse[0] = m[3] / det;
    inverse[1] = -m[1] / det;
    inverse[2] = -m[2] / det;
    inverse[3] = m[0] / det;
    inverse[4] = -(m[4] * inverse[0] + m[5] * inverse[2]);
    inverse[5] = -(m[4] * inverse[1] + m[5] * inverse[3]);
    return true;
}

bool IsZero(float r)
{
    return fabsf(r) <= 0.0000099999997f;
}

// Sets *pTarget to value and notifies, when it changes (each 10240 SetProperty).
HRESULT SetFloat(CMilSlaveResource *pResource, float *pTarget, float value)
{
    if (*pTarget != value)
    {
        *pTarget = value;
        pResource->NotifyOnChanged(NotificationEventArgs::None);
    }
    return S_OK;
}
}

CMilFilterEffectDuce::CMilFilterEffectDuce(CComposition *pComposition, MIL_RESOURCE_TYPE type) : m_type(type)
{
    UNREFERENCED_PARAMETER(pComposition);
    // 10240's defaults, from each effect's constructor (the rest cleared): the saturation is CResourceFactory::Create's
    // (0x180068F74).
    Parameters &p = m_parameters;
    switch (type)
    {
    case TYPE_GAUSSIANBLUREFFECT:       // 0x1800111F8
        p.blur.standardDeviation = 3.0f;
        break;
    case TYPE_COLORMATRIXEFFECT:        // 0x1800F8BA4
        for (UINT i = 0; i < 4; ++i)
            p.colorMatrix.matrix[i][i] = 1.0f;
        p.colorMatrix.alphaMode = 1;    // D2D1_COLORMATRIX_ALPHA_MODE_PREMULTIPLIED
        break;
    case TYPE_SATURATIONEFFECT:
        p.saturation.saturation = 0.5f;
        break;
    case TYPE_BRIGHTNESSEFFECT:         // 0x1800F8B5C
        p.brightness.whitePoint[0] = p.brightness.whitePoint[1] = 1.0f;
        break;
    case TYPE_SHADOWEFFECT:             // 0x1800F8F94
        p.shadow.standardDeviation = 3.0f;
        p.shadow.color[3] = 1.0f;
        break;
    case TYPE_TURBULENCEEFFECT:         // 0x18011D4F0
        p.turbulence.baseFrequency[0] = p.turbulence.baseFrequency[1] = 0.01f;
        p.turbulence.octaves = 1;
        break;
    case TYPE_FLOODEFFECT:              // 0x1800F8D00
        p.flood.color[3] = 1.0f;
        break;
    case TYPE_ARITHMETICCOMPOSITEEFFECT:    // 0x1800F8B18
        p.arithmetic.coefficients[0] = 1.0f;
        break;
    case TYPE_LINEARTRANSFEREFFECT:     // 0x18011DB18: intercepts of 1, where D2D's default is 0
        for (MilLinearTransfer &channel : p.linearTransfer.channels)
            channel.intercept = channel.slope = 1.0f;
        break;
    case TYPE_AFFINETRANSFORM2DEFFECT:  // 0x1800F8AC0
        p.affineTransform.matrix[0] = p.affineTransform.matrix[3] = 1.0f;
        p.affineTransform.sharpness = 1.0f;
        break;
    default:
        break;
    }
}

CMilFilterEffectDuce::~CMilFilterEffectDuce()
{
    ReleaseInputs();
    if (m_rgInputs)
        WPF::g_pProcessHeap->Free(m_rgInputs);
}

bool CMilFilterEffectDuce::IsOfType(MIL_RESOURCE_TYPE type) const
{
    return type == m_type || type == TYPE_FILTEREFFECT;
}

void CMilFilterEffectDuce::ReleaseInputs()
{
    for (UINT i = 0; i < m_cInputs; ++i)
        UnRegisterNotifier(m_rgInputs[i].pResource);
    m_cInputs = 0;
}

// 10240's CFilterEffect::ProcessUpdateInputs (0x180112120): records of 28 bytes, each setting or removing (flags 2) the
// input at its index. A size that is not the count's empties the inputs and fails, as 10240's. An input is a filter
// effect, a composition surface's part (rcSource), or 0 for the visual's drawing; 10240 takes any resource and fails a
// graph naming another (GetD2DEffectNoRef), as the graph here does (GetBounds); a handle the table does not know is kept
// as such an input.
HRESULT CMilFilterEffectDuce::ProcessSetInputs(CMilSlaveHandleTable *pTable, const MILCMD_FILTEREFFECT_SETINPUTS *pCmd,
                                               const void *pvData, UINT cbData)
{
    HRESULT hr = S_OK;
    const MilFilterEffectInput *pRecords = static_cast<const MilFilterEffectInput *>(pvData);
    if (static_cast<UINT64>(pCmd->cInputs) * sizeof(MilFilterEffectInput) != cbData)
    {
        ReleaseInputs();
        IFCFAIL(UCEERR_MALFORMEDPACKET, 41401);
    }
    for (UINT i = 0; i < pCmd->cInputs; ++i)
    {
        const MilFilterEffectInput &record = pRecords[i];
        UINT slot = 0;
        while (slot < m_cInputs && m_rgInputs[slot].index != record.index)
            ++slot;
        if (record.flags & c_inputRemove)
        {
            if (slot < m_cInputs)
            {
                UnRegisterNotifier(m_rgInputs[slot].pResource);
                m_rgInputs[slot] = m_rgInputs[--m_cInputs];
            }
            continue;
        }
        CMilSlaveResource *pResource = nullptr;
        if (record.input)
        {
            pResource = pTable->GetResource(record.input, TYPE_FILTEREFFECT);
            if (!pResource)
                pResource = pTable->GetResource(record.input, TYPE_COMPOSITIONSURFACEBITMAP);
        }
        if (slot == m_cInputs)
        {
            if (m_cInputs == m_cInputSlots)
            {
                UINT cSlots = m_cInputSlots ? m_cInputSlots * 2 : 2;
                InputRecord *pNew = static_cast<InputRecord *>(WPF::g_pProcessHeap->Alloc(cSlots * sizeof(InputRecord)));
                if (!pNew)
                    IFCFAIL(E_OUTOFMEMORY, 41402);
                if (m_rgInputs)
                {
                    memcpy(pNew, m_rgInputs, m_cInputs * sizeof(InputRecord));
                    WPF::g_pProcessHeap->Free(m_rgInputs);
                }
                m_rgInputs = pNew;
                m_cInputSlots = cSlots;
            }
            m_rgInputs[slot].pResource = nullptr;
            ++m_cInputs;
        }
        IFC(RegisterNotifier(pResource), 41403);
        UnRegisterNotifier(m_rgInputs[slot].pResource);
        m_rgInputs[slot].index = record.index;
        m_rgInputs[slot].pResource = pResource;
        m_rgInputs[slot].rcSource = record.rcSource;
        m_rgInputs[slot].fUnknown = record.input && !pResource;
    }
Cleanup:
    NotifyOnChanged(NotificationEventArgs::None);
    return hr;
}

// Each effect's ProcessUpdate copies the command's fields in order (the addresses are on the handlers below); the
// dispatcher has checked the handle's kind (CComposition's command table).
template <typename T>
HRESULT CMilFilterEffectDuce::SetParameters(const T *pCmd, T *pParameters)
{
    *pParameters = *pCmd;
    NotifyOnChanged(NotificationEventArgs::None);
    return S_OK;
}

// 10240's CGaussianBlurEffect::ProcessUpdate (0x1800114F0).
HRESULT CMilFilterEffectDuce::ProcessGaussianBlur(CMilSlaveHandleTable *, const MILCMD_GAUSSIANBLUREFFECT *pCmd)
{
    return SetParameters(pCmd, &m_parameters.blur);
}

// 10240's CColorMatrixEffect::ProcessUpdate (0x180117FD0).
HRESULT CMilFilterEffectDuce::ProcessColorMatrix(CMilSlaveHandleTable *, const MILCMD_COLORMATRIXEFFECT *pCmd)
{
    return SetParameters(pCmd, &m_parameters.colorMatrix);
}

// 10240's CSaturationEffect::ProcessUpdate (0x180118C90), whose body the hue rotation shares.
HRESULT CMilFilterEffectDuce::ProcessHueRotation(CMilSlaveHandleTable *, const MILCMD_HUEROTATIONEFFECT *pCmd)
{
    return SetParameters(pCmd, &m_parameters.hueRotation);
}

// 10240's CSaturationEffect::ProcessUpdate (0x180118C90).
HRESULT CMilFilterEffectDuce::ProcessSaturation(CMilSlaveHandleTable *, const MILCMD_SATURATIONEFFECT *pCmd)
{
    return SetParameters(pCmd, &m_parameters.saturation);
}

// 10240's CBrightnessEffect::ProcessUpdate (0x180117F5C).
HRESULT CMilFilterEffectDuce::ProcessBrightness(CMilSlaveHandleTable *, const MILCMD_BRIGHTNESSEFFECT *pCmd)
{
    return SetParameters(pCmd, &m_parameters.brightness);
}

// 10240's CShadowEffect::ProcessUpdate (0x180118D54).
HRESULT CMilFilterEffectDuce::ProcessShadow(CMilSlaveHandleTable *, const MILCMD_SHADOWEFFECT *pCmd)
{
    return SetParameters(pCmd, &m_parameters.shadow);
}

// 10240's CTurbulenceEffect::ProcessUpdate (0x180118E84).
HRESULT CMilFilterEffectDuce::ProcessTurbulence(CMilSlaveHandleTable *, const MILCMD_TURBULENCEEFFECT *pCmd)
{
    return SetParameters(pCmd, &m_parameters.turbulence);
}

// 10240's CFloodEffect::ProcessUpdate (0x180118378).
HRESULT CMilFilterEffectDuce::ProcessFlood(CMilSlaveHandleTable *, const MILCMD_FLOODEFFECT *pCmd)
{
    return SetParameters(pCmd, &m_parameters.flood);
}

// 10240's CArithmeticCompositeEffect::ProcessUpdate (0x180117EE4).
HRESULT CMilFilterEffectDuce::ProcessArithmeticComposite(CMilSlaveHandleTable *,
                                                         const MILCMD_ARITHMETICCOMPOSITEEFFECT *pCmd)
{
    return SetParameters(pCmd, &m_parameters.arithmetic);
}

// 10240's CLinearTransferEffect::ProcessUpdate (0x180118838).
HRESULT CMilFilterEffectDuce::ProcessLinearTransfer(CMilSlaveHandleTable *, const MILCMD_LINEARTRANSFEREFFECT *pCmd)
{
    return SetParameters(pCmd, &m_parameters.linearTransfer);
}

// 10240's CTableTransferEffect::ProcessUpdate (0x180118DE0).
HRESULT CMilFilterEffectDuce::ProcessTableTransfer(CMilSlaveHandleTable *, const MILCMD_TABLETRANSFEREFFECT *pCmd)
{
    return SetParameters(pCmd, &m_parameters.tableTransfer);
}

// 10240's CTableTransferEffect::ProcessUpdateTable (0x180114030): the floats replace the channel's table, or are added
// to it (fAppend). No data changes nothing. 10240 indexes its four tables by the channel unchecked; one past 3 fails here.
HRESULT CMilFilterEffectDuce::ProcessUpdateTable(CMilSlaveHandleTable *,
                                                 const MILCMD_TABLETRANSFEREFFECT_UPDATETABLE *pCmd, const void *pvData,
                                                 UINT cbData)
{
    if (pCmd->channel >= 4)
        return TraceHR(UCEERR_MALFORMEDPACKET, 42002);
    if (!pvData)
        return S_OK;
    DynArray<float> &table = m_rgTables[pCmd->channel];
    if (!pCmd->fAppend)
        table.Reset(false);
    m_rgfTableSet[pCmd->channel] = true;
    HRESULT hr = table.AddMultipleAndSet(static_cast<const float *>(pvData), cbData / sizeof(float));
    if (FAILED(hr))
        return TraceHR(hr, 42003);
    NotifyOnChanged(NotificationEventArgs::None);
    return S_OK;
}

// 10240's CBlendEffect::ProcessUpdate (0x180118320), which the composite effect's command shares.
HRESULT CMilFilterEffectDuce::ProcessComposite(CMilSlaveHandleTable *, const MILCMD_COMPOSITEEFFECT *pCmd)
{
    return SetParameters(pCmd, &m_parameters.composite);
}

// 10240's CBlendEffect::ProcessUpdate (0x180118320).
HRESULT CMilFilterEffectDuce::ProcessBlend(CMilSlaveHandleTable *, const MILCMD_BLENDEFFECT *pCmd)
{
    return SetParameters(pCmd, &m_parameters.blend);
}

// 10240's CAffineTransform2DEffect::ProcessUpdate (0x180117E34).
HRESULT CMilFilterEffectDuce::ProcessAffineTransform2D(CMilSlaveHandleTable *,
                                                       const MILCMD_AFFINETRANSFORM2DEFFECT *pCmd)
{
    return SetParameters(pCmd, &m_parameters.affineTransform);
}

// 10240's SetProperty of each effect (a float, DCOMPOSITION_EXPRESSION_TYPE 17): the blur's deviation (0, not below 0;
// CGaussianBlurEffect 0x18011CDA0), the colour matrix's elements (3-22, row by row; 0x18011D0A0), the hue rotation's
// angle and the saturation (0; CHueRotationEffect 0x18011D130, both), the brightness's white and black points (2-5;
// 0x18011CF00), the shadow's deviation (0, not below 0) and colour (2-5; 0x18011D440), the arithmetic composite's
// coefficients (2-5; 0x18011DA80), the linear transfer's intercepts and slopes (the D2D property ids, 0x18011DF20), the
// table transfer's entries (id 0xF | channel << 4 | entry << 6, below the table's count; 0x180114430) and the affine
// transform's matrix (4-9; 0x18011E850). Anything else fails, as 10240's (E_INVALIDARG).
HRESULT CMilFilterEffectDuce::SetProperty(UINT property, float value)
{
    Parameters &p = m_parameters;
    switch (m_type)
    {
    case TYPE_GAUSSIANBLUREFFECT:
        if (property == 0)
            return SetFloat(this, &p.blur.standardDeviation, value < 0.0f ? 0.0f : value);
        break;
    case TYPE_COLORMATRIXEFFECT:
        if (property >= 3 && property <= 22)
            return SetFloat(this, &p.colorMatrix.matrix[(property - 3) / 4][(property - 3) % 4], value);
        break;
    case TYPE_HUEROTATIONEFFECT:
        if (property == 0)
            return SetFloat(this, &p.hueRotation.angle, value);
        break;
    case TYPE_SATURATIONEFFECT:
        if (property == 0)
            return SetFloat(this, &p.saturation.saturation, value);
        break;
    case TYPE_BRIGHTNESSEFFECT:
        if (property >= 2 && property <= 3)
            return SetFloat(this, &p.brightness.whitePoint[property - 2], value);
        if (property >= 4 && property <= 5)
            return SetFloat(this, &p.brightness.blackPoint[property - 4], value);
        break;
    case TYPE_SHADOWEFFECT:
        if (property == 0)
            return SetFloat(this, &p.shadow.standardDeviation, value < 0.0f ? 0.0f : value);
        if (property >= 2 && property <= 5)
            return SetFloat(this, &p.shadow.color[property - 2], value);
        break;
    case TYPE_ARITHMETICCOMPOSITEEFFECT:
        if (property >= 2 && property <= 5)
            return SetFloat(this, &p.arithmetic.coefficients[property - 2], value);
        break;
    case TYPE_LINEARTRANSFEREFFECT:
        if (property < 12 && property % 3 != 2)
        {
            MilLinearTransfer &channel = p.linearTransfer.channels[property / 3];
            return SetFloat(this, property % 3 ? &channel.slope : &channel.intercept, value);
        }
        break;
    case TYPE_TABLETRANSFEREFFECT:
    {
        DynArray<float> &table = m_rgTables[(property >> 4) & 3];
        if ((property & 0xF) == 0xF && (property >> 6) < table.GetCount())
            return SetFloat(this, &table[property >> 6], value);
        break;
    }
    case TYPE_AFFINETRANSFORM2DEFFECT:
        if (property >= 4 && property <= 9)
            return SetFloat(this, &p.affineTransform.matrix[property - 4], value);
        break;
    default:
        break;
    }
    return TraceHR(E_INVALIDARG, 42004);
}

// A table is {0, 1} until it is set (10240's constructor, 0x180113E74).
const float *CMilFilterEffectDuce::GetTable(UINT channel, UINT *pcEntries) const
{
    const DynArray<float> &table = m_rgTables[channel];
    if (!m_rgfTableSet[channel])
    {
        *pcEntries = ARRAYSIZE(c_rgDefaultTable);
        return c_rgDefaultTable;
    }
    *pcEntries = table.GetCount();
    return table.GetCount() ? &table[0] : nullptr;
}

// D2D's input counts: none for the turbulence and the flood, two for the composites and the blend (the composite
// effect's default; 10240 sets no other), one otherwise.
UINT CMilFilterEffectDuce::GetInputCount() const
{
    switch (m_type)
    {
    case TYPE_TURBULENCEEFFECT:
    case TYPE_FLOODEFFECT:
        return 0;
    case TYPE_ARITHMETICCOMPOSITEEFFECT:
    case TYPE_COMPOSITEEFFECT:
    case TYPE_BLENDEFFECT:
        return 2;
    default:
        return 1;
    }
}

// 10240's CFilterEffect::GetD2DEffectNoRef (0x180011C44): no input at all reads the visual's drawing at index 0;
// otherwise each record sets its index. An index no record sets reads nothing (guess: D2D fails a draw with an unset
// input; transparent here).
CMilFilterEffectDuce::Input CMilFilterEffectDuce::GetInput(UINT slot) const
{
    Input input = {};
    if (!m_cInputs)
    {
        input.kind = slot == 0 ? InputKind::Content : InputKind::None;
        return input;
    }
    for (UINT i = 0; i < m_cInputs; ++i)
    {
        const InputRecord &record = m_rgInputs[i];
        if (record.index != slot)
            continue;
        if (record.fUnknown)
            input.kind = InputKind::Invalid;
        else if (!record.pResource)
            input.kind = InputKind::Content;
        else if (record.pResource->IsOfType(TYPE_FILTEREFFECT))
        {
            input.kind = InputKind::Effect;
            input.pEffect = static_cast<const CMilFilterEffectDuce *>(record.pResource);
        }
        else
        {
            input.kind = InputKind::Surface;
            input.pSurface = record.pResource;
            input.rcSource = record.rcSource;
        }
        return input;
    }
    return input;
}

float CMilFilterEffectDuce::GetBlurReach() const
{
    if (m_type == TYPE_GAUSSIANBLUREFFECT)
        return 3.0f * m_parameters.blur.standardDeviation;
    if (m_type == TYPE_SHADOWEFFECT)
        return 3.0f * m_parameters.shadow.standardDeviation;
    return 0.0f;
}

// 10240's GetBoundsFromInputs of each effect: the union of the inputs' (CFilterEffect 0x180111D80); a soft-bordered
// blur and a shadow three deviations wider (CGaussianBlurEffect 0x180011320, CShadowEffect 0x18011D270), a hard-bordered
// blur not; the arithmetic composite's by its coefficients (0x18011D790: C1 alone, the intersection; C2 or C3 alone,
// input 0's or 1's; none, empty); the affine transform's input through its matrix (0x18011E420); a flood everywhere
// (0x180099AF0). The turbulence has no bounds of its own in 10240 (no inputs, so none); D2D's output is the rectangle at
// its offset of its size, which is taken here.
CMilRectF CMilFilterEffectDuce::GetBoundsFromInputs(const CMilRectF *rgInputBounds) const
{
    const Parameters &p = m_parameters;
    switch (m_type)
    {
    case TYPE_GAUSSIANBLUREFFECT:
        return p.blur.borderMode == c_borderModeHard ? rgInputBounds[0] : Inflate(rgInputBounds[0], GetBlurReach());
    case TYPE_SHADOWEFFECT:
        return Inflate(rgInputBounds[0], GetBlurReach());
    case TYPE_FLOODEFFECT:
        return CMilRectF::sc_rcInfinite;
    case TYPE_TURBULENCEEFFECT:
        return CMilRectF(p.turbulence.offset[0], p.turbulence.offset[1], p.turbulence.offset[0] + p.turbulence.size[0],
                         p.turbulence.offset[1] + p.turbulence.size[1]);
    case TYPE_AFFINETRANSFORM2DEFFECT:
        return TransformBounds(p.affineTransform.matrix, rgInputBounds[0]);
    case TYPE_ARITHMETICCOMPOSITEEFFECT:
    {
        const float *k = p.arithmetic.coefficients;
        bool rgf[4] = {!IsZero(k[0]), !IsZero(k[1]), !IsZero(k[2]), !IsZero(k[3])};
        if (rgf[0] && !rgf[1] && !rgf[2] && !rgf[3])
            return Intersection(rgInputBounds[0], rgInputBounds[1]);
        if (!rgf[0] && rgf[1] && !rgf[2] && !rgf[3])
            return rgInputBounds[0];
        if (!rgf[0] && !rgf[1] && rgf[2] && !rgf[3])
            return rgInputBounds[1];
        if (!rgf[0] && !rgf[1] && !rgf[2] && !rgf[3])
            return CMilRectF(0.0f, 0.0f, 0.0f, 0.0f);
        return Union(rgInputBounds[0], rgInputBounds[1]);
    }
    default:
    {
        CMilRectF rc(0.0f, 0.0f, 0.0f, 0.0f);
        for (UINT i = 0; i < GetInputCount(); ++i)
            rc = Union(rc, rgInputBounds[i]);
        return rc;
    }
    }
}

// The inverse of GetBoundsFromInputs for one input: a blur's or shadow's output reads its input three deviations
// around; the affine transform's, its input through the inverse matrix (none when it has none); the rest, the same
// pixels. (10240's CalcDirectInversedWorldInputBoundsFromVisibleWorldOutputBounds of each effect.)
CMilRectF CMilFilterEffectDuce::GetInputNeeded(UINT slot, const CMilRectF &rcOutput) const
{
    UNREFERENCED_PARAMETER(slot);
    switch (m_type)
    {
    case TYPE_GAUSSIANBLUREFFECT:
    case TYPE_SHADOWEFFECT:
        return Inflate(rcOutput, GetBlurReach());
    case TYPE_AFFINETRANSFORM2DEFFECT:
    {
        float inverse[6];
        if (!Invert(m_parameters.affineTransform.matrix, inverse))
            return CMilRectF(0.0f, 0.0f, 0.0f, 0.0f);
        return TransformBounds(inverse, rcOutput);
    }
    default:
        return rcOutput;
    }
}

bool CMilFilterEffectDuce::GetBounds(const CMilRectF &rcContent, CMilRectF *prcBounds) const
{
    return GetBoundsAtDepth(rcContent, 0, prcBounds);
}

bool CMilFilterEffectDuce::GetBoundsAtDepth(const CMilRectF &rcContent, UINT depth, CMilRectF *prcBounds) const
{
    if (depth == c_cMaxDepth)
        return false;
    CMilRectF rgBounds[2];
    for (UINT i = 0; i < GetInputCount(); ++i)
    {
        Input input = GetInput(i);
        rgBounds[i] = CMilRectF(0.0f, 0.0f, 0.0f, 0.0f);
        switch (input.kind)
        {
        case InputKind::Invalid:
            return false;
        case InputKind::Content:
            rgBounds[i] = rcContent;
            break;
        case InputKind::Effect:
            if (!input.pEffect->GetBoundsAtDepth(rcContent, depth + 1, &rgBounds[i]))
                return false;
            break;
        case InputKind::Surface:
            rgBounds[i] = CMilRectF(0.0f, 0.0f, static_cast<float>(input.rcSource.right - input.rcSource.left),
                                    static_cast<float>(input.rcSource.bottom - input.rcSource.top));
            break;
        default:
            break;
        }
    }
    *prcBounds = GetBoundsFromInputs(rgBounds);
    return true;
}

bool CMilFilterEffectDuce::GetContentNeeded(const CMilRectF &rcOutput, CMilRectF *prcNeeded) const
{
    *prcNeeded = CMilRectF(0.0f, 0.0f, 0.0f, 0.0f);
    return GetContentNeededAtDepth(rcOutput, 0, prcNeeded);
}

bool CMilFilterEffectDuce::GetContentNeededAtDepth(const CMilRectF &rcOutput, UINT depth, CMilRectF *prcNeeded) const
{
    if (depth == c_cMaxDepth)
        return false;
    for (UINT i = 0; i < GetInputCount(); ++i)
    {
        Input input = GetInput(i);
        if (input.kind == InputKind::Invalid)
            return false;
        if (input.kind == InputKind::Content)
            *prcNeeded = Union(*prcNeeded, GetInputNeeded(i, rcOutput));
        else if (input.kind == InputKind::Effect &&
                 !input.pEffect->GetContentNeededAtDepth(GetInputNeeded(i, rcOutput), depth + 1, prcNeeded))
            return false;
    }
    return true;
}

bool CMilFilterEffectDuce::SpreadsPixels() const
{
    return SpreadsPixelsAtDepth(0);
}

bool CMilFilterEffectDuce::SpreadsPixelsAtDepth(UINT depth) const
{
    if (depth == c_cMaxDepth)
        return false;
    if (m_type == TYPE_GAUSSIANBLUREFFECT || m_type == TYPE_SHADOWEFFECT || m_type == TYPE_AFFINETRANSFORM2DEFFECT)
        return true;
    for (UINT i = 0; i < GetInputCount(); ++i)
    {
        Input input = GetInput(i);
        if (input.kind == InputKind::Effect && input.pEffect->SpreadsPixelsAtDepth(depth + 1))
            return true;
    }
    return false;
}

UINT64 CMilFilterEffectDuce::GetUndrawableCount()
{
    return s_cUndrawable;
}

void CMilFilterEffectDuce::CountUndrawable()
{
    ++s_cUndrawable;
}

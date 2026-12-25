#pragma once

// docs/CMILBrush.md: the realized brushes the render targets fill with (CMILBrushSolid, CMILBrushLinearGradient,
// CMILBrushBitmap), their client interfaces, and LocalMILObject<T>, the variant of a CMILObject class that lives on the
// stack or inside another object (AddRef and Release do nothing).

#include "CMILObject.h"
#include "milcore.h"

// The brush kind, CMILBrush::GetType (names (guess)).
enum BrushTypes
{
    BrushSolid = 1,
    BrushGradientLinear = 2,
    BrushBitmap = 3,
};

// The brush as the render targets see it (vtable 0x7FF4E17AC80; the IUnknown slots come from the derived class).
class CMILBrush : public IUnknown
{
public:
    virtual BrushTypes GetType() const = 0;                         // +0x18
    virtual BOOL ObviouslyHasZeroAlpha() const { return FALSE; }    // +0x20 (folded: 0x7FF4E0B44A8)
};

// The client interfaces (IIDs from HrFindInterface; names (guess)).
extern const IID IID_IMILBrush;                 // {42D076E2-DE9A-47CC-A5E7-F07C7F260685} (0x7FF4E183A98)
extern const IID IID_IMILBrushSolid;            // {78430D18-FA62-47FC-923E-5BA7DA930CFE} (0x7FF4E183AA8)
extern const IID IID_IMILBrushLinearGradient;   // {8EBB46A9-FA49-49B3-BA37-01417203913E} (0x7FF4E183AB8)

class IMILBrush : public IUnknown
{
public:
    virtual CMILBrush *GetClass() = 0;                                                      // +0x18
};

class IMILBrushSolid : public IMILBrush
{
public:
    virtual HRESULT GetColor(D3DCOLORVALUE *pColor) = 0;                                    // +0x20
    virtual void SetColor(const D3DCOLORVALUE *pColor) = 0;                                 // +0x28
};

class IMILBrushGradient : public IMILBrush
{
public:
    virtual void SetEndPoints(const MilPoint2F *pStart, const MilPoint2F *pEnd,
                              const MilPoint2F *pDirection) = 0;                            // +0x20
    virtual MilColorInterpolationMode::Enum GetColorInterpolationMode() const = 0;          // +0x28
    virtual HRESULT SetColorInterpolationMode(MilColorInterpolationMode::Enum mode) = 0;    // +0x30
    virtual HRESULT SetWrapMode(MilGradientWrapMode::Enum mode) = 0;                        // +0x38
    virtual HRESULT SetColors(D3DCOLORVALUE *pColors, UINT cColors) = 0;                    // +0x40
    virtual HRESULT AddColorWithPosition(const D3DCOLORVALUE *pColor, float position) = 0;  // +0x48
};

class IMILBrushLinearGradient : public IMILBrushGradient
{
public:
    virtual void SetLinePoints(const MilPoint2F *pStart, const MilPoint2F *pEnd) = 0;      // +0x50
};

// A CMILObject class used without reference counting: AddRef and Release return 1 (folded: 0x7FF4E0B44B4) and never
// delete. The vtables are LocalMILObject<CMILBrushSolid> (0x7FF4E179E18), <CMILBrushLinearGradient> (0x7FF4E179E40)
// and <CMILBrushBitmap> (0x7FF4E179DF0).
template <class T>
class LocalMILObject : public T
{
public:
    LocalMILObject() : T(nullptr) {}

    ULONG STDMETHODCALLTYPE AddRef() override { return 1; }
    ULONG STDMETHODCALLTYPE Release() override { return 1; }
};

// Pages 8 to 10: IDCompositionDevice3's filter effects (Windows 10), each on the card; every blend mode and every
// composite mode, the card blended with a transformed copy of itself.

#include "Suite.h"

namespace
{
// The card at (30, 30) with effect e.
HRESULT Fx(Ctx &c, V canvas, IDCompositionEffect *e, V *pp = nullptr)
{
    V card;
    HRESULT hr = c.CardBox(canvas, 30.f, 30.f, 100, &card);
    if (pp)
        *pp = card;
    return FAILED(hr) ? hr : card->SetEffect(e);
}

// An affine transform of the visual's own drawing (input 0 unset).
HRESULT Affine(Ctx &c, D2D1_MATRIX_3X2_F m, IDCompositionAffineTransform2DEffect **pp)
{
    HRESULT hr = c.Make(&IDCompositionDevice3::CreateAffineTransform2DEffect, pp);
    return FAILED(hr) ? hr : (*pp)->SetTransformMatrix(m);
}

// The card scaled 0.6 and turned 45 about its centre: a diamond.
D2D1_MATRIX_3X2_F Diamond()
{
    return D2D1::Matrix3x2F::Scale(0.6f, 0.6f, D2D1::Point2F(50, 50)) * RotationAbout(45, 50, 50);
}

D2D1_MATRIX_5X4_F Identity54()
{
    return D2D1::Matrix5x4F(1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0);
}

const Test c_effects[] = {
    {"fx.blur", "Gaussian blur, deviation 4", "The card blurred, its outline soft into the checks.", T_DEVICE3,
     [](Ctx &c, V v) {
         IDCompositionGaussianBlurEffect *e;
         HR(c.Make(&IDCompositionDevice3::CreateGaussianBlurEffect, &e));
         HR(e->SetStandardDeviation(4.f));
         return Fx(c, v, e);
     }},
    {"fx.blurhard", "Gaussian blur, hard border", "Blurred inside, its outline sharp (border mode HARD).", T_DEVICE3,
     [](Ctx &c, V v) {
         IDCompositionGaussianBlurEffect *e;
         HR(c.Make(&IDCompositionDevice3::CreateGaussianBlurEffect, &e));
         HR(e->SetStandardDeviation(4.f));
         HR(e->SetBorderMode(D2D1_BORDER_MODE_HARD));
         return Fx(c, v, e);
     }},
    {"fx.blurzero", "Gaussian blur, deviation 0", "The card unchanged.", T_DEVICE3,
     [](Ctx &c, V v) {
         IDCompositionGaussianBlurEffect *e;
         HR(c.Make(&IDCompositionDevice3::CreateGaussianBlurEffect, &e));
         HR(e->SetStandardDeviation(0.f));
         return Fx(c, v, e);
     }},
    {"fx.brightblack", "Brightness, black point (0, 0.5)", "Darks lifted: the black border mid grey, colours paler.",
     T_DEVICE3,
     [](Ctx &c, V v) {
         IDCompositionBrightnessEffect *e;
         HR(c.Make(&IDCompositionDevice3::CreateBrightnessEffect, &e));
         HR(e->SetBlackPoint(D2D1::Vector2F(0, 0.5f)));
         return Fx(c, v, e);
     }},
    {"fx.brightwhite", "Brightness, white point (1, 0.5)", "Lights lowered: the colours at about half.", T_DEVICE3,
     [](Ctx &c, V v) {
         IDCompositionBrightnessEffect *e;
         HR(c.Make(&IDCompositionDevice3::CreateBrightnessEffect, &e));
         HR(e->SetWhitePoint(D2D1::Vector2F(1, 0.5f)));
         return Fx(c, v, e);
     }},
    {"fx.matrixswap", "Colour matrix: red and blue swapped", "Blue, green / red, cyan.", T_DEVICE3,
     [](Ctx &c, V v) {
         IDCompositionColorMatrixEffect *e;
         HR(c.Make(&IDCompositionDevice3::CreateColorMatrixEffect, &e));
         HR(e->SetMatrix(D2D1::Matrix5x4F(0, 0, 1, 0, 0, 1, 0, 0, 1, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0)));
         return Fx(c, v, e);
     }},
    {"fx.matrixgrey", "Colour matrix: luminance", "Greys: the card's luminance (0.30, 0.59, 0.11).", T_DEVICE3,
     [](Ctx &c, V v) {
         IDCompositionColorMatrixEffect *e;
         HR(c.Make(&IDCompositionDevice3::CreateColorMatrixEffect, &e));
         const float r = 0.30f, g = 0.59f, b = 0.11f;
         HR(e->SetMatrix(D2D1::Matrix5x4F(r, r, r, 0, g, g, g, 0, b, b, b, 0, 0, 0, 0, 1, 0, 0, 0, 0)));
         return Fx(c, v, e);
     }},
    {"fx.matrixalpha", "Colour matrix, straight alpha mode", "Alpha times 0.5 (STRAIGHT): the card at half opacity.",
     T_DEVICE3,
     [](Ctx &c, V v) {
         IDCompositionColorMatrixEffect *e;
         HR(c.Make(&IDCompositionDevice3::CreateColorMatrixEffect, &e));
         D2D1_MATRIX_5X4_F m = Identity54();
         m._44 = 0.5f;
         HR(e->SetMatrix(m));
         HR(e->SetAlphaMode(D2D1_COLORMATRIX_ALPHA_MODE_STRAIGHT));
         return Fx(c, v, e);
     }},
    {"fx.shadow", "Shadow, deviation 3", "A black blurred silhouette of the card (the card itself not drawn).",
     T_DEVICE3,
     [](Ctx &c, V v) {
         IDCompositionShadowEffect *e;
         HR(c.Make(&IDCompositionDevice3::CreateShadowEffect, &e));
         HR(e->SetStandardDeviation(3.f));
         return Fx(c, v, e);
     }},
    {"fx.shadowcolor", "Shadow, red, deviation 6", "A soft red silhouette.", T_DEVICE3,
     [](Ctx &c, V v) {
         IDCompositionShadowEffect *e;
         HR(c.Make(&IDCompositionDevice3::CreateShadowEffect, &e));
         HR(e->SetStandardDeviation(6.f));
         HR(e->SetColor(D2D1::Vector4F(1, 0, 0, 1)));
         return Fx(c, v, e);
     }},
    {"fx.hue90", "Hue rotation 90", "Each colour's hue turned 90 degrees.", T_DEVICE3,
     [](Ctx &c, V v) {
         IDCompositionHueRotationEffect *e;
         HR(c.Make(&IDCompositionDevice3::CreateHueRotationEffect, &e));
         HR(e->SetAngle(90.f));
         return Fx(c, v, e);
     }},
    {"fx.hue180", "Hue rotation 180", "Each colour's hue turned 180 degrees.", T_DEVICE3,
     [](Ctx &c, V v) {
         IDCompositionHueRotationEffect *e;
         HR(c.Make(&IDCompositionDevice3::CreateHueRotationEffect, &e));
         HR(e->SetAngle(180.f));
         return Fx(c, v, e);
     }},
    {"fx.saturation0", "Saturation 0", "Greys.", T_DEVICE3,
     [](Ctx &c, V v) {
         IDCompositionSaturationEffect *e;
         HR(c.Make(&IDCompositionDevice3::CreateSaturationEffect, &e));
         HR(e->SetSaturation(0.f));
         return Fx(c, v, e);
     }},
    {"fx.saturation05", "Saturation 0.5", "Washed-out colours.", T_DEVICE3,
     [](Ctx &c, V v) {
         IDCompositionSaturationEffect *e;
         HR(c.Make(&IDCompositionDevice3::CreateSaturationEffect, &e));
         HR(e->SetSaturation(0.5f));
         return Fx(c, v, e);
     }},
    {"fx.turbulence", "Turbulence (fractal sum)", "Coloured noise over 100x100, frequency 0.05, two octaves.",
     T_DEVICE3,
     [](Ctx &c, V v) {
         IDCompositionTurbulenceEffect *e;
         HR(c.Make(&IDCompositionDevice3::CreateTurbulenceEffect, &e));
         HR(e->SetSize(D2D1::Vector2F(100, 100)));
         HR(e->SetBaseFrequency(D2D1::Vector2F(0.05f, 0.05f)));
         HR(e->SetNumOctaves(2));
         return Fx(c, v, e);
     }},
    {"fx.turbulence2", "Turbulence noise, stitchable, seed 7", "Finer noise (frequency 0.1, three octaves).",
     T_DEVICE3,
     [](Ctx &c, V v) {
         IDCompositionTurbulenceEffect *e;
         HR(c.Make(&IDCompositionDevice3::CreateTurbulenceEffect, &e));
         HR(e->SetSize(D2D1::Vector2F(100, 100)));
         HR(e->SetBaseFrequency(D2D1::Vector2F(0.1f, 0.1f)));
         HR(e->SetNumOctaves(3));
         HR(e->SetSeed(7));
         HR(e->SetNoise(D2D1_TURBULENCE_NOISE_TURBULENCE));
         HR(e->SetStitchable(TRUE));
         return Fx(c, v, e);
     }},
    {"fx.linear", "Linear transfer", "Red halved, green raised by 0.5, blue off: dark red, pale green / blue, "
     "yellowish.", T_DEVICE3,
     [](Ctx &c, V v) {
         IDCompositionLinearTransferEffect *e;
         HR(c.Make(&IDCompositionDevice3::CreateLinearTransferEffect, &e));
         HR(e->SetRedSlope(0.5f));
         HR(e->SetRedYIntercept(0.f));
         HR(e->SetGreenSlope(1.f));
         HR(e->SetGreenYIntercept(0.5f));
         HR(e->SetBlueDisable(TRUE));
         HR(e->SetAlphaDisable(TRUE));
         return Fx(c, v, e);
     }},
    {"fx.table", "Table transfer", "Red inverted (table 1, 0), green and alpha unchanged, blue off.", T_DEVICE3,
     [](Ctx &c, V v) {
         IDCompositionTableTransferEffect *e;
         HR(c.Make(&IDCompositionDevice3::CreateTableTransferEffect, &e));
         const float inverted[2] = {1, 0};
         HR(e->SetRedTable(inverted, 2));
         HR(e->SetGreenDisable(TRUE));
         HR(e->SetBlueDisable(TRUE));
         HR(e->SetAlphaDisable(TRUE));
         return Fx(c, v, e);
     }},
    {"fx.arithmetic", "Arithmetic composite (average)", "The card averaged with itself moved 30 right: half-tones "
     "over x 30-60 and at the right edge.", T_DEVICE3,
     [](Ctx &c, V v) {
         IDCompositionArithmeticCompositeEffect *e;
         IDCompositionAffineTransform2DEffect *shift;
         HR(c.Make(&IDCompositionDevice3::CreateArithmeticCompositeEffect, &e));
         HR(Affine(c, D2D1::Matrix3x2F::Translation(30, 0), &shift));
         HR(e->SetCoefficients(D2D1::Vector4F(0, 0.5f, 0.5f, 0)));
         HR(e->SetInput(1, shift, 0));
         return Fx(c, v, e);
     }},
    {"fx.affine", "Affine transform: rotate 30, nearest", "The card turned 30 about its centre, nearest-neighbour "
     "sampling (stair-stepped edges).", T_DEVICE3,
     [](Ctx &c, V v) {
         IDCompositionAffineTransform2DEffect *e;
         HR(Affine(c, RotationAbout(30, 50, 50), &e));
         HR(e->SetInterpolationMode(D2D1_2DAFFINETRANSFORM_INTERPOLATION_MODE_NEAREST_NEIGHBOR));
         return Fx(c, v, e);
     }},
    {"fx.affinecubic", "Affine transform: scale 0.6, cubic", "The card at 60 in the middle, high-quality cubic.",
     T_DEVICE3,
     [](Ctx &c, V v) {
         IDCompositionAffineTransform2DEffect *e;
         HR(Affine(c, D2D1::Matrix3x2F::Scale(0.6f, 0.6f, D2D1::Point2F(50, 50)), &e));
         HR(e->SetInterpolationMode(D2D1_2DAFFINETRANSFORM_INTERPOLATION_MODE_HIGH_QUALITY_CUBIC));
         HR(e->SetSharpness(0.5f));
         return Fx(c, v, e);
     }},
    {"fx.affinehard", "Affine transform, hard border", "Turned 30 (linear) with border mode HARD: its outline "
     "jagged.", T_DEVICE3,
     [](Ctx &c, V v) {
         IDCompositionAffineTransform2DEffect *e;
         HR(Affine(c, RotationAbout(30, 50, 50), &e));
         HR(e->SetBorderMode(D2D1_BORDER_MODE_HARD));
         return Fx(c, v, e);
     }},
    {"fx.chain", "A chain: saturation, brightness, blur", "Greys, darks lifted, blurred (deviation 2).", T_DEVICE3,
     [](Ctx &c, V v) {
         IDCompositionSaturationEffect *s;
         IDCompositionBrightnessEffect *b;
         IDCompositionGaussianBlurEffect *g;
         HR(c.Make(&IDCompositionDevice3::CreateSaturationEffect, &s));
         HR(c.Make(&IDCompositionDevice3::CreateBrightnessEffect, &b));
         HR(c.Make(&IDCompositionDevice3::CreateGaussianBlurEffect, &g));
         HR(s->SetSaturation(0.f));
         HR(b->SetBlackPoint(D2D1::Vector2F(0, 0.4f)));
         HR(b->SetInput(0, s, 0));
         HR(g->SetStandardDeviation(2.f));
         HR(g->SetInput(0, b, 0));
         return Fx(c, v, g);
     }},
    {"fx.surfaceinput", "A surface as an effect input", "Composite: a blue circle surface over the card (if the API "
     "takes surfaces as inputs).", T_DEVICE3,
     [](Ctx &c, V v) {
         IDCompositionCompositeEffect *e;
         IDCompositionSurface *s;
         HR(c.Make(&IDCompositionDevice3::CreateCompositeEffect, &e));
         HR(c.Surface(60, 60, &s));
         HR(c.Paint(s, {0, 0, 60, 60}, PaintCircle, &Colors::Blue));
         HR(e->SetInput(1, s, 0));
         return Fx(c, v, e);
     }},
    {"fx.children", "An effect on a visual with children", "Hue 180 on a parent: the card and a white-and-black bar "
     "both turned (white stays white).", T_DEVICE3,
     [](Ctx &c, V v) {
         V parent;
         IDCompositionHueRotationEffect *e;
         HR(c.Visual(v, 0.f, 0.f, nullptr, &parent));
         HR(c.CardBox(parent, 30.f, 20.f, 100));
         HR(c.Box(parent, 30.f, 125.f, 50, 20, Colors::White));
         HR(c.Box(parent, 80.f, 125.f, 50, 20, Colors::Orange));
         HR(c.Make(&IDCompositionDevice3::CreateHueRotationEffect, &e));
         HR(e->SetAngle(180.f));
         return parent->SetEffect(e);
     }},
    {"fx.scaled", "An effect under a scale", "Blur 4 on a card scaled 0.5 by its parent: the blur in device pixels "
     "(not scaled).", T_DEVICE3,
     [](Ctx &c, V v) {
         V parent;
         IDCompositionGaussianBlurEffect *e;
         HR(c.Visual(v, 0.f, 0.f, nullptr, &parent));
         HR(parent->SetTransform(D2D1::Matrix3x2F::Scale(0.5f, 0.5f, D2D1::Point2F(80, 80))));
         HR(c.Make(&IDCompositionDevice3::CreateGaussianBlurEffect, &e));
         HR(e->SetStandardDeviation(4.f));
         return Fx(c, parent, e);
     }},
    {"fx.opacity", "An effect under an opacity", "Saturation 0 on the card, its parent at half opacity: faint "
     "greys.", T_DEVICE3,
     [](Ctx &c, V v) {
         V parent;
         IDCompositionEffectGroup *o;
         IDCompositionSaturationEffect *e;
         HR(c.Visual(v, 0.f, 0.f, nullptr, &parent));
         HR(c.Opacity(0.5f, &o));
         HR(parent->SetEffect(o));
         HR(c.Make(&IDCompositionDevice3::CreateSaturationEffect, &e));
         HR(e->SetSaturation(0.f));
         return Fx(c, parent, e);
     }},
};

// ---- blend and composite modes --------------------------------------------------------------------------------------

// The card (input 0, the destination) and a transformed copy of it (input 1, the source). For blends the card toned to
// 0.1-0.9 (pure primaries leave half the modes at the card) and the copy turned 90 about the centre and toned to
// 0.2-0.8; for composites the copy scaled 0.6 and turned 45 (a diamond, transparent around it).
HRESULT TwoInputs(Ctx &c, V canvas, IDCompositionFilterEffect *e, bool blend)
{
    IDCompositionAffineTransform2DEffect *a;
    HRESULT hr = Affine(c, blend ? RotationAbout(90, 50, 50) : Diamond(), &a);
    if (FAILED(hr))
        return hr;
    IDCompositionFilterEffect *source = a;
    if (blend)
    {
        IDCompositionColorMatrixEffect *tone;
        if (FAILED(hr = c.Make(&IDCompositionDevice3::CreateColorMatrixEffect, &tone)))
            return hr;
        D2D1_MATRIX_5X4_F t = Identity54();
        t._11 = t._22 = t._33 = 0.6f;
        t._51 = t._52 = t._53 = 0.2f;
        tone->SetMatrix(t);
        tone->SetInput(0, a, 0);
        source = tone;
        IDCompositionColorMatrixEffect *toneDest;
        if (FAILED(hr = c.Make(&IDCompositionDevice3::CreateColorMatrixEffect, &toneDest)))
            return hr;
        t._11 = t._22 = t._33 = 0.8f;
        t._51 = t._52 = t._53 = 0.1f;
        toneDest->SetMatrix(t);
        if (FAILED(hr = e->SetInput(0, toneDest, 0)))
            return hr;
    }
    if (FAILED(hr = e->SetInput(1, source, 0)))
        return hr;
    return Fx(c, canvas, e);
}

template <int mode>
HRESULT Blend(Ctx &c, V v)
{
    IDCompositionBlendEffect *e;
    HR(c.Make(&IDCompositionDevice3::CreateBlendEffect, &e));
    HR(e->SetMode((D2D1_BLEND_MODE)mode));
    return TwoInputs(c, v, e, true);
}

template <int mode>
HRESULT Composite(Ctx &c, V v)
{
    IDCompositionCompositeEffect *e;
    HR(c.Make(&IDCompositionDevice3::CreateCompositeEffect, &e));
    HR(e->SetMode((D2D1_COMPOSITE_MODE)mode));
    return TwoInputs(c, v, e, false);
}

// Source in with other bounds than the diamond's: the destination input 0 and the source input 1 as affine transforms of
// the card.
HRESULT SourceIn(Ctx &c, V v, D2D1_MATRIX_3X2_F destination, D2D1_MATRIX_3X2_F source)
{
    IDCompositionCompositeEffect *e;
    IDCompositionAffineTransform2DEffect *d, *s;
    HR(c.Make(&IDCompositionDevice3::CreateCompositeEffect, &e));
    HR(e->SetMode(D2D1_COMPOSITE_MODE_SOURCE_IN));
    HR(Affine(c, destination, &d));
    HR(Affine(c, source, &s));
    HR(e->SetInput(0, d, 0));
    HR(e->SetInput(1, s, 0));
    return Fx(c, v, e);
}

template <int k1, int k2, int k3, int k4>
HRESULT Arithmetic(Ctx &c, V v)
{
    IDCompositionArithmeticCompositeEffect *e;
    HR(c.Make(&IDCompositionDevice3::CreateArithmeticCompositeEffect, &e));
    HR(e->SetCoefficients(D2D1::Vector4F(k1 / 2.f, k2 / 2.f, k3 / 2.f, k4 / 2.f)));
    return TwoInputs(c, v, e, false);
}

#define BLEND(m, what) {"blend." #m, "Blend " #m, what, T_DEVICE3, Blend<D2D1_BLEND_MODE_##m>}
const Test c_blend[] = {
    BLEND(MULTIPLY, "Darker where both are dark."),
    BLEND(SCREEN, "Lighter where either is light."),
    BLEND(DARKEN, "The darker of the two per channel."),
    BLEND(LIGHTEN, "The lighter of the two per channel."),
    BLEND(DISSOLVE, "Random pixels of the source (all of it: both opaque)."),
    BLEND(COLOR_BURN, "Dark, saturated burns."),
    BLEND(LINEAR_BURN, "Sum minus 1: dark."),
    BLEND(DARKER_COLOR, "The darker colour by luminance, whole."),
    BLEND(LIGHTER_COLOR, "The lighter colour by luminance, whole."),
    BLEND(COLOR_DODGE, "Bright dodges."),
    BLEND(LINEAR_DODGE, "Sum (add): bright."),
    BLEND(OVERLAY, "Multiply or screen by the destination."),
    BLEND(SOFT_LIGHT, "A soft overlay."),
    BLEND(HARD_LIGHT, "Multiply or screen by the source."),
    BLEND(VIVID_LIGHT, "Burn or dodge by the source."),
    BLEND(LINEAR_LIGHT, "Linear burn or dodge by the source."),
    BLEND(PIN_LIGHT, "Darken or lighten by the source."),
    BLEND(HARD_MIX, "Each channel 0 or 1: primaries."),
    BLEND(DIFFERENCE, "The absolute difference."),
    BLEND(EXCLUSION, "A softer difference."),
    BLEND(HUE, "The source's hue, the destination's saturation and luminosity."),
    BLEND(SATURATION, "The source's saturation."),
    BLEND(COLOR, "The source's hue and saturation."),
    BLEND(LUMINOSITY, "The source's luminosity."),
    BLEND(SUBTRACT, "Destination minus source."),
    BLEND(DIVISION, "Destination over source."),
};

#define COMPOSITE(m, what) {"composite." #m, "Composite " #m, what, T_DEVICE3, Composite<D2D1_COMPOSITE_MODE_##m>}
const Test c_composite[] = {
    COMPOSITE(SOURCE_OVER, "The diamond over the card."),
    COMPOSITE(DESTINATION_OVER, "The card over the diamond: the card only."),
    COMPOSITE(SOURCE_IN, "The diamond where the card is: the diamond only."),
    COMPOSITE(DESTINATION_IN, "The card where the diamond is: a diamond of the card."),
    COMPOSITE(SOURCE_OUT, "The diamond where the card is not: nothing."),
    COMPOSITE(DESTINATION_OUT, "The card where the diamond is not: the card with a diamond hole."),
    COMPOSITE(SOURCE_ATOP, "The diamond over the card, within the card."),
    COMPOSITE(DESTINATION_ATOP, "The card within the diamond, over the diamond: a diamond of the card."),
    COMPOSITE(XOR, "Either but not both: the card with a diamond hole."),
    COMPOSITE(PLUS, "The sum: brighter in the diamond."),
    COMPOSITE(SOURCE_COPY, "The source alone, everywhere: the diamond, nothing around it."),
    COMPOSITE(BOUNDED_SOURCE_COPY, "The source within its bounds: the diamond, the card beyond them."),
    COMPOSITE(MASK_INVERT, "The destination inverted under the source's alpha: an inverted diamond."),
    {"composite.SOURCE_IN.larger", "Composite SOURCE_IN, a larger source", "The card scaled 1.4 where the card is: its "
     "middle, larger, in the card's square.", T_DEVICE3,
     [](Ctx &c, V v) {
         return SourceIn(c, v, D2D1::Matrix3x2F::Identity(), D2D1::Matrix3x2F::Scale(1.4f, 1.4f, D2D1::Point2F(50, 50)));
     }},
    {"composite.SOURCE_IN.explicit", "Composite SOURCE_IN, an explicit destination", "SOURCE_IN with the card as an "
     "identity transform: the diamond only (Windows: nothing, as SOURCE_IN).", T_DEVICE3,
     [](Ctx &c, V v) {
         return SourceIn(c, v, D2D1::Matrix3x2F::Identity(), Diamond());
     }},
    {"composite.SOURCE_IN.swapped", "Composite SOURCE_IN, the diamond as destination", "The card where the diamond is: "
     "a diamond of the card.", T_DEVICE3,
     [](Ctx &c, V v) {
         return SourceIn(c, v, Diamond(), D2D1::Matrix3x2F::Identity());
     }},
    {"arithmetic.multiply", "Arithmetic (1, 0, 0, 0): multiply", "Card times diamond: the product in the diamond.",
     T_DEVICE3, Arithmetic<2, 0, 0, 0>},
    {"arithmetic.add", "Arithmetic (0, 1, 1, 0): add", "Card plus diamond.", T_DEVICE3, Arithmetic<0, 2, 2, 0>},
    {"arithmetic.subtract", "Arithmetic (0, 1, -1, 0): subtract", "Card minus diamond.", T_DEVICE3,
     Arithmetic<0, 2, -2, 0>},
    {"arithmetic.constant", "Arithmetic (0, 0.5, 0, 0.5): constant", "Half the card plus 0.5 everywhere (grey around "
     "it).", T_DEVICE3, Arithmetic<0, 1, 0, 1>},
};
}  // namespace

extern const Page g_pageEffects = {"Filter effects", "IDCompositionDevice3's effects, chains, inputs", c_effects,
                                   sizeof(c_effects) / sizeof(c_effects[0]), 9};
extern const Page g_pageBlend = {"Blend modes", "the card toned 0.1-0.9 under its copy turned 90 and toned 0.2-0.8", c_blend,
                                 sizeof(c_blend) / sizeof(c_blend[0]), 9};
extern const Page g_pageComposite = {"Composite modes", "the card (destination) and a diamond of it (source); "
                                     "expectations are Direct2D's definitions",
                                     c_composite, sizeof(c_composite) / sizeof(c_composite[0]), 8};

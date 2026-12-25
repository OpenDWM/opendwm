// Pages 3 to 6: the visual tree and the visual's modes, 2D transforms, 3D transforms, clips and opacity.

#include "Suite.h"

namespace
{
const Col c_softBlue = {0.1f, 0.3f, 0.9f, 1};

// An empty visual at (x, y) under parent.
HRESULT Group(Ctx &c, IDCompositionVisual *parent, float x, float y, V *pp)
{
    return c.Visual(parent, x, y, nullptr, pp);
}

// The 2D transforms' subject: a grey frame where the card was, and the 80x80 card at (40, 40) over it.
HRESULT Subject(Ctx &c, V canvas, V *card)
{
    IDCompositionSurface *frame;
    HRESULT hr = c.Surface(80, 80, &frame);
    if (FAILED(hr) || FAILED(hr = c.Paint(frame, {0, 0, 80, 80},
                                          [](Ctx &, ID2D1DeviceContext *dc, float w, float h, const void *) {
                                              dc->Clear(D2D1::ColorF(0, 0, 0, 0));
                                              ComPtr<ID2D1SolidColorBrush> b;
                                              dc->CreateSolidColorBrush(D2D1::ColorF(0.35f, 0.35f, 0.35f, 1), &b);
                                              dc->DrawRectangle(D2D1::RectF(0.5f, 0.5f, w - 0.5f, h - 0.5f), b.Get());
                                          })) ||
        FAILED(hr = c.Visual(canvas, 40.f, 40.f, frame)))
        return hr;
    return c.CardBox(canvas, 40.f, 40.f, 80, card);
}

HRESULT Rotate3D(Ctx &c, float degrees, float ax, float ay, float az, float cx, float cy,
                 IDCompositionRotateTransform3D **pp)
{
    HRESULT hr = c.Make(&IDCompositionDevice2::CreateRotateTransform3D, pp);
    if (FAILED(hr))
        return hr;
    (*pp)->SetAngle(degrees);
    (*pp)->SetAxisX(ax);
    (*pp)->SetAxisY(ay);
    (*pp)->SetAxisZ(az);
    (*pp)->SetCenterX(cx);
    return (*pp)->SetCenterY(cy);
}

HRESULT Translate3D(Ctx &c, float x, float y, float z, IDCompositionTranslateTransform3D **pp)
{
    HRESULT hr = c.Make(&IDCompositionDevice2::CreateTranslateTransform3D, pp);
    if (FAILED(hr))
        return hr;
    (*pp)->SetOffsetX(x);
    (*pp)->SetOffsetY(y);
    return (*pp)->SetOffsetZ(z);
}

// A perspective of viewer distance d (row vectors: w = 1 - z / d).
HRESULT Perspective(Ctx &c, float d, IDCompositionMatrixTransform3D **pp)
{
    HRESULT hr = c.Make(&IDCompositionDevice2::CreateMatrixTransform3D, pp);
    if (FAILED(hr))
        return hr;
    D3DMATRIX m = {};
    m._11 = m._22 = m._33 = m._44 = 1.0f;
    m._34 = -1.0f / d;
    return (*pp)->SetMatrix(m);
}

// inner, then a perspective of d (0: none), about (cx, cy): T(-c), inner, P, T(c).
HRESULT About(Ctx &c, IDCompositionTransform3D *inner, float d, float cx, float cy, IDCompositionTransform3D **pp)
{
    IDCompositionTranslateTransform3D *to, *back;
    IDCompositionMatrixTransform3D *p = nullptr;
    HRESULT hr;
    if (FAILED(hr = Translate3D(c, -cx, -cy, 0, &to)) || FAILED(hr = Translate3D(c, cx, cy, 0, &back)) ||
        (d > 0 && FAILED(hr = Perspective(c, d, &p))))
        return hr;
    IDCompositionTransform3D *list[4] = {to, inner, p ? p : (IDCompositionTransform3D *)back, back};
    hr = c.desk->CreateTransform3DGroup(list, p ? 4 : 3, pp);
    if (SUCCEEDED(hr))
        c.Keep(*pp);
    return hr;
}

// The 3D subject: the 100x100 card at (30, 30) under inner (about its centre, with a perspective of d).
HRESULT Card3D(Ctx &c, V canvas, IDCompositionTransform3D *inner, float d, V *pp = nullptr, float opacity = 1.0f)
{
    V card;
    IDCompositionTransform3D *t;
    HRESULT hr;
    if (FAILED(hr = c.CardBox(canvas, 30.f, 30.f, 100, &card)) || FAILED(hr = About(c, inner, d, 50, 50, &t)))
        return hr;
    if (pp)
        *pp = card;
    return c.Effect3D(card, t, opacity);
}

HRESULT RotY(Ctx &c, V canvas, float degrees, float d, V *pp = nullptr)
{
    IDCompositionRotateTransform3D *r;
    HRESULT hr = Rotate3D(c, degrees, 0, 1, 0, 0, 0, &r);
    return FAILED(hr) ? hr : Card3D(c, canvas, r, d, pp);
}

// A 80x80 blue square turned 20 degrees about its centre at (40, 40), under parent.
HRESULT Turned(Ctx &c, IDCompositionVisual *parent, V *pp)
{
    HRESULT hr = c.Box(parent, 40.f, 40.f, 80, 80, c_softBlue, pp);
    return FAILED(hr) ? hr : (*pp)->SetTransform(RotationAbout(20, 40, 40));
}

// Two 60x60 squares meeting at x 80.5 (fractional), y 50.5.
HRESULT Seam(Ctx &c, V canvas, DCOMPOSITION_BORDER_MODE mode)
{
    V a, b;
    HRESULT hr;
    if (FAILED(hr = c.Box(canvas, 20.5f, 50.5f, 60, 60, c_softBlue, &a)) ||
        FAILED(hr = c.Box(canvas, 80.5f, 50.5f, 60, 60, c_softBlue, &b)))
        return hr;
    a->SetBorderMode(mode);
    return b->SetBorderMode(mode);
}

HRESULT OpacityPair(Ctx &c, V canvas, DCOMPOSITION_OPACITY_MODE mode)
{
    V parent;
    IDCompositionEffectGroup *e;
    HRESULT hr;
    if (FAILED(hr = Group(c, canvas, 0, 0, &parent)) || FAILED(hr = c.Opacity(0.5f, &e)) ||
        FAILED(hr = parent->SetEffect(e)) || FAILED(hr = parent->SetOpacityMode(mode)) ||
        FAILED(hr = c.Box(parent, 20.f, 20.f, 80, 80, Colors::Red)))
        return hr;
    return c.Box(parent, 60.f, 60.f, 80, 80, Colors::Blue);
}

HRESULT Interp(Ctx &c, V canvas, DCOMPOSITION_BITMAP_INTERPOLATION_MODE parentMode,
               DCOMPOSITION_BITMAP_INTERPOLATION_MODE childMode)
{
    V parent, box;
    IDCompositionSurface *s;
    HRESULT hr;
    if (FAILED(hr = Group(c, canvas, 32.f, 32.f, &parent)) || FAILED(hr = c.Surface(8, 8, &s)) ||
        FAILED(hr = c.Paint(s, {0, 0, 8, 8}, PaintChecker8)) || FAILED(hr = c.Visual(parent, 0.f, 0.f, s, &box)))
        return hr;
    parent->SetBitmapInterpolationMode(parentMode);
    box->SetBitmapInterpolationMode(childMode);
    return box->SetTransform(D2D1::Matrix3x2F::Scale(12, 12));
}

HRESULT Backface(Ctx &c, V canvas, DCOMPOSITION_BACKFACE_VISIBILITY parentMode,
                 DCOMPOSITION_BACKFACE_VISIBILITY cardMode)
{
    V parent, card;
    HRESULT hr;
    if (FAILED(hr = Group(c, canvas, 0.f, 0.f, &parent)) || FAILED(hr = parent->SetBackFaceVisibility(parentMode)) ||
        FAILED(hr = RotY(c, parent, 150, 0, &card)))
        return hr;
    return card->SetBackFaceVisibility(cardMode);
}

const Test c_tree[] = {
    {"tree.offsets", "Nested offsets", "Red at (10, 10), green at +40, blue at +40 again: a diagonal of 60x60.", 0,
     [](Ctx &c, V v) {
         V a, b;
         HR(c.Box(v, 10.f, 10.f, 60, 60, Colors::Red, &a));
         HR(c.Box(a, 40.f, 40.f, 60, 60, Colors::Green, &b));
         return c.Box(b, 40.f, 40.f, 60, 60, Colors::Blue);
     }},
    {"tree.order", "AddVisual order", "A staircase from the top left: blue, red, yellow, green, each over the last "
     "(added: red; green on top; blue at the bottom; yellow above red).", 0,
     [](Ctx &c, V v) {
         V red, green, blue, yellow;
         HR(c.Box(nullptr, 35.f, 35.f, 60, 60, Colors::Red, &red));
         HR(c.Box(nullptr, 85.f, 85.f, 60, 60, Colors::Green, &green));
         HR(c.Box(nullptr, 10.f, 10.f, 60, 60, Colors::Blue, &blue));
         HR(c.Box(nullptr, 60.f, 60.f, 60, 60, Colors::Yellow, &yellow));
         HR(v->AddVisual(red, FALSE, nullptr));
         HR(v->AddVisual(green, FALSE, nullptr));  // FALSE without a reference: above every sibling
         HR(v->AddVisual(blue, TRUE, nullptr));    // TRUE without a reference: below every sibling
         return v->AddVisual(yellow, TRUE, red);   // TRUE: just above the reference
     }},
    {"tree.remove", "RemoveVisual", "Red at (20, 20) and blue at (80, 80); the green between them removed.", 0,
     [](Ctx &c, V v) {
         V green;
         HR(c.Box(v, 20.f, 20.f, 60, 60, Colors::Red));
         HR(c.Box(v, 50.f, 50.f, 60, 60, Colors::Green, &green));
         HR(c.Box(v, 80.f, 80.f, 60, 60, Colors::Blue));
         return v->RemoveVisual(green);
     }},
    {"tree.removeall", "RemoveAllVisuals", "Cyan only: three children removed, then one added.", 0,
     [](Ctx &c, V v) {
         V parent;
         HR(Group(c, v, 0.f, 0.f, &parent));
         for (int i = 0; i < 3; ++i)
             HR(c.Box(parent, 10.f + 30 * i, 10.f, 40, 140, Colors::Red));
         HR(parent->RemoveAllVisuals());
         return c.Box(parent, 40.f, 40.f, 80, 80, Colors::Cyan);
     }},
    {"tree.move", "A visual moved to another parent", "Magenta 60x60 at (80, 80): taken from the parent at (10, 10) "
     "to the one at (80, 80).", 0,
     [](Ctx &c, V v) {
         V a, b, child;
         HR(Group(c, v, 10.f, 10.f, &a));
         HR(Group(c, v, 80.f, 80.f, &b));
         HR(c.Box(a, 0.f, 0.f, 60, 60, Colors::Magenta, &child));
         HR(a->RemoveVisual(child));
         return b->AddVisual(child, FALSE, nullptr);
     }},
    {"tree.deep", "32 levels deep", "An orange 24x24 square at (128, 128): 32 nested offsets of 4.", 0,
     [](Ctx &c, V v) {
         V parent = v;
         for (int i = 0; i < 32; ++i)
             HR(Group(c, parent, 4.f, 4.f, &parent));
         return c.Box(parent, 0.f, 0.f, 24, 24, Colors::Orange);
     }},
    {"tree.many", "400 visuals", "A 20x20 grid of 7x7 squares in eight colours.", 0,
     [](Ctx &c, V v) {
         IDCompositionSurface *s[8];
         for (int i = 0; i < 8; ++i)
             HR(c.Solid(7, 7, {(i & 1) ? 1.f : 0.f, (i & 2) ? 1.f : 0.f, (i & 4) ? 1.f : 0.5f, 1}, &s[i]));
         for (int i = 0; i < 400; ++i)
             HR(c.Visual(v, 8.f * (i % 20), 8.f * (i / 20), s[(i % 20 + i / 20) % 8]));
         return S_OK;
     }},
    {"tree.transformparent", "SetTransformParent", "A green bar turned 30 degrees; a red bar below it in its turned "
     "space (its transform parent is the green bar).", 0,
     [](Ctx &c, V v) {
         V a, b;
         HR(c.Box(v, 30.f, 40.f, 100, 30, Colors::Green, &a));
         HR(a->SetTransform(RotationAbout(30, 50, 15)));
         HR(c.Box(v, 0.f, 50.f, 100, 30, Colors::Red, &b));
         return b->SetTransformParent(a);
     }},
    {"composite.destinvert", "Composite mode DESTINATION_INVERT",
     "The card, its middle 60x60 inverted: cyan, magenta / yellow, blue.", 0,
     [](Ctx &c, V v) {
         V box;
         HR(c.CardBox(v, 30.f, 30.f, 100));
         HR(c.Box(v, 50.f, 50.f, 60, 60, Colors::White, &box));
         return box->SetCompositeMode(DCOMPOSITION_COMPOSITE_MODE_DESTINATION_INVERT);
     }},
    {"composite.minblend", "Composite mode MIN_BLEND",
     "The card, its middle 60x60 the minimum with (0.5, 0.5, 1): dark red, dark green / blue, olive.", 0,
     [](Ctx &c, V v) {
         V box;
         HR(c.CardBox(v, 30.f, 30.f, 100));
         HR(c.Box(v, 50.f, 50.f, 60, 60, {0.5f, 0.5f, 1, 1}, &box));
         return box->SetCompositeMode(DCOMPOSITION_COMPOSITE_MODE_MIN_BLEND);
     }},
    {"composite.inherit", "Composite mode inherited", "As DESTINATION_INVERT: set on a parent, the white square's "
     "mode INHERIT.", 0,
     [](Ctx &c, V v) {
         V parent, box;
         HR(c.CardBox(v, 30.f, 30.f, 100));
         HR(Group(c, v, 0.f, 0.f, &parent));
         HR(parent->SetCompositeMode(DCOMPOSITION_COMPOSITE_MODE_DESTINATION_INVERT));
         HR(c.Box(parent, 50.f, 50.f, 60, 60, Colors::White, &box));
         return box->SetCompositeMode(DCOMPOSITION_COMPOSITE_MODE_INHERIT);
     }},
    {"interp.nearest", "Interpolation NEAREST_NEIGHBOR", "1-pixel checks scaled 12x: sharp 12-pixel checks.", 0,
     [](Ctx &c, V v) {
         return Interp(c, v, DCOMPOSITION_BITMAP_INTERPOLATION_MODE_INHERIT,
                       DCOMPOSITION_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR);
     }},
    {"interp.linear", "Interpolation LINEAR", "1-pixel checks scaled 12x: blurred into soft grey checks.", 0,
     [](Ctx &c, V v) {
         return Interp(c, v, DCOMPOSITION_BITMAP_INTERPOLATION_MODE_INHERIT,
                       DCOMPOSITION_BITMAP_INTERPOLATION_MODE_LINEAR);
     }},
    {"interp.inherit", "Interpolation inherited", "Sharp checks: NEAREST_NEIGHBOR set on the parent, the child "
     "INHERIT.", 0,
     [](Ctx &c, V v) {
         return Interp(c, v, DCOMPOSITION_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR,
                       DCOMPOSITION_BITMAP_INTERPOLATION_MODE_INHERIT);
     }},
    {"border.soft", "Border mode SOFT", "A blue square turned 20 degrees: smooth (antialiased) edges.", 0,
     [](Ctx &c, V v) {
         V box;
         HR(Turned(c, v, &box));
         return box->SetBorderMode(DCOMPOSITION_BORDER_MODE_SOFT);
     }},
    {"border.hard", "Border mode HARD", "A blue square turned 20 degrees: jagged (aliased) edges.", 0,
     [](Ctx &c, V v) {
         V box;
         HR(Turned(c, v, &box));
         return box->SetBorderMode(DCOMPOSITION_BORDER_MODE_HARD);
     }},
    {"border.inherit", "Border mode inherited", "Jagged edges: HARD set on the parent, the square INHERIT.", 0,
     [](Ctx &c, V v) {
         V parent, box;
         HR(Group(c, v, 0.f, 0.f, &parent));
         HR(parent->SetBorderMode(DCOMPOSITION_BORDER_MODE_HARD));
         HR(Turned(c, parent, &box));
         return box->SetBorderMode(DCOMPOSITION_BORDER_MODE_INHERIT);
     }},
    {"border.default", "Border mode never set", "The square with no border mode anywhere: whatever the system's "
     "default is (the documentation: soft).", 0,
     [](Ctx &c, V v) {
         V box;
         return Turned(c, v, &box);
     }},
    {"border.seamsoft", "Two squares meeting at x 80.5, SOFT", "Soft edges: a faint seam may show where they meet.",
     0, [](Ctx &c, V v) { return Seam(c, v, DCOMPOSITION_BORDER_MODE_SOFT); }},
    {"border.seamhard", "Two squares meeting at x 80.5, HARD", "Hard edges: no seam, one blue 120x60 block.", 0,
     [](Ctx &c, V v) { return Seam(c, v, DCOMPOSITION_BORDER_MODE_HARD); }},
    {"opacity.layer", "Opacity mode LAYER (0.5)", "Red and blue at half opacity as one layer: where they overlap, "
     "half blue only.", 0, [](Ctx &c, V v) { return OpacityPair(c, v, DCOMPOSITION_OPACITY_MODE_LAYER); }},
    {"opacity.multiply", "Opacity mode MULTIPLY (0.5)", "Red and blue each at half opacity: where they overlap, blue "
     "over red (purple).", 0, [](Ctx &c, V v) { return OpacityPair(c, v, DCOMPOSITION_OPACITY_MODE_MULTIPLY); }},
    {"backface.visible", "Backface VISIBLE", "The card turned 150 degrees about y: its back, mirrored and narrowed.",
     0,
     [](Ctx &c, V v) {
         return Backface(c, v, DCOMPOSITION_BACKFACE_VISIBILITY_INHERIT, DCOMPOSITION_BACKFACE_VISIBILITY_VISIBLE);
     }},
    {"backface.hidden", "Backface HIDDEN", "Nothing: the card turned away, its back hidden.", 0,
     [](Ctx &c, V v) {
         return Backface(c, v, DCOMPOSITION_BACKFACE_VISIBILITY_INHERIT, DCOMPOSITION_BACKFACE_VISIBILITY_HIDDEN);
     }},
    {"backface.inherit", "Backface inherited", "Nothing: HIDDEN set on the parent, the turned card INHERIT.", 0,
     [](Ctx &c, V v) {
         return Backface(c, v, DCOMPOSITION_BACKFACE_VISIBILITY_HIDDEN, DCOMPOSITION_BACKFACE_VISIBILITY_INHERIT);
     }},
    {"visual3", "IDCompositionVisual3",
     "10240: no Visual3 for Win32 clients (note), the square opaque; later builds: at half opacity.", 0,
     [](Ctx &c, V v) {
         V box;
         HR(c.Box(v, 40.f, 40.f, 80, 80, Colors::Purple, &box));
         ComPtr<IDCompositionVisual3> v3;
         HRESULT hr = box->QueryInterface(__uuidof(IDCompositionVisual3), (void **)v3.GetAddressOf());
         if (FAILED(hr))
         {
             c.Note("QueryInterface(IDCompositionVisual3): %s", HrName(hr));
             return S_OK;
         }
         c.Note("IDCompositionVisual3 present");
         return v3->SetOpacity(0.5f);
     }},
};

// ---- 2D transforms ------------------------------------------------------------------------------------------------

const Test c_transforms[] = {
    {"t2d.translate", "TranslateTransform (25, -15)", "The card moved right 25, up 15 from the grey frame.", 0,
     [](Ctx &c, V v) {
         V card;
         IDCompositionTranslateTransform *t;
         HR(Subject(c, v, &card));
         HR(c.Make(&IDCompositionDevice2::CreateTranslateTransform, &t));
         t->SetOffsetX(25.f);
         t->SetOffsetY(-15.f);
         return card->SetTransform(t);
     }},
    {"t2d.scale", "ScaleTransform 0.5 about the centre", "A 40x40 card in the middle of the frame.", 0,
     [](Ctx &c, V v) {
         V card;
         IDCompositionScaleTransform *t;
         HR(Subject(c, v, &card));
         HR(c.Make(&IDCompositionDevice2::CreateScaleTransform, &t));
         t->SetScaleX(0.5f);
         t->SetScaleY(0.5f);
         t->SetCenterX(40.f);
         t->SetCenterY(40.f);
         return card->SetTransform(t);
     }},
    {"t2d.mirror", "ScaleTransform (-1, 1) about the centre", "The card mirrored: green, red / yellow, blue.", 0,
     [](Ctx &c, V v) {
         V card;
         IDCompositionScaleTransform *t;
         HR(Subject(c, v, &card));
         HR(c.Make(&IDCompositionDevice2::CreateScaleTransform, &t));
         t->SetScaleX(-1.f);
         t->SetCenterX(40.f);
         return card->SetTransform(t);
     }},
    {"t2d.scalexy", "ScaleTransform (1.5, 0.75) about the corner", "A 120x60 card from the frame's top left.", 0,
     [](Ctx &c, V v) {
         V card;
         IDCompositionScaleTransform *t;
         HR(Subject(c, v, &card));
         HR(c.Make(&IDCompositionDevice2::CreateScaleTransform, &t));
         t->SetScaleX(1.5f);
         t->SetScaleY(0.75f);
         return card->SetTransform(t);
     }},
    {"t2d.rotate30", "RotateTransform 30 about the centre", "The card turned 30 degrees clockwise.", 0,
     [](Ctx &c, V v) {
         V card;
         IDCompositionRotateTransform *t;
         HR(Subject(c, v, &card));
         HR(c.RotateAbout(30, 40, 40, &t));
         return card->SetTransform(t);
     }},
    {"t2d.rotate90", "RotateTransform 90 about the centre", "Turned a quarter: blue, red / yellow, green; edges "
     "exact.", 0,
     [](Ctx &c, V v) {
         V card;
         IDCompositionRotateTransform *t;
         HR(Subject(c, v, &card));
         HR(c.RotateAbout(90, 40, 40, &t));
         return card->SetTransform(t);
     }},
    {"t2d.rotate180", "RotateTransform 180 about the centre", "Upside down: yellow, blue / green, red.", 0,
     [](Ctx &c, V v) {
         V card;
         IDCompositionRotateTransform *t;
         HR(Subject(c, v, &card));
         HR(c.RotateAbout(180, 40, 40, &t));
         return card->SetTransform(t);
     }},
    {"t2d.rotatecorner", "RotateTransform -30 about the corner", "Turned 30 degrees counter-clockwise about the "
     "frame's top left.", 0,
     [](Ctx &c, V v) {
         V card;
         IDCompositionRotateTransform *t;
         HR(Subject(c, v, &card));
         HR(c.RotateAbout(-30, 0, 0, &t));
         return card->SetTransform(t);
     }},
    {"t2d.skewx", "SkewTransform x 30", "Leaning right: the bottom edge shifted by 46 (80 tan 30).", 0,
     [](Ctx &c, V v) {
         V card;
         IDCompositionSkewTransform *t;
         HR(Subject(c, v, &card));
         HR(c.Make(&IDCompositionDevice2::CreateSkewTransform, &t));
         t->SetAngleX(30.f);
         return card->SetTransform(t);
     }},
    {"t2d.skewy", "SkewTransform y 20", "The right edge lowered by 29 (80 tan 20).", 0,
     [](Ctx &c, V v) {
         V card;
         IDCompositionSkewTransform *t;
         HR(Subject(c, v, &card));
         HR(c.Make(&IDCompositionDevice2::CreateSkewTransform, &t));
         t->SetAngleY(20.f);
         return card->SetTransform(t);
     }},
    {"t2d.skewcentre", "SkewTransform (20, 20) about the centre", "A rhombus centred on the frame.", 0,
     [](Ctx &c, V v) {
         V card;
         IDCompositionSkewTransform *t;
         HR(Subject(c, v, &card));
         HR(c.Make(&IDCompositionDevice2::CreateSkewTransform, &t));
         t->SetAngleX(20.f);
         t->SetAngleY(20.f);
         t->SetCenterX(40.f);
         t->SetCenterY(40.f);
         return card->SetTransform(t);
     }},
    {"t2d.matrix", "MatrixTransform", "(0.8, 0.3, -0.3, 0.8, 10, 0): turned about 20 degrees, shrunk a little, moved "
     "right 10.", 0,
     [](Ctx &c, V v) {
         V card;
         IDCompositionMatrixTransform *t;
         HR(Subject(c, v, &card));
         HR(c.Make(&IDCompositionDevice2::CreateMatrixTransform, &t));
         HR(t->SetMatrix(D2D1::Matrix3x2F(0.8f, 0.3f, -0.3f, 0.8f, 10, 0)));
         return card->SetTransform(t);
     }},
    {"t2d.element", "MatrixTransform::SetMatrixElement", "m11 set to 0.5: the card 40 wide, at the frame's left.",
     0,
     [](Ctx &c, V v) {
         V card;
         IDCompositionMatrixTransform *t;
         HR(Subject(c, v, &card));
         HR(c.Make(&IDCompositionDevice2::CreateMatrixTransform, &t));
         HR(t->SetMatrix(D2D1::Matrix3x2F::Identity()));
         HR(t->SetMatrixElement(0, 0, 0.5f));
         return card->SetTransform(t);
     }},
    {"t2d.group", "Transform group: scale, rotate, translate", "Scaled 0.5 and turned 45 about the centre, then "
     "moved right 30: a small diamond right of centre.", 0,
     [](Ctx &c, V v) {
         V card;
         IDCompositionScaleTransform *s;
         IDCompositionRotateTransform *r;
         IDCompositionTranslateTransform *t;
         HR(Subject(c, v, &card));
         HR(c.Make(&IDCompositionDevice2::CreateScaleTransform, &s));
         s->SetScaleX(0.5f), s->SetScaleY(0.5f), s->SetCenterX(40.f), s->SetCenterY(40.f);
         HR(c.RotateAbout(45, 40, 40, &r));
         HR(c.Make(&IDCompositionDevice2::CreateTranslateTransform, &t));
         t->SetOffsetX(30.f);
         IDCompositionTransform *list[3] = {s, r, t}, *group;
         HR(c.desk->CreateTransformGroup(list, 3, &group));
         c.Keep(group);
         return card->SetTransform(group);
     }},
    {"t2d.grouporder", "Transform group: translate, rotate, scale", "Moved right 30, then turned 45 and scaled 0.5 "
     "about the frame's centre: the diamond nearer the centre, lower.", 0,
     [](Ctx &c, V v) {
         V card;
         IDCompositionScaleTransform *s;
         IDCompositionRotateTransform *r;
         IDCompositionTranslateTransform *t;
         HR(Subject(c, v, &card));
         HR(c.Make(&IDCompositionDevice2::CreateScaleTransform, &s));
         s->SetScaleX(0.5f), s->SetScaleY(0.5f), s->SetCenterX(40.f), s->SetCenterY(40.f);
         HR(c.RotateAbout(45, 40, 40, &r));
         HR(c.Make(&IDCompositionDevice2::CreateTranslateTransform, &t));
         t->SetOffsetX(30.f);
         IDCompositionTransform *list[3] = {t, r, s}, *group;
         HR(c.desk->CreateTransformGroup(list, 3, &group));
         c.Keep(group);
         return card->SetTransform(group);
     }},
    {"t2d.static", "SetTransform(D2D_MATRIX_3X2_F)", "A static matrix: turned 15 degrees about the centre.", 0,
     [](Ctx &c, V v) {
         V card;
         HR(Subject(c, v, &card));
         return card->SetTransform(RotationAbout(15, 40, 40));
     }},
    {"t2d.nested", "Nested rotations", "Turned 20 about its centre inside a parent turned 20 about the same point: 40 "
     "in all.", 0,
     [](Ctx &c, V v) {
         V parent, card;
         HR(Group(c, v, 0.f, 0.f, &parent));
         HR(parent->SetTransform(RotationAbout(20, 80, 80)));
         HR(Subject(c, parent, &card));
         return card->SetTransform(RotationAbout(20, 40, 40));
     }},
    {"t2d.offsetorder", "Offset and transform", "Scale 0.5 with the offset (40, 40): a 40x40 card at the frame's top "
     "left (the offset is applied after the transform).", 0,
     [](Ctx &c, V v) {
         V card;
         HR(Subject(c, v, &card));
         return card->SetTransform(D2D1::Matrix3x2F::Scale(0.5f, 0.5f));
     }},
    {"t2d.parent", "A transform on a parent", "Parent scaled 0.5: its cards at (0, 0) and (160, 160) become 40x40 at "
     "(0, 0) and (80, 80).", 0,
     [](Ctx &c, V v) {
         V parent;
         HR(Group(c, v, 0.f, 0.f, &parent));
         HR(parent->SetTransform(D2D1::Matrix3x2F::Scale(0.5f, 0.5f)));
         HR(c.CardBox(parent, 0.f, 0.f, 80));
         return c.CardBox(parent, 160.f, 160.f, 80);
     }},
    {"t2d.subpixel", "Translate by (0.5, 0.5)", "Moved half a pixel: its edges half-covered pixels (soft).", 0,
     [](Ctx &c, V v) {
         V card;
         HR(Subject(c, v, &card));
         return card->SetTransform(D2D1::Matrix3x2F::Translation(0.5f, 0.5f));
     }},
    {"t2d.zero", "Scale 0", "Nothing but the frame: the card scaled to nothing.", 0,
     [](Ctx &c, V v) {
         V card;
         HR(Subject(c, v, &card));
         return card->SetTransform(D2D1::Matrix3x2F::Scale(0, 0));
     }},
    {"t2d.clip", "Rotation with a clip", "Only the card's top half (its clip, in its own space), turned 30.", 0,
     [](Ctx &c, V v) {
         V card;
         HR(Subject(c, v, &card));
         HR(card->SetClip(D2D1::RectF(0, 0, 80, 40)));
         return card->SetTransform(RotationAbout(30, 40, 40));
     }},
    {"t2d.big", "Scale 4 about the centre", "The card's middle filling the canvas: four colours meeting at its centre "
     "(it reaches beyond the cell).", 0,
     [](Ctx &c, V v) {
         V card;
         HR(Subject(c, v, &card));
         HR(v->SetClip(D2D1::RectF(0, 0, 160, 160)));
         return card->SetTransform(D2D1::Matrix3x2F::Scale(4, 4, D2D1::Point2F(40, 40)));
     }},
    {"t2d.animated", "Animated rotation", "Still: turned 45 about its centre, at rest after 1.5 s (live: swings 0-45).",
     T_DYNAMIC_LIVE,
     [](Ctx &c, V v) {
         V card;
         IDCompositionRotateTransform *t;
         IDCompositionAnimation *a;
         HR(Subject(c, v, &card));
         HR(c.RotateAbout(0, 40, 40, &t));
         HR(c.Anim(0, 45, 1.5, &a));
         HR(t->SetAngle(a));
         return card->SetTransform(t);
     }},
};

// ---- 3D transforms ------------------------------------------------------------------------------------------------

const Test c_transforms3D[] = {
    {"t3d.roty", "RotateTransform3D y 60", "No perspective: the card narrowed to 50 wide about its centre.", 0,
     [](Ctx &c, V v) { return RotY(c, v, 60, 0); }},
    {"t3d.rotx", "RotateTransform3D x 60", "No perspective: the card flattened to 50 high about its centre.", 0,
     [](Ctx &c, V v) {
         IDCompositionRotateTransform3D *r;
         HR(Rotate3D(c, 60, 1, 0, 0, 0, 0, &r));
         return Card3D(c, v, r, 0);
     }},
    {"t3d.rotz", "RotateTransform3D z 30", "As the 2D rotation: turned 30 degrees about its centre.", 0,
     [](Ctx &c, V v) {
         IDCompositionRotateTransform3D *r;
         HR(Rotate3D(c, 30, 0, 0, 1, 0, 0, &r));
         return Card3D(c, v, r, 0);
     }},
    {"t3d.axis", "RotateTransform3D about (1, 1, 0), 60", "Folded along its diagonal: a narrowed, turned card.", 0,
     [](Ctx &c, V v) {
         IDCompositionRotateTransform3D *r;
         HR(Rotate3D(c, 60, 1, 1, 0, 0, 0, &r));
         return Card3D(c, v, r, 0);
     }},
    {"t3d.persp_y", "y 45 with perspective (d 300)", "A trapezoid: one side taller than the other.", 0,
     [](Ctx &c, V v) { return RotY(c, v, 45, 300); }},
    {"t3d.persp_x", "x 45 with perspective (d 300)", "A trapezoid: one edge wider than the other.", 0,
     [](Ctx &c, V v) {
         IDCompositionRotateTransform3D *r;
         HR(Rotate3D(c, 45, 1, 0, 0, 0, 0, &r));
         return Card3D(c, v, r, 300);
     }},
    {"t3d.away", "z -100 with perspective (d 300)", "Smaller (75x75), centred: moved away from the viewer.", 0,
     [](Ctx &c, V v) {
         IDCompositionTranslateTransform3D *t;
         HR(Translate3D(c, 0, 0, -100, &t));
         return Card3D(c, v, t, 300);
     }},
    {"t3d.near", "z +60 with perspective (d 300)", "Larger (125x125), centred: moved towards the viewer.", 0,
     [](Ctx &c, V v) {
         IDCompositionTranslateTransform3D *t;
         HR(Translate3D(c, 0, 0, 60, &t));
         return Card3D(c, v, t, 300);
     }},
    {"t3d.scale", "ScaleTransform3D (0.5, 0.75, 1) about the centre", "A 50x75 card in the middle.", 0,
     [](Ctx &c, V v) {
         IDCompositionScaleTransform3D *s;
         HR(c.Make(&IDCompositionDevice2::CreateScaleTransform3D, &s));
         s->SetScaleX(0.5f);
         s->SetScaleY(0.75f);
         return Card3D(c, v, s, 0);
     }},
    {"t3d.matrix", "MatrixTransform3D (a shear)", "Leaning right: x += 0.4 y.", 0,
     [](Ctx &c, V v) {
         IDCompositionMatrixTransform3D *m;
         HR(c.Make(&IDCompositionDevice2::CreateMatrixTransform3D, &m));
         D3DMATRIX d = {};
         d._11 = d._22 = d._33 = d._44 = 1;
         d._21 = 0.4f;
         HR(m->SetMatrix(d));
         return Card3D(c, v, m, 0);
     }},
    {"t3d.element", "MatrixTransform3D::SetMatrixElement", "_11 = 0.5: the card 50 wide about its centre.", 0,
     [](Ctx &c, V v) {
         IDCompositionMatrixTransform3D *m;
         HR(c.Make(&IDCompositionDevice2::CreateMatrixTransform3D, &m));
         D3DMATRIX d = {};
         d._11 = d._22 = d._33 = d._44 = 1;
         HR(m->SetMatrix(d));
         HR(m->SetMatrixElement(0, 0, 0.5f));
         return Card3D(c, v, m, 0);
     }},
    {"t3d.group", "Transform3D group order", "z 30 then moved right 30: turned, right of centre.", 0,
     [](Ctx &c, V v) {
         IDCompositionRotateTransform3D *r;
         IDCompositionTranslateTransform3D *t;
         HR(Rotate3D(c, 30, 0, 0, 1, 0, 0, &r));
         HR(Translate3D(c, 30, 0, 0, &t));
         IDCompositionTransform3D *list[2] = {r, t}, *g;
         HR(c.desk->CreateTransform3DGroup(list, 2, &g));
         c.Keep(g);
         return Card3D(c, v, g, 0);
     }},
    {"t3d.2dinto3d", "A 2D transform in a 3D group", "A 2D rotation of 30 used as a Transform3D: turned 30.", 0,
     [](Ctx &c, V v) {
         IDCompositionRotateTransform *r;
         HR(c.RotateAbout(30, 0, 0, &r));
         return Card3D(c, v, r, 0);
     }},
    {"t3d.nested", "Nested 3D (each level flattened)", "Parent y 40 with perspective, card y 40 again: narrower than "
     "either, trapezoid.", 0,
     [](Ctx &c, V v) {
         V parent;
         IDCompositionRotateTransform3D *r;
         IDCompositionTransform3D *t;
         HR(Group(c, v, 0.f, 0.f, &parent));
         HR(Rotate3D(c, 40, 0, 1, 0, 0, 0, &r));
         HR(About(c, r, 300, 80, 80, &t));
         HR(c.Effect3D(parent, t));
         return RotY(c, parent, 40, 0);
     }},
    {"t3d.opacity", "3D and opacity in one effect group", "y 45 with perspective, at half opacity.", 0,
     [](Ctx &c, V v) {
         IDCompositionRotateTransform3D *r;
         HR(Rotate3D(c, 45, 0, 1, 0, 0, 0, &r));
         return Card3D(c, v, r, 300, nullptr, 0.5f);
     }},
    {"t3d.back", "y 135 with perspective", "The card's back (mirrored), a trapezoid.", 0,
     [](Ctx &c, V v) { return RotY(c, v, 135, 300); }},
    {"t3d.children", "3D on a parent with children", "Parent y 50 about the canvas centre: card and orange bar "
     "narrowed together.", 0,
     [](Ctx &c, V v) {
         V parent;
         IDCompositionRotateTransform3D *r;
         IDCompositionTransform3D *t;
         HR(Group(c, v, 0.f, 0.f, &parent));
         HR(c.CardBox(parent, 30.f, 30.f, 100));
         HR(c.Box(parent, 30.f, 135.f, 100, 15, Colors::Orange));
         HR(Rotate3D(c, 50, 0, 1, 0, 0, 0, &r));
         HR(About(c, r, 0, 80, 80, &t));
         return c.Effect3D(parent, t);
     }},
    {"t3d.clip", "Clip and 3D on one visual", "The card's top half (clip 0, 0, 100, 50) turned y 45 with "
     "perspective.", 0,
     [](Ctx &c, V v) {
         V card;
         HR(RotY(c, v, 45, 300, &card));
         return card->SetClip(D2D1::RectF(0, 0, 100, 50));
     }},
    {"t3d.swapchain", "3D on a swap chain", "An azure square, y 45 with perspective: a trapezoid.", 0,
     [](Ctx &c, V v) {
         IDXGISwapChain1 *sc;
         V box;
         IDCompositionRotateTransform3D *r;
         IDCompositionTransform3D *t;
         HR(SwapChain(c, 100, 100, DXGI_ALPHA_MODE_PREMULTIPLIED, Colors::Azure, &sc));
         HR(c.Visual(v, 30.f, 30.f, sc, &box));
         HR(Rotate3D(c, 45, 0, 1, 0, 0, 0, &r));
         HR(About(c, r, 300, 50, 50, &t));
         return c.Effect3D(box, t);
     }},
    {"t3d.with2d", "A 2D transform and a 3D effect", "SetTransform(scale 0.6 about the centre) and y 45: smaller and "
     "narrowed.", 0,
     [](Ctx &c, V v) {
         V card;
         HR(RotY(c, v, 45, 0, &card));
         return card->SetTransform(D2D1::Matrix3x2F::Scale(0.6f, 0.6f, D2D1::Point2F(50, 50)));
     }},
    {"t3d.steep", "y 75 with a strong perspective (d 120)", "A steep trapezoid, its near side tall.", 0,
     [](Ctx &c, V v) { return RotY(c, v, 75, 120); }},
    {"t3d.animated", "Animated RotateTransform3D", "Still: y 30 at rest after 1.5 s (live: swings 0-60).",
     T_DYNAMIC_LIVE,
     [](Ctx &c, V v) {
         IDCompositionRotateTransform3D *r;
         IDCompositionAnimation *a;
         HR(Rotate3D(c, 0, 0, 1, 0, 0, 0, &r));
         HR(c.Anim(0, c.still ? 30.f : 60.f, 1.5, &a));
         HR(r->SetAngle(a));
         return Card3D(c, v, r, 300);
     }},
};

// ---- clips and opacity -------------------------------------------------------------------------------------------

HRESULT Clip(Ctx &c, float l, float t, float r, float b, IDCompositionRectangleClip **pp)
{
    HRESULT hr = c.Make(&IDCompositionDevice2::CreateRectangleClip, pp);
    if (FAILED(hr))
        return hr;
    (*pp)->SetLeft(l);
    (*pp)->SetTop(t);
    (*pp)->SetRight(r);
    return (*pp)->SetBottom(b);
}

HRESULT Radii(IDCompositionRectangleClip *clip, float tlx, float tly, float trx, float try_, float brx, float bry,
              float blx, float bly)
{
    clip->SetTopLeftRadiusX(tlx);
    clip->SetTopLeftRadiusY(tly);
    clip->SetTopRightRadiusX(trx);
    clip->SetTopRightRadiusY(try_);
    clip->SetBottomRightRadiusX(brx);
    clip->SetBottomRightRadiusY(bry);
    clip->SetBottomLeftRadiusX(blx);
    return clip->SetBottomLeftRadiusY(bly);
}

// The card at (30, 30) clipped by clip (in its space).
HRESULT ClippedCard(Ctx &c, V canvas, IDCompositionClip *clip, V *pp = nullptr)
{
    V card;
    HRESULT hr = c.CardBox(canvas, 30.f, 30.f, 100, &card);
    if (pp)
        *pp = card;
    return FAILED(hr) ? hr : card->SetClip(clip);
}

const Test c_clips[] = {
    {"clip.static", "SetClip(D2D_RECT_F)", "The card's left half (0, 0, 50, 100).", 0,
     [](Ctx &c, V v) {
         V card;
         HR(c.CardBox(v, 30.f, 30.f, 100, &card));
         return card->SetClip(D2D1::RectF(0, 0, 50, 100));
     }},
    {"clip.object", "RectangleClip", "Inset by 20: a 60x60 middle of the card.", 0,
     [](Ctx &c, V v) {
         IDCompositionRectangleClip *clip;
         HR(Clip(c, 20, 20, 80, 80, &clip));
         return ClippedCard(c, v, clip);
     }},
    {"clip.round", "Rounded corners, radius 20", "The card with four round corners of 20.", 0,
     [](Ctx &c, V v) {
         IDCompositionRectangleClip *clip;
         HR(Clip(c, 0, 0, 100, 100, &clip));
         HR(Radii(clip, 20, 20, 20, 20, 20, 20, 20, 20));
         return ClippedCard(c, v, clip);
     }},
    {"clip.ellipse", "Corner radii 50: an ellipse", "A circle of 100: the card's colours inside it.", 0,
     [](Ctx &c, V v) {
         IDCompositionRectangleClip *clip;
         HR(Clip(c, 0, 0, 100, 100, &clip));
         HR(Radii(clip, 50, 50, 50, 50, 50, 50, 50, 50));
         return ClippedCard(c, v, clip);
     }},
    {"clip.elliptic", "Elliptic corners (40 x 20)", "Corners 40 wide, 20 high.", 0,
     [](Ctx &c, V v) {
         IDCompositionRectangleClip *clip;
         HR(Clip(c, 0, 0, 100, 100, &clip));
         HR(Radii(clip, 40, 20, 40, 20, 40, 20, 40, 20));
         return ClippedCard(c, v, clip);
     }},
    {"clip.onecorner", "One rounded corner", "Top left round (50), the others square.", 0,
     [](Ctx &c, V v) {
         IDCompositionRectangleClip *clip;
         HR(Clip(c, 0, 0, 100, 100, &clip));
         HR(Radii(clip, 50, 50, 0, 0, 0, 0, 0, 0));
         return ClippedCard(c, v, clip);
     }},
    {"clip.mixed", "Four different corners", "Radii 10, 25, 40, 0 clockwise from the top left.", 0,
     [](Ctx &c, V v) {
         IDCompositionRectangleClip *clip;
         HR(Clip(c, 0, 0, 100, 100, &clip));
         HR(Radii(clip, 10, 10, 25, 25, 40, 40, 0, 0));
         return ClippedCard(c, v, clip);
     }},
    {"clip.larger", "A clip larger than the content", "The whole card: the clip (-20, -20, 120, 120) cuts nothing.",
     0,
     [](Ctx &c, V v) {
         IDCompositionRectangleClip *clip;
         HR(Clip(c, -20, -20, 120, 120, &clip));
         return ClippedCard(c, v, clip);
     }},
    {"clip.empty", "An empty clip (right < left)", "Nothing: the clip (60, 0, 40, 100) is empty.", 0,
     [](Ctx &c, V v) {
         IDCompositionRectangleClip *clip;
         HR(Clip(c, 60, 0, 40, 100, &clip));
         return ClippedCard(c, v, clip);
     }},
    {"clip.rotated", "A clip under a rotation", "The card's middle 60x60, turned 30 with the card.", 0,
     [](Ctx &c, V v) {
         V card;
         IDCompositionRectangleClip *clip;
         HR(Clip(c, 20, 20, 80, 80, &clip));
         HR(ClippedCard(c, v, clip, &card));
         return card->SetTransform(RotationAbout(30, 50, 50));
     }},
    {"clip.parent", "A parent's clip on its children", "The parent clipped to (20, 20, 140, 140): a card moved to (60, "
     "60) loses its right and bottom parts.", 0,
     [](Ctx &c, V v) {
         V parent;
         HR(Group(c, v, 0.f, 0.f, &parent));
         HR(parent->SetClip(D2D1::RectF(20, 20, 140, 140)));
         return c.CardBox(parent, 60.f, 60.f, 100);
     }},
    {"clip.nested", "Nested clips", "Parent clip (0, 0, 100, 160) and card clip (40, 0, 100, 100): x 70-130 of the "
     "card shown, top to bottom.", 0,
     [](Ctx &c, V v) {
         V parent, card;
         HR(Group(c, v, 0.f, 0.f, &parent));
         HR(parent->SetClip(D2D1::RectF(0, 0, 100, 160)));
         HR(c.CardBox(parent, 30.f, 30.f, 100, &card));
         return card->SetClip(D2D1::RectF(40, 0, 100, 100));
     }},
    {"clip.subpixel", "A clip at fractional edges", "Clip (20.5, 20.5, 79.5, 79.5): soft edges on the 59x59 middle.",
     0,
     [](Ctx &c, V v) {
         IDCompositionRectangleClip *clip;
         HR(Clip(c, 20.5f, 20.5f, 79.5f, 79.5f, &clip));
         return ClippedCard(c, v, clip);
     }},
    {"clip.3d", "A clip on a 3D-transformed visual", "The card's left half, y 45 with perspective: a narrow "
     "trapezoid.", 0,
     [](Ctx &c, V v) {
         V card;
         HR(RotY(c, v, 45, 300, &card));
         return card->SetClip(D2D1::RectF(0, 0, 50, 100));
     }},
    {"clip.swapchain", "A rounded clip on a swap chain", "An azure square with round corners of 30.", 0,
     [](Ctx &c, V v) {
         IDXGISwapChain1 *sc;
         V box;
         IDCompositionRectangleClip *clip;
         HR(SwapChain(c, 100, 100, DXGI_ALPHA_MODE_PREMULTIPLIED, Colors::Azure, &sc));
         HR(c.Visual(v, 30.f, 30.f, sc, &box));
         HR(Clip(c, 0, 0, 100, 100, &clip));
         HR(Radii(clip, 30, 30, 30, 30, 30, 30, 30, 30));
         return box->SetClip(clip);
     }},
    {"opacity.half", "Effect group opacity 0.5", "The card at half opacity over the checks.", 0,
     [](Ctx &c, V v) {
         V card;
         IDCompositionEffectGroup *e;
         HR(c.CardBox(v, 30.f, 30.f, 100, &card));
         HR(c.Opacity(0.5f, &e));
         return card->SetEffect(e);
     }},
    {"opacity.zero", "Opacity 0", "Nothing.", 0,
     [](Ctx &c, V v) {
         V card;
         IDCompositionEffectGroup *e;
         HR(c.CardBox(v, 30.f, 30.f, 100, &card));
         HR(c.Opacity(0.0f, &e));
         return card->SetEffect(e);
     }},
    {"opacity.nested", "Nested opacity 0.5 x 0.5", "The card at a quarter opacity: faint.", 0,
     [](Ctx &c, V v) {
         V parent, card;
         IDCompositionEffectGroup *a, *b;
         HR(Group(c, v, 0.f, 0.f, &parent));
         HR(c.Opacity(0.5f, &a));
         HR(parent->SetEffect(a));
         HR(c.CardBox(parent, 30.f, 30.f, 100, &card));
         HR(c.Opacity(0.5f, &b));
         return card->SetEffect(b);
     }},
    {"opacity.swapchain", "Opacity on a swap chain", "An azure square at half opacity.", 0,
     [](Ctx &c, V v) {
         IDXGISwapChain1 *sc;
         V box;
         IDCompositionEffectGroup *e;
         HR(SwapChain(c, 100, 100, DXGI_ALPHA_MODE_PREMULTIPLIED, Colors::Azure, &sc));
         HR(c.Visual(v, 30.f, 30.f, sc, &box));
         HR(c.Opacity(0.5f, &e));
         return box->SetEffect(e);
     }},
    {"opacity.roundclip", "Opacity with a rounded clip", "A circle of the card at half opacity.", 0,
     [](Ctx &c, V v) {
         V card;
         IDCompositionRectangleClip *clip;
         IDCompositionEffectGroup *e;
         HR(Clip(c, 0, 0, 100, 100, &clip));
         HR(Radii(clip, 50, 50, 50, 50, 50, 50, 50, 50));
         HR(ClippedCard(c, v, clip, &card));
         HR(c.Opacity(0.5f, &e));
         return card->SetEffect(e);
     }},
    {"opacity.rotated", "Opacity with a rotation", "The card turned 30 at half opacity, its edges soft.", 0,
     [](Ctx &c, V v) {
         V card;
         IDCompositionEffectGroup *e;
         HR(c.CardBox(v, 30.f, 30.f, 100, &card));
         HR(card->SetTransform(RotationAbout(30, 50, 50)));
         HR(c.Opacity(0.5f, &e));
         return card->SetEffect(e);
     }},
    {"opacity.overlap", "Overlapping translucent siblings", "Red and blue squares, each at half opacity on its own: "
     "purple where they overlap.", 0,
     [](Ctx &c, V v) {
         V a, b;
         IDCompositionEffectGroup *e1, *e2;
         HR(c.Box(v, 20.f, 20.f, 80, 80, Colors::Red, &a));
         HR(c.Box(v, 60.f, 60.f, 80, 80, Colors::Blue, &b));
         HR(c.Opacity(0.5f, &e1));
         HR(c.Opacity(0.5f, &e2));
         HR(a->SetEffect(e1));
         return b->SetEffect(e2);
     }},
};
}  // namespace

extern const Page g_pageTree = {"Visual tree", "order, removal, depth, transform parents, composite, interpolation, "
                                "border, opacity and backface modes", c_tree, sizeof(c_tree) / sizeof(c_tree[0]), 9};
extern const Page g_pageTransforms = {"2D transforms", "translate, scale, rotate, skew, matrix, groups, nesting",
                                      c_transforms, sizeof(c_transforms) / sizeof(c_transforms[0]), 8};
extern const Page g_pageTransforms3D = {"3D transforms", "effect groups' 3D transforms, perspective, nesting",
                                        c_transforms3D, sizeof(c_transforms3D) / sizeof(c_transforms3D[0]), 8};
extern const Page g_pageClips = {"Clips, opacity", "rectangle clips, rounded corners, nesting; opacity",
                                 c_clips, sizeof(c_clips) / sizeof(c_clips[0]), 8};

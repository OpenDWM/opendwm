// Page 7: animations (IDCompositionAnimation) of every kind of animatable property, and 10240's triggers and scalars.
// With --still each settles within 2 s at the value its cell names; live, each repeats.

#include "Suite.h"

// 10240's private DirectComposition interfaces, which make triggers and scalars (not in the SDK; docs/dcomp-plan.md
// §10, "D7e"). The layouts are 10240's dcomp.dll vtables, so they are called on build 10240 only.
struct DECLSPEC_NOVTABLE IDCompositionAnimationTriggerPartner : IUnknown
{
    // Begins the animations given the trigger at a QPC time (0: the frame's); once (CAnimationTrigger::Trigger
    // 0x18003F7A0).
    virtual HRESULT STDMETHODCALLTYPE Trigger(UINT64 *pTime) = 0;
};

// A float bound wherever an animation is; its animation methods fail (CScalarProxy).
struct DECLSPEC_NOVTABLE IDCompositionScalarPartner : IDCompositionAnimation
{
    virtual HRESULT STDMETHODCALLTYPE SetValue(float value) = 0;
};

// The animation's own interface (CAnimationBuilder; its QueryInterface 0x180015620 gives the same object).
struct DECLSPEC_UUID("aa869e19-9176-46f9-9d0c-bc98d6a23724") DECLSPEC_NOVTABLE IDCompositionAnimationPartner
    : IDCompositionAnimation
{
    // Once, before the animation is bound (CAnimationBuilder::SetTrigger 0x18003F690).
    virtual HRESULT STDMETHODCALLTYPE SetTrigger(IDCompositionAnimationTriggerPartner *trigger) = 0;
};

// The device's IDCompositionDesktopDevicePartner3 vtable, to CreateScalar (CDevice::QueryInterface 0x18001D1C0).
struct DECLSPEC_UUID("d14b6158-c3fa-4bce-9c1f-b61d8665eab0") DECLSPEC_NOVTABLE IDCompositionDesktopDevicePartner
    : IDCompositionDesktopDevice
{
    virtual HRESULT STDMETHODCALLTYPE CreateSharedResource(REFIID iid, void **ppv) = 0;
    virtual HRESULT STDMETHODCALLTYPE OpenSharedResourceHandle(IUnknown *resource, HANDLE *pHandle) = 0;
    virtual HRESULT STDMETHODCALLTYPE OpenSharedResource(HANDLE handle, REFIID iid, void **ppv) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateAnimationTrigger(IDCompositionAnimationTriggerPartner **pp) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateGradientSurface(UINT size, DXGI_FORMAT format, DXGI_ALPHA_MODE alpha,
                                                            D2D1_EXTEND_MODE extend, IDCompositionSurface **pp,
                                                            UINT *pOffset) = 0;
    virtual HRESULT STDMETHODCALLTYPE CreateScalar(IDCompositionScalarPartner **pp) = 0;
};

namespace
{
// A 40x40 orange box at (x, y).
HRESULT Ball(Ctx &c, V canvas, float x, float y, V *pp)
{
    return c.Box(canvas, x, y, 40, 40, Colors::Orange, pp);
}

DWORD OsBuild()
{
    typedef LONG(WINAPI * PFN_RtlGetVersion)(OSVERSIONINFOW *);
    OSVERSIONINFOW os = {sizeof(os)};
    PFN_RtlGetVersion pfn = (PFN_RtlGetVersion)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlGetVersion");
    if (pfn)
        pfn(&os);
    return os.dwBuildNumber;
}

// The device's partner interface; another build's layout is unknown, so it fails there.
HRESULT DevicePartner(Ctx &c, ComPtr<IDCompositionDesktopDevicePartner> *pp)
{
    if (OsBuild() != 10240)
    {
        c.Note("10240's private interface: not called on build %lu", OsBuild());
        return E_NOINTERFACE;
    }
    return c.desk.As(pp);
}

// A trigger, kept by the page.
HRESULT MakeTrigger(Ctx &c, IDCompositionDesktopDevicePartner *partner, IDCompositionAnimationTriggerPartner **pp)
{
    HRESULT hr = partner->CreateAnimationTrigger(pp);
    if (SUCCEEDED(hr))
        c.Keep(*pp);
    return hr;
}

HRESULT SetTrigger(IDCompositionAnimation *a, IDCompositionAnimationTriggerPartner *trigger)
{
    ComPtr<IDCompositionAnimationPartner> partner;
    HRESULT hr = a->QueryInterface(IID_PPV_ARGS(&partner));
    return FAILED(hr) ? hr : partner->SetTrigger(trigger);
}

// anim.trigger's trigger, fired at the page's first tick (a trigger fires once).
struct TriggerAtTick
{
    IDCompositionAnimationTriggerPartner *trigger;
    bool fired;
} g_triggerAtTick;

const Test c_animation[] = {
    {"anim.linear", "Offset x, linear", "Rest: x 110 (from 10 in 1 s).", T_DYNAMIC_LIVE,
     [](Ctx &c, V v) {
         V ball;
         IDCompositionAnimation *a;
         HR(Ball(c, v, 10.f, 60.f, &ball));
         HR(c.Anim(10, 110, 1.0, &a));
         return ball->SetOffsetX(a);
     }},
    {"anim.quadratic", "Offset y, quadratic", "Rest: y 110 (10 + 100 t^2 for 1 s).", T_DYNAMIC_LIVE,
     [](Ctx &c, V v) {
         V ball;
         IDCompositionAnimation *a;
         HR(Ball(c, v, 60.f, 10.f, &ball));
         HR(c.Make(&IDCompositionDevice2::CreateAnimation, &a));
         HR(a->AddCubic(0.0, 10, 0, 100, 0));
         HR(c.Finish(a, 1.0, 110));
         return ball->SetOffsetY(a);
     }},
    {"anim.cubic", "Offset x, cubic ease", "Rest: x 110 (10 + 300 t^2 - 200 t^3 for 1 s).", T_DYNAMIC_LIVE,
     [](Ctx &c, V v) {
         V ball;
         IDCompositionAnimation *a;
         HR(Ball(c, v, 10.f, 60.f, &ball));
         HR(c.Make(&IDCompositionDevice2::CreateAnimation, &a));
         HR(a->AddCubic(0.0, 10, 0, 300, -200));
         HR(c.Finish(a, 1.0, 110));
         return ball->SetOffsetX(a);
     }},
    {"anim.sinusoidal", "Sinusoidal, then an end", "Rest: x 60 (60 + 50 sin, 1 Hz, ended at 1.5 s).", T_DYNAMIC_LIVE,
     [](Ctx &c, V v) {
         V ball;
         IDCompositionAnimation *a;
         HR(Ball(c, v, 60.f, 60.f, &ball));
         HR(c.Make(&IDCompositionDevice2::CreateAnimation, &a));
         HR(a->AddSinusoidal(0.0, 60, 50, 1, 0));
         HR(c.Finish(a, 1.5, 60));
         return ball->SetOffsetX(a);
     }},
    {"anim.repeat", "Repeat segment, then an end", "Rest: x 110 (10-60 repeated every 0.5 s, ended at 1.5 s).",
     T_DYNAMIC_LIVE,
     [](Ctx &c, V v) {
         V ball;
         IDCompositionAnimation *a;
         HR(Ball(c, v, 10.f, 60.f, &ball));
         HR(c.Make(&IDCompositionDevice2::CreateAnimation, &a));
         HR(a->AddCubic(0.0, 10, 100, 0, 0));
         HR(a->AddRepeat(0.5, 0.5));
         if (c.still)
             HR(a->End(1.5, 110));
         return ball->SetOffsetX(a);
     }},
    {"anim.delay", "A later segment (begin offset 0.8)", "Rest: x 110 (still at 10 until 0.8 s, then 125 per s).",
     T_DYNAMIC_LIVE,
     [](Ctx &c, V v) {
         V ball;
         IDCompositionAnimation *a;
         HR(Ball(c, v, 10.f, 60.f, &ball));
         HR(c.Make(&IDCompositionDevice2::CreateAnimation, &a));
         HR(a->AddCubic(0.0, 10, 0, 0, 0));
         HR(a->AddCubic(0.8, 10, 125, 0, 0));
         HR(c.Finish(a, 1.6, 110));
         return ball->SetOffsetX(a);
     }},
    {"anim.begintime", "SetAbsoluteBeginTime 10 s ago", "x 110 at once: the animation (1 s) ended before it was "
     "committed.", 0,
     [](Ctx &c, V v) {
         V ball;
         IDCompositionAnimation *a;
         DCOMPOSITION_FRAME_STATISTICS stats = {};
         HR(c.desk->GetFrameStatistics(&stats));
         HR(Ball(c, v, 10.f, 60.f, &ball));
         HR(c.Make(&IDCompositionDevice2::CreateAnimation, &a));
         LARGE_INTEGER begin;
         begin.QuadPart = stats.currentTime.QuadPart - 10 * stats.timeFrequency.QuadPart;
         HR(a->SetAbsoluteBeginTime(begin));
         HR(a->AddCubic(0.0, 10, 100, 0, 0));
         HR(a->End(1.0, 110));
         return ball->SetOffsetX(a);
     }},
    {"anim.shared", "One animation on x and y", "Rest: (100, 100), along the diagonal.", T_DYNAMIC_LIVE,
     [](Ctx &c, V v) {
         V ball;
         IDCompositionAnimation *a;
         HR(Ball(c, v, 10.f, 10.f, &ball));
         HR(c.Anim(10, 100, 1.0, &a));
         HR(ball->SetOffsetX(a));
         return ball->SetOffsetY(a);
     }},
    {"anim.scale", "ScaleTransform", "Rest: the card at 0.5 about its centre (from 1).", T_DYNAMIC_LIVE,
     [](Ctx &c, V v) {
         V card;
         IDCompositionScaleTransform *s;
         IDCompositionAnimation *a;
         HR(c.CardBox(v, 30.f, 30.f, 100, &card));
         HR(c.Make(&IDCompositionDevice2::CreateScaleTransform, &s));
         HR(c.Anim(1, 0.5f, 1.0, &a));
         s->SetScaleX(a), s->SetScaleY(a), s->SetCenterX(50.f), s->SetCenterY(50.f);
         return card->SetTransform(s);
     }},
    {"anim.rotate", "RotateTransform", "Rest: the card turned 90 (from 0).", T_DYNAMIC_LIVE,
     [](Ctx &c, V v) {
         V card;
         IDCompositionRotateTransform *r;
         IDCompositionAnimation *a;
         HR(c.CardBox(v, 30.f, 30.f, 100, &card));
         HR(c.RotateAbout(0, 50, 50, &r));
         HR(c.Anim(0, 90, 1.0, &a));
         HR(r->SetAngle(a));
         return card->SetTransform(r);
     }},
    {"anim.skew", "SkewTransform", "Rest: skewed 30 along x about the centre.", T_DYNAMIC_LIVE,
     [](Ctx &c, V v) {
         V card;
         IDCompositionSkewTransform *s;
         IDCompositionAnimation *a;
         HR(c.CardBox(v, 30.f, 30.f, 100, &card));
         HR(c.Make(&IDCompositionDevice2::CreateSkewTransform, &s));
         HR(c.Anim(0, 30, 1.0, &a));
         s->SetAngleX(a), s->SetCenterX(50.f), s->SetCenterY(50.f);
         return card->SetTransform(s);
     }},
    {"anim.element", "MatrixTransform element", "Rest: m11 0.5, the card 50 wide at its left.", T_DYNAMIC_LIVE,
     [](Ctx &c, V v) {
         V card;
         IDCompositionMatrixTransform *m;
         IDCompositionAnimation *a;
         HR(c.CardBox(v, 30.f, 30.f, 100, &card));
         HR(c.Make(&IDCompositionDevice2::CreateMatrixTransform, &m));
         HR(m->SetMatrix(D2D1::Matrix3x2F::Identity()));
         HR(c.Anim(1, 0.5f, 1.0, &a));
         HR(m->SetMatrixElement(0, 0, a));
         return card->SetTransform(m);
     }},
    {"anim.rotate3d", "RotateTransform3D", "Rest: y 60, no perspective: 50 wide (about the centre).", T_DYNAMIC_LIVE,
     [](Ctx &c, V v) {
         V card;
         IDCompositionRotateTransform3D *r;
         IDCompositionAnimation *a;
         HR(c.CardBox(v, 30.f, 30.f, 100, &card));
         HR(c.Make(&IDCompositionDevice2::CreateRotateTransform3D, &r));
         HR(c.Anim(0, 60, 1.0, &a));
         r->SetAxisX(0.f), r->SetAxisY(1.f), r->SetAxisZ(0.f), r->SetCenterX(50.f), r->SetCenterY(50.f);
         HR(r->SetAngle(a));
         return c.Effect3D(card, r);
     }},
    {"anim.translate3d", "TranslateTransform3D", "Rest: moved (40, 40, 0) in 3D: the card at (70, 70).",
     T_DYNAMIC_LIVE,
     [](Ctx &c, V v) {
         V card;
         IDCompositionTranslateTransform3D *t;
         IDCompositionAnimation *a;
         HR(c.CardBox(v, 30.f, 30.f, 60, &card));
         HR(c.Make(&IDCompositionDevice2::CreateTranslateTransform3D, &t));
         HR(c.Anim(0, 40, 1.0, &a));
         t->SetOffsetX(a), t->SetOffsetY(a);
         return c.Effect3D(card, t);
     }},
    {"anim.element3d", "MatrixTransform3D element", "Rest: _11 0.5, the card 50 wide at its left.", T_DYNAMIC_LIVE,
     [](Ctx &c, V v) {
         V card;
         IDCompositionMatrixTransform3D *m;
         IDCompositionAnimation *a;
         HR(c.CardBox(v, 30.f, 30.f, 100, &card));
         HR(c.Make(&IDCompositionDevice2::CreateMatrixTransform3D, &m));
         D3DMATRIX d = {};
         d._11 = d._22 = d._33 = d._44 = 1;
         HR(m->SetMatrix(d));
         HR(c.Anim(1, 0.5f, 1.0, &a));
         HR(m->SetMatrixElement(0, 0, a));
         return c.Effect3D(card, m);
     }},
    {"anim.opacity", "Effect group opacity", "Rest: the card at 0.3 opacity.", T_DYNAMIC_LIVE,
     [](Ctx &c, V v) {
         V card;
         IDCompositionEffectGroup *e;
         IDCompositionAnimation *a;
         HR(c.CardBox(v, 30.f, 30.f, 100, &card));
         HR(c.Opacity(1, &e));
         HR(c.Anim(1, 0.3f, 1.0, &a));
         HR(e->SetOpacity(a));
         return card->SetEffect(e);
     }},
    {"anim.clipedge", "Clip edge", "Rest: the clip's left edge at 50: the card's right half.", T_DYNAMIC_LIVE,
     [](Ctx &c, V v) {
         V card;
         IDCompositionRectangleClip *clip;
         IDCompositionAnimation *a;
         HR(c.CardBox(v, 30.f, 30.f, 100, &card));
         HR(c.Make(&IDCompositionDevice2::CreateRectangleClip, &clip));
         clip->SetRight(100.f), clip->SetBottom(100.f);
         HR(c.Anim(0, 50, 1.0, &a));
         HR(clip->SetLeft(a));
         return card->SetClip(clip);
     }},
    {"anim.clipradius", "Clip corner radii", "Rest: radii 50: a circle of the card.", T_DYNAMIC_LIVE,
     [](Ctx &c, V v) {
         V card;
         IDCompositionRectangleClip *clip;
         IDCompositionAnimation *a;
         HR(c.CardBox(v, 30.f, 30.f, 100, &card));
         HR(c.Make(&IDCompositionDevice2::CreateRectangleClip, &clip));
         clip->SetRight(100.f), clip->SetBottom(100.f);
         HR(c.Anim(0, 50, 1.0, &a));
         clip->SetTopLeftRadiusX(a), clip->SetTopLeftRadiusY(a), clip->SetTopRightRadiusX(a);
         clip->SetTopRightRadiusY(a), clip->SetBottomLeftRadiusX(a), clip->SetBottomLeftRadiusY(a);
         clip->SetBottomRightRadiusX(a), clip->SetBottomRightRadiusY(a);
         return card->SetClip(clip);
     }},
    {"anim.blur", "Gaussian blur deviation", "Rest: the card blurred, deviation 4.", T_DYNAMIC_LIVE | T_DEVICE3,
     [](Ctx &c, V v) {
         V card;
         IDCompositionGaussianBlurEffect *e;
         IDCompositionAnimation *a;
         HR(c.CardBox(v, 30.f, 30.f, 100, &card));
         HR(c.Make(&IDCompositionDevice3::CreateGaussianBlurEffect, &e));
         HR(c.Anim(0, 4, 1.0, &a));
         HR(e->SetStandardDeviation(a));
         return card->SetEffect(e);
     }},
    {"anim.shadowcolor", "Shadow colour channel", "Rest: a red shadow (its red channel 0 to 1), deviation 4.",
     T_DYNAMIC_LIVE | T_DEVICE3,
     [](Ctx &c, V v) {
         V card;
         IDCompositionShadowEffect *e;
         IDCompositionAnimation *a;
         HR(c.CardBox(v, 30.f, 30.f, 100, &card));
         HR(c.Make(&IDCompositionDevice3::CreateShadowEffect, &e));
         HR(e->SetStandardDeviation(4.f));
         HR(e->SetColor(D2D1::Vector4F(0, 0, 0, 1)));
         HR(c.Anim(0, 1, 1.0, &a));
         HR(e->SetRed(a));
         return card->SetEffect(e);
     }},
    {"anim.saturation", "Saturation", "Rest: saturation 0: the card in greys.", T_DYNAMIC_LIVE | T_DEVICE3,
     [](Ctx &c, V v) {
         V card;
         IDCompositionSaturationEffect *e;
         IDCompositionAnimation *a;
         HR(c.CardBox(v, 30.f, 30.f, 100, &card));
         HR(c.Make(&IDCompositionDevice3::CreateSaturationEffect, &e));
         HR(c.Anim(1, 0, 1.0, &a));
         HR(e->SetSaturation(a));
         return card->SetEffect(e);
     }},
    {"anim.replaced", "An animation replaced by a value", "x 30: SetOffsetX(animation), then SetOffsetX(30) before the "
     "commit.", 0,
     [](Ctx &c, V v) {
         V ball;
         IDCompositionAnimation *a;
         HR(Ball(c, v, 10.f, 60.f, &ball));
         HR(c.Anim(10, 110, 1.0, &a));
         HR(ball->SetOffsetX(a));
         return ball->SetOffsetX(30.f);
     }},
    {"anim.long", "A 20-second animation", "Moving from x 10 to 110 over 20 s: wherever it is.", T_DYNAMIC,
     [](Ctx &c, V v) {
         V ball;
         IDCompositionAnimation *a;
         HR(Ball(c, v, 10.f, 60.f, &ball));
         HR(c.Make(&IDCompositionDevice2::CreateAnimation, &a));
         HR(a->AddCubic(0.0, 10, 5, 0, 0));
         HR(a->End(20.0, 110));
         return ball->SetOffsetX(a);
     }},
    {"anim.forever", "Sinusoidal without an end", "Swinging around x 60 forever, 0.5 Hz.", T_DYNAMIC,
     [](Ctx &c, V v) {
         V ball;
         IDCompositionAnimation *a;
         HR(Ball(c, v, 60.f, 60.f, &ball));
         HR(c.Make(&IDCompositionDevice2::CreateAnimation, &a));
         HR(a->AddSinusoidal(0.0, 60, 50, 0.5f, 0));
         return ball->SetOffsetX(a);
     }},
    {"anim.scalar", "A scalar (10240's private interface)", "x 110: the scalar bound to x is 60, then 110 from the "
     "first tick (a quarter second later).", 0,
     [](Ctx &c, V v) {
         ComPtr<IDCompositionDesktopDevicePartner> partner;
         IDCompositionScalarPartner *s;
         V ball;
         HR(DevicePartner(c, &partner));
         HR(partner->CreateScalar(&s));
         c.Keep(s);
         HR(s->SetValue(60.f));
         HR(Ball(c, v, 10.f, 60.f, &ball));
         HR(ball->SetOffsetX(s));
         c.OnTick([](Ctx &, void *state, unsigned) { ((IDCompositionScalarPartner *)state)->SetValue(110.f); }, s);
         return S_OK;
     }},
    {"anim.trigger", "A trigger holds two animations", "Rest: orange at (100, 100): its x and y wait for a trigger "
     "fired at the first tick. Blue stays at x 10: its trigger never fires.", T_DYNAMIC_LIVE,
     [](Ctx &c, V v) {
         ComPtr<IDCompositionDesktopDevicePartner> partner;
         IDCompositionAnimationTriggerPartner *fired, *never;
         IDCompositionAnimation *ax, *ay, *held;
         V ball, blue;
         HR(DevicePartner(c, &partner));
         HR(MakeTrigger(c, partner.Get(), &fired));
         HR(MakeTrigger(c, partner.Get(), &never));
         HR(Ball(c, v, 10.f, 10.f, &ball));
         HR(c.Box(v, 10.f, 110.f, 40, 40, Colors::Azure, &blue));
         HR(c.Anim(10, 100, 1.0, &ax));
         HR(c.Anim(10, 100, 1.0, &ay));
         HR(c.Anim(10, 110, 1.0, &held));
         HR(SetTrigger(ax, fired));
         HR(SetTrigger(ay, fired));
         HR(SetTrigger(held, never));
         HR(ball->SetOffsetX(ax));
         HR(ball->SetOffsetY(ay));
         HR(blue->SetOffsetX(held));
         g_triggerAtTick = {fired, false};
         c.OnTick(
             [](Ctx &, void *state, unsigned) {
                 TriggerAtTick *t = (TriggerAtTick *)state;
                 UINT64 frameTime = 0;
                 if (!t->fired)
                 {
                     t->fired = true;
                     t->trigger->Trigger(&frameTime);
                 }
             },
             &g_triggerAtTick);
         return S_OK;
     }},
    {"anim.trigger.fired", "Given a trigger that has fired", "x 110 at once: the trigger fired 10 s ago, a commit "
     "before the animation (1 s) was given it.", 0,
     [](Ctx &c, V v) {
         ComPtr<IDCompositionDesktopDevicePartner> partner;
         IDCompositionAnimationTriggerPartner *trigger;
         IDCompositionAnimation *a;
         DCOMPOSITION_FRAME_STATISTICS stats = {};
         V ball;
         HR(DevicePartner(c, &partner));
         HR(c.desk->GetFrameStatistics(&stats));
         HR(MakeTrigger(c, partner.Get(), &trigger));
         UINT64 time = stats.currentTime.QuadPart - 10 * stats.timeFrequency.QuadPart;
         HR(trigger->Trigger(&time));
         HR(c.desk->Commit());
         HR(Ball(c, v, 10.f, 60.f, &ball));
         HR(c.Make(&IDCompositionDevice2::CreateAnimation, &a));
         HR(a->AddCubic(0.0, 10, 100, 0, 0));
         HR(a->End(1.0, 110));
         HR(SetTrigger(a, trigger));
         return ball->SetOffsetX(a);
     }},
};
}  // namespace

extern const Page g_pageAnimation = {"Animation", "segments (cubic, sinusoidal, repeat, end), begin times, every "
                                     "animatable kind of property, triggers, scalars", c_animation,
                                     sizeof(c_animation) / sizeof(c_animation[0]), 9};

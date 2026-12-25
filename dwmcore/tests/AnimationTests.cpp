// OpenDWM's animations (docs/CMilAnimationDuce.md, ../docs/dcomp-plan.md D3), as 10240's dwmcore runs them: the
// segments and their time controls, the animation's time (begin, pause, seek), the bound properties of each type, the
// handoff, and the end. The frames are run by hand: the composition's frame time, then its animation pass.

#include "Test.h"
#include "ServerHarness.h"
#include "CMilAnimationDuce.h"
#include "CMilAnimationTriggerDuce.h"
#include "CMilEffectGroupDuce.h"
#include "CMilExpressionValue.h"
#include "CMilManipulationTransformDuce.h"
#include "CMilMatrixTransform3DDuce.h"
#include "CMilPropertyBagDuce.h"
#include "CMilScalarDuce.h"
#include "MilProperties.h"
#include "CMilMatrixTransformDuce.h"
#include "CMilRectangleGeometryDuce.h"
#include "CMilRotateTransform3DDuce.h"
#include "CMilScaleTransform3DDuce.h"
#include "CMilRotateTransformDuce.h"
#include "CMilSkewTransformDuce.h"
#include "CMilPrimitiveColorDuce.h"
#include "CMilComponentTransform3DDuce.h"
#include "CMilScaleTransformDuce.h"
#include "CMilTranslateTransform3DDuce.h"
#include "CMilTranslateTransformDuce.h"
#include "CMilVisual.h"

#include <math.h>
#include <string.h>

using namespace TestServer;

namespace
{
const HMIL_RESOURCE c_hSection = 1;
const HMIL_RESOURCE c_hVisual = 2;
const UINT64 c_qpcBegin = 1000000000;       // time 0 of the scene's animations
const float c_pi = 3.14159265f;

MilAnimationPrimitive Primitive(UINT type, INT64 time)
{
    MilAnimationPrimitive p;
    memset(&p, 0, sizeof(p));
    p.type = type;
    p.time = time;
    return p;
}

// A scene: a shared section for the primitives, a visual, and frames at seconds from c_qpcBegin.
struct Scene
{
    Server server;
    HANDLE hSection = nullptr;
    MilAnimationPrimitive *pPrimitives = nullptr;   // the section, 128 primitives
    INT64 frequency = 1;
    bool fReady = false;

    Scene()
    {
        if (!server.fReady)
            return;
        frequency = server.pComposition->m_qpcFrequency.QuadPart;
        hSection = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, 4096, nullptr);
        if (hSection)
            pPrimitives = static_cast<MilAnimationPrimitive *>(MapViewOfFile(hSection, FILE_MAP_WRITE, 0, 0, 4096));
        CHECK(pPrimitives != nullptr);
        SetTime(0.0);
        Batch batch;
        batch.Create(c_hSection, TYPE_SHAREDSECTION);
        MILCMD_SHAREDSECTION section = {MilCmdSharedSection, c_hSection, reinterpret_cast<UINT64>(hSection), 4096};
        batch.Add(&section, sizeof(section));
        batch.Create(c_hVisual, TYPE_VISUAL);
        CHECK_EQ(batch.Submit(server), S_OK);
        fReady = pPrimitives != nullptr;
    }

    ~Scene()
    {
        if (pPrimitives)
            UnmapViewOfFile(pPrimitives);
        if (hSection)
            CloseHandle(hSection);
    }

    INT64 Ticks(double seconds) const { return static_cast<INT64>(seconds * static_cast<double>(frequency)); }
    void SetTime(double seconds) { server.pComposition->SetFrameTime(c_qpcBegin + Ticks(seconds)); }
    void Frame(double seconds)
    {
        SetTime(seconds);
        server.pComposition->UpdateAnimations();
    }

    MilAnimationPrimitive Cubic(double seconds, float c3, float c2, float c1, float c0) const
    {
        MilAnimationPrimitive p = Primitive(MilAnimationPrimitiveType::Cubic, Ticks(seconds));
        p.rgf[0] = c3;
        p.rgf[1] = c2;
        p.rgf[2] = c1;
        p.rgf[3] = c0;
        return p;
    }
    MilAnimationPrimitive Sinusoidal(double seconds, float bias, float amplitude, float frequencyRad, float phase) const
    {
        MilAnimationPrimitive p = Primitive(MilAnimationPrimitiveType::Sinusoidal, Ticks(seconds));
        p.rgf[0] = bias;
        p.rgf[1] = amplitude;
        p.rgf[2] = frequencyRad;
        p.rgf[3] = phase;
        return p;
    }
    MilAnimationPrimitive End(double seconds, float value) const
    {
        MilAnimationPrimitive p = Primitive(MilAnimationPrimitiveType::End, Ticks(seconds));
        p.rgf[0] = value;
        return p;
    }
    MilAnimationPrimitive Repeat(double seconds, double duration) const
    {
        MilAnimationPrimitive p = Primitive(MilAnimationPrimitiveType::Repeat, Ticks(seconds));
        p.duration = static_cast<UINT64>(Ticks(duration));
        return p;
    }
    MilAnimationPrimitive Control(UINT type, double seconds) const { return Primitive(type, Ticks(seconds)); }

    // Animation h: the primitives at index iFirst of the section, begun at time 0, bound to the target's property.
    HRESULT Animate(HMIL_RESOURCE h, UINT iFirst, const MilAnimationPrimitive *rg, UINT c, HMIL_RESOURCE hTarget,
                    UINT property)
    {
        memcpy(pPrimitives + iFirst, rg, c * sizeof(MilAnimationPrimitive));
        Batch batch;
        batch.Create(h, TYPE_ANIMATION);
        MILCMD_ANIMATION_SETPRIMITIVES primitives = {MilCmdAnimationSetPrimitives, h, c_hSection,
                                                     c * static_cast<UINT>(sizeof(MilAnimationPrimitive)),
                                                     iFirst * static_cast<UINT>(sizeof(MilAnimationPrimitive))};
        batch.Add(&primitives, sizeof(primitives));
        MILCMD_ANIMATION_SETBEGINTIME begin = {MilCmdAnimationSetBeginTime, h, c_qpcBegin};
        batch.Add(&begin, sizeof(begin));
        if (hTarget)
        {
            MILCMD_ANIMATION_ADDBINDING bind = {MilCmdAnimationAddBinding, h, hTarget, property};
            batch.Add(&bind, sizeof(bind));
        }
        return batch.Submit(server);
    }

    HRESULT Send(const void *pvCommand, UINT cbCommand)
    {
        Batch batch;
        batch.Add(pvCommand, cbCommand);
        return batch.Submit(server);
    }

    CMilAnimationDuce *Animation(HMIL_RESOURCE h)
    {
        return static_cast<CMilAnimationDuce *>(server.Table()->GetResource(h, TYPE_ANIMATION));
    }
    CMilVisual *Visual() { return static_cast<CMilVisual *>(server.Table()->GetResource(c_hVisual, TYPE_VISUAL)); }
    UINT Running() const { return server.pComposition->m_animations.GetCount(); }
};
}

// The segments: a cubic to an end, which ends the animation (its bindings let go, out of the composition's list, the
// property at the end's value); a sinusoid repeated; a reverse; a hold, last, which ends it too; an instance, which stays.
TEST(Animation_Curves)
{
    // 100 t + 10 for a second, then 200.
    {
        Scene scene;
        if (!scene.fReady)
            return;
        MILCMD_VISUAL_SETOFFSET offset = {MilCmdVisualSetOffset, c_hVisual, 5.0, 6.0, 0.0};
        CHECK_EQ(scene.Send(&offset, sizeof(offset)), S_OK);
        MilAnimationPrimitive rg[] = {scene.Cubic(0.0, 0.0f, 0.0f, 100.0f, 10.0f), scene.End(1.0, 200.0f)};
        CHECK_EQ(scene.Animate(10, 0, rg, 2, c_hVisual, MilAnimatedProperty::VisualOffsetX), S_OK);
        CMilAnimationDuce *pAnimation = scene.Animation(10);
        CMilVisual *pVisual = scene.Visual();
        CHECK(pAnimation && pVisual);
        if (!pAnimation || !pVisual)
            return;
        CHECK_EQ(scene.Running(), 1u);
        scene.Frame(-0.5);                          // before the begin time: the visual keeps its offset
        CHECK_NEAR(pVisual->m_layout.offsetX, 5.0f, 0.0);
        CHECK(pAnimation->IsAnimate());
        scene.Frame(0.5);
        CHECK_NEAR(pVisual->m_layout.offsetX, 60.0f, 1e-3f);
        CHECK_NEAR(pVisual->m_layout.offsetY, 6.0f, 0.0);
        CHECK_NEAR(pVisual->m_offsetX, 60.0f, 1e-3f);    // the walkers' offset follows
        CHECK(pAnimation->IsAnimate());
        scene.Frame(2.0);
        CHECK_NEAR(pVisual->m_layout.offsetX, 200.0f, 0.0);
        CHECK(!pAnimation->IsAnimate());
        CHECK(pAnimation->m_flags & CMilAnimationDuce::Ended);
        CHECK_EQ(pAnimation->m_bindings.GetCount(), 0u);
        CHECK_EQ(scene.Running(), 0u);
    }

    // sin(pi t) * 2 + 1 for a second, repeated: at 1.5 s, the value at 0.5 s.
    {
        Scene scene;
        if (!scene.fReady)
            return;
        Batch batch;
        batch.Create(3, TYPE_EFFECTGROUP);
        CHECK_EQ(batch.Submit(scene.server), S_OK);
        MilAnimationPrimitive rg[] = {scene.Sinusoidal(0.0, 1.0f, 2.0f, c_pi, 0.0f), scene.Repeat(1.0, 1.0)};
        CHECK_EQ(scene.Animate(10, 4, rg, 2, 3, MilAnimatedProperty::EffectGroupOpacity), S_OK);
        CMilEffectGroupDuce *pGroup =
            static_cast<CMilEffectGroupDuce *>(scene.server.Table()->GetResource(3, TYPE_EFFECTGROUP));
        CHECK(pGroup != nullptr);
        if (!pGroup)
            return;
        scene.Frame(0.25);
        CHECK_NEAR(pGroup->m_opacity, 1.0 + 2.0 * sin(c_pi * 0.25), 1e-4);
        scene.Frame(1.5);
        CHECK_NEAR(pGroup->m_opacity, 3.0, 1e-4);
        scene.Frame(7.25);
        CHECK_NEAR(pGroup->m_opacity, 1.0 + 2.0 * sin(c_pi * 0.25), 1e-4);
        CHECK(scene.Animation(10)->IsAnimate());    // a repeat never ends
    }

    // 10 t for a second, then back: at 1.25 s the value at 0.75 s, and at the first segment's time from 2 s on.
    {
        Scene scene;
        if (!scene.fReady)
            return;
        MilAnimationPrimitive rg[] = {scene.Cubic(0.0, 0.0f, 0.0f, 10.0f, 0.0f),
                                      scene.Control(MilAnimationPrimitiveType::Reverse, 1.0)};
        CHECK_EQ(scene.Animate(10, 0, rg, 2, c_hVisual, MilAnimatedProperty::VisualOffsetY), S_OK);
        CMilVisual *pVisual = scene.Visual();
        scene.Frame(1.25);
        CHECK_NEAR(pVisual->m_layout.offsetY, 7.5f, 1e-3f);
        scene.Frame(3.0);
        CHECK_NEAR(pVisual->m_layout.offsetY, 0.0f, 1e-3f);
        CHECK(scene.Animation(10)->IsAnimate());
    }

    // 10 t, then a hold at 1 s, last: the value at 1 s, and the animation ends.
    {
        Scene scene;
        if (!scene.fReady)
            return;
        MilAnimationPrimitive rg[] = {scene.Cubic(0.0, 0.0f, 0.0f, 10.0f, 0.0f),
                                      scene.Control(MilAnimationPrimitiveType::Hold, 1.0)};
        CHECK_EQ(scene.Animate(10, 0, rg, 2, c_hVisual, MilAnimatedProperty::VisualOffsetZ), S_OK);
        scene.Frame(5.0);
        CHECK_NEAR(scene.Visual()->m_layout.offsetZ, 10.0f, 1e-3f);
        CHECK(scene.Animation(10)->m_flags & CMilAnimationDuce::Ended);
        CHECK_EQ(scene.Running(), 0u);
    }

    // An instance at its end keeps its binding and its place, but asks for no more frames.
    {
        Scene scene;
        if (!scene.fReady)
            return;
        MilAnimationPrimitive rg[] = {scene.End(0.0, 42.0f)};
        CHECK_EQ(scene.Animate(10, 0, rg, 1, c_hVisual, MilAnimatedProperty::VisualOffsetX), S_OK);
        MILCMD_ANIMATION_SETINSTANCE instance = {MilCmdAnimationSetInstance, 10};
        CHECK_EQ(scene.Send(&instance, sizeof(instance)), S_OK);
        scene.Frame(0.0);
        CMilAnimationDuce *pAnimation = scene.Animation(10);
        CHECK_NEAR(scene.Visual()->m_layout.offsetX, 42.0f, 0.0);
        CHECK(!(pAnimation->m_flags & CMilAnimationDuce::Ended));
        CHECK(pAnimation->m_flags & CMilAnimationDuce::AtEnd);
        CHECK_EQ(pAnimation->m_bindings.GetCount(), 1u);
        CHECK_EQ(scene.Running(), 1u);
        CHECK(!pAnimation->IsAnimate());
    }

    // Primitives the section does not hold all of, or none: no value.
    {
        Scene scene;
        if (!scene.fReady)
            return;
        MilAnimationPrimitive rg[] = {scene.End(0.0, 42.0f)};
        CHECK_EQ(scene.Animate(10, 127, rg, 1, c_hVisual, MilAnimatedProperty::VisualOffsetX), S_OK);
        MILCMD_ANIMATION_SETPRIMITIVES primitives = {MilCmdAnimationSetPrimitives, 10, c_hSection, 64, 4064};
        CHECK_EQ(scene.Send(&primitives, sizeof(primitives)), S_OK);
        scene.Frame(1.0);
        CHECK_NEAR(scene.Visual()->m_layout.offsetX, 0.0f, 0.0);
        MILCMD_ANIMATION_SETPRIMITIVES none = {MilCmdAnimationSetPrimitives, 10, 0, 32, 0};
        CHECK_EQ(scene.Send(&none, sizeof(none)), S_OK);
        scene.Frame(1.0);
        CHECK_NEAR(scene.Visual()->m_layout.offsetX, 0.0f, 0.0);
        CHECK(scene.Animation(10)->IsAnimate());
    }
}

// The animation's time: from its begin time, stopped while paused, moved by a seek.
TEST(Animation_Time)
{
    Scene scene;
    if (!scene.fReady)
        return;
    MilAnimationPrimitive rg[] = {scene.Cubic(0.0, 0.0f, 0.0f, 10.0f, 0.0f), scene.End(100.0, 0.0f)};
    CHECK_EQ(scene.Animate(10, 0, rg, 2, c_hVisual, MilAnimatedProperty::VisualOffsetX), S_OK);
    CMilVisual *pVisual = scene.Visual();
    CMilAnimationDuce *pAnimation = scene.Animation(10);
    scene.Frame(1.0);
    CHECK_NEAR(pVisual->m_layout.offsetX, 10.0f, 1e-3f);

    // Paused at 2 s: the time stays at 2 s, and no frame is asked for.
    scene.SetTime(2.0);
    MILCMD_ANIMATION_SETPAUSED pause = {MilCmdAnimationSetPaused, 10, TRUE};
    CHECK_EQ(scene.Send(&pause, sizeof(pause)), S_OK);
    scene.Frame(5.0);
    CHECK_NEAR(pVisual->m_layout.offsetX, 20.0f, 1e-3f);
    CHECK(!pAnimation->IsAnimate());

    // On again at 5 s: at 6 s the time is 3 s.
    MILCMD_ANIMATION_SETPAUSED resume = {MilCmdAnimationSetPaused, 10, FALSE};
    CHECK_EQ(scene.Send(&resume, sizeof(resume)), S_OK);
    scene.Frame(6.0);
    CHECK_NEAR(pVisual->m_layout.offsetX, 30.0f, 1e-3f);
    CHECK(pAnimation->IsAnimate());

    // A seek to 0.5 s now (6 s): at 7 s the time is 1.5 s. With a reference time: the time is the offset then.
    MILCMD_ANIMATION_SETSEEK seek = {MilCmdAnimationSetSeek, 10, scene.Ticks(0.5), 0};
    CHECK_EQ(scene.Send(&seek, sizeof(seek)), S_OK);
    scene.Frame(7.0);
    CHECK_NEAR(pVisual->m_layout.offsetX, 15.0f, 1e-3f);
    MILCMD_ANIMATION_SETSEEK seekAt = {MilCmdAnimationSetSeek, 10, scene.Ticks(4.0), c_qpcBegin + scene.Ticks(10.0)};
    CHECK_EQ(scene.Send(&seekAt, sizeof(seekAt)), S_OK);
    scene.Frame(12.0);
    CHECK_NEAR(pVisual->m_layout.offsetX, 60.0f, 1e-3f);

    // A later begin time: nothing until then, then the time counts from it.
    MILCMD_ANIMATION_SETBEGINTIME begin = {MilCmdAnimationSetBeginTime, 10, c_qpcBegin + scene.Ticks(20.0)};
    CHECK_EQ(scene.Send(&begin, sizeof(begin)), S_OK);
    scene.Frame(19.0);
    CHECK_NEAR(pVisual->m_layout.offsetX, 60.0f, 1e-3f);
    scene.Frame(20.5);
    CHECK_NEAR(pVisual->m_layout.offsetX, 45.0f, 1e-3f);      // the seek's offset 4 s, then 0.5 s
}

// Every type an animation can drive, its property set and the others left; a property that cannot be animated does not
// stop the others. A binding removed, and an animation deleted, leave the property at this frame's value.
TEST(Animation_Bindings)
{
    Scene scene;
    if (!scene.fReady)
        return;
    Batch batch;
    batch.Create(3, TYPE_TRANSLATETRANSFORM);
    batch.Create(4, TYPE_SCALETRANSFORM);
    batch.Create(5, TYPE_TRANSLATETRANSFORM3D);
    batch.Create(6, TYPE_RECTANGLEGEOMETRY);
    batch.Create(7, TYPE_EFFECTGROUP);
    batch.Create(8, TYPE_ROTATETRANSFORM3D);
    batch.Create(9, TYPE_MANIPULATIONTRANSFORM);
    batch.Create(13, TYPE_SCALETRANSFORM3D);
    batch.Create(14, TYPE_ROTATETRANSFORM);
    batch.Create(15, TYPE_SKEWTRANSFORM);
    batch.Create(16, TYPE_COMPONENTTRANSFORM3D);
    batch.Create(17, TYPE_PRIMITIVECOLOR);
    batch.Create(18, TYPE_MATRIXTRANSFORM);
    MILCMD_SCALETRANSFORM scale = {MilCmdScaleTransform, 4, 2.0, 3.0, 4.0, 5.0};
    batch.Add(&scale, sizeof(scale));
    MILCMD_RECTANGLEGEOMETRY rectangle = {MilCmdRectangleGeometry, 6, {10.0, 20.0, 100.0, 50.0}};
    batch.Add(&rectangle, sizeof(rectangle));
    CHECK_EQ(batch.Submit(scene.server), S_OK);

    MilAnimationPrimitive rg[] = {scene.End(0.0, 40.0f)};
    CHECK_EQ(scene.Animate(10, 0, rg, 1, 3, MilAnimatedProperty::TranslateX), S_OK);
    struct
    {
        HMIL_RESOURCE h;
        UINT property;
    } rgBindings[] = {
        {4, MilAnimatedProperty::ScaleCenterY}, {5, MilAnimatedProperty::Translate3DZ},
        {6, MilAnimatedProperty::RectangleLeft}, {6, MilAnimatedProperty::RectangleBottom},
        {7, MilAnimatedProperty::EffectGroupOpacity}, {c_hVisual, 5},     // 5: not a property of a visual
        {c_hVisual, MilAnimatedProperty::VisualOpacity}, {c_hVisual, MilAnimatedProperty::VisualWidth},
        {c_hVisual, MilAnimatedProperty::VisualRelativeOffsetY}, {c_hVisual, MilAnimatedProperty::VisualRelativeHeight},
        {8, MilAnimatedProperty::Rotate3DAngle}, {8, MilAnimatedProperty::Rotate3DAxisX},
        {9, 0},     // a manipulation transform takes no float (10240's takes vector3s only)
        {13, MilAnimatedProperty::Scale3DY}, {13, MilAnimatedProperty::Scale3DCenterZ},
        {14, MilAnimatedProperty::RotateAngle}, {15, MilAnimatedProperty::SkewAngleY}, {15, MilAnimatedProperty::SkewCenterX},
        {16, MilAnimatedProperty::ComponentRotationAngle}, {16, 15},   // 15: the center, a vector3, no float
        {17, MilAnimatedProperty::PrimitiveColorG}, {17, MilAnimatedProperty::PrimitiveColorA}, {17, 0},  // 0: none
        {18, MilAnimatedProperty::MatrixM11}, {18, MilAnimatedProperty::MatrixDY}, {18, 6},     // 6: none
    };
    for (const auto &b : rgBindings)
    {
        MILCMD_ANIMATION_ADDBINDING bind = {MilCmdAnimationAddBinding, 10, b.h, b.property};
        CHECK_EQ(scene.Send(&bind, sizeof(bind)), S_OK);
    }
    scene.Frame(0.0);

    CMilSlaveHandleTable *pTable = scene.server.Table();
    auto *pTranslate = static_cast<CMilTranslateTransformDuce *>(pTable->GetResource(3, TYPE_TRANSLATETRANSFORM));
    auto *pScale = static_cast<CMilScaleTransformDuce *>(pTable->GetResource(4, TYPE_SCALETRANSFORM));
    auto *pTranslate3D = static_cast<CMilTranslateTransform3DDuce *>(pTable->GetResource(5, TYPE_TRANSLATETRANSFORM3D));
    auto *pRectangle = static_cast<CMilRectangleGeometryDuce *>(pTable->GetResource(6, TYPE_RECTANGLEGEOMETRY));
    auto *pGroup = static_cast<CMilEffectGroupDuce *>(pTable->GetResource(7, TYPE_EFFECTGROUP));
    CMilVisual *pVisual = scene.Visual();
    CHECK(pTranslate && pScale && pTranslate3D && pRectangle && pGroup && pVisual);
    if (!pTranslate || !pScale || !pTranslate3D || !pRectangle || !pGroup || !pVisual)
        return;
    CHECK_NEAR(pTranslate->m_x, 40.0, 0.0);
    CHECK_NEAR(pTranslate->m_y, 0.0, 0.0);
    CHECK_NEAR(pScale->m_scaleX, 2.0, 0.0);
    CHECK_NEAR(pScale->m_centerX, 4.0, 0.0);
    CHECK_NEAR(pScale->m_centerY, 40.0, 0.0);
    CHECK_NEAR(pTranslate3D->m_z, 40.0, 0.0);
    CHECK_NEAR(pTranslate3D->m_x, 0.0, 0.0);
    // The left edge at 40 with the right one where it was (110); the bottom edge at 40, the top where it was (20).
    CHECK_NEAR(pRectangle->m_rect.X, 40.0, 0.0);
    CHECK_NEAR(pRectangle->m_rect.Width, 70.0, 0.0);
    CHECK_NEAR(pRectangle->m_rect.Y, 20.0, 0.0);
    CHECK_NEAR(pRectangle->m_rect.Height, 20.0, 0.0);
    CHECK_NEAR(pGroup->m_opacity, 40.0, 0.0);
    CHECK_NEAR(pVisual->m_opacity, 40.0, 0.0);
    CHECK_NEAR(pVisual->m_layout.width, 40.0f, 0.0);
    CHECK_NEAR(pVisual->m_layout.height, 0.0f, 0.0);
    CHECK_NEAR(pVisual->m_layout.relativeOffsetY, 40.0f, 0.0);
    CHECK_NEAR(pVisual->m_layout.relativeHeight, 40.0f, 0.0);
    auto *pRotate = static_cast<CMilRotateTransform3DDuce *>(pTable->GetResource(8, TYPE_ROTATETRANSFORM3D));
    auto *pManipulation = static_cast<CMilTransformDuce *>(pTable->GetResource(9, TYPE_MANIPULATIONTRANSFORM));
    CHECK(pRotate && pManipulation);
    if (pRotate && pManipulation)
    {
        CHECK_NEAR(pRotate->m_angle, 40.0, 0.0);
        CHECK_NEAR(pRotate->m_axisX, 40.0, 0.0);
        CHECK_NEAR(pRotate->m_axisZ, 1.0, 0.0);
        CHECK_NEAR(pRotate->m_centerX, 0.0, 0.0);
        const CMILMatrix *pMatrix = nullptr;
        CHECK_EQ(pManipulation->GetMatrix(&pMatrix), S_OK);
        CHECK(pMatrix && pMatrix->m[12] == 0.0f && pMatrix->m[13] == 0.0f && pMatrix->m[0] == 1.0f);
    }
    auto *pScale3D = static_cast<CMilScaleTransform3DDuce *>(pTable->GetResource(13, TYPE_SCALETRANSFORM3D));
    CHECK(pScale3D != nullptr);
    if (pScale3D)
    {
        CHECK_NEAR(pScale3D->m_scaleY, 40.0, 0.0);
        CHECK_NEAR(pScale3D->m_centerZ, 40.0, 0.0);
        CHECK_NEAR(pScale3D->m_scaleX, 1.0, 0.0);       // 10240's default, not animated
        CHECK_NEAR(pScale3D->m_centerY, 0.0, 0.0);
    }
    auto *pRotate2D = static_cast<CMilRotateTransformDuce *>(pTable->GetResource(14, TYPE_ROTATETRANSFORM));
    auto *pSkew = static_cast<CMilSkewTransformDuce *>(pTable->GetResource(15, TYPE_SKEWTRANSFORM));
    auto *pComponents = static_cast<CMilComponentTransform3DDuce *>(pTable->GetResource(16, TYPE_COMPONENTTRANSFORM3D));
    CHECK(pRotate2D && pSkew && pComponents);
    if (pRotate2D && pSkew && pComponents)
    {
        CHECK_NEAR(pRotate2D->m_angle, 40.0, 0.0);
        CHECK_NEAR(pRotate2D->m_centerX, 0.0, 0.0);
        CHECK_NEAR(pSkew->m_angleY, 40.0, 0.0);
        CHECK_NEAR(pSkew->m_centerX, 40.0, 0.0);
        CHECK_NEAR(pSkew->m_angleX, 0.0, 0.0);
        CHECK_NEAR(pComponents->m_angle, 40.0, 0.0);
        CHECK_NEAR(pComponents->m_rgCenter[0], 0.0, 0.0);
    }
    auto *pColor = static_cast<CMilPrimitiveColorDuce *>(pTable->GetResource(17, TYPE_PRIMITIVECOLOR));
    CHECK(pColor != nullptr);
    if (pColor)
    {
        CHECK(pColor->m_color.g == 40.0f && pColor->m_color.a == 40.0f);
        CHECK(pColor->m_color.r == 0.0f && pColor->m_color.b == 0.0f);   // 10240's default, not animated
    }
    auto *pMatrix = static_cast<CMilMatrixTransformDuce *>(pTable->GetResource(18, TYPE_MATRIXTRANSFORM));
    CHECK(pMatrix != nullptr);
    if (pMatrix)
    {
        CHECK(pMatrix->m_matrix3x2.S_11 == 40.0 && pMatrix->m_matrix3x2.DY == 40.0);
        CHECK(pMatrix->m_matrix3x2.S_12 == 0.0 && pMatrix->m_matrix3x2.DX == 0.0);
    }
    // At its end the animation let every target go.
    CHECK_EQ(scene.Animation(10)->m_bindings.GetCount(), 0u);

    // A running animation: removing its binding sets the property once more, at this frame's time.
    MilAnimationPrimitive rgLine[] = {scene.Cubic(0.0, 0.0f, 0.0f, 10.0f, 0.0f)};
    CHECK_EQ(scene.Animate(11, 2, rgLine, 1, c_hVisual, MilAnimatedProperty::VisualOffsetX), S_OK);
    CHECK_EQ(scene.Animate(12, 2, rgLine, 1, c_hVisual, MilAnimatedProperty::VisualOffsetY), S_OK);
    scene.Frame(1.0);
    CHECK_NEAR(pVisual->m_layout.offsetX, 10.0f, 1e-3f);
    scene.SetTime(2.0);
    MILCMD_ANIMATION_REMOVEBINDING unbind = {MilCmdAnimationRemoveBinding, 11, c_hVisual, MilAnimatedProperty::VisualOffsetX};
    CHECK_EQ(scene.Send(&unbind, sizeof(unbind)), S_OK);
    CHECK_NEAR(pVisual->m_layout.offsetX, 20.0f, 1e-3f);
    CHECK_EQ(scene.Animation(11)->m_bindings.GetCount(), 0u);
    MILCMD_ANIMATION_REMOVEBINDING unbound = {MilCmdAnimationRemoveBinding, 11, c_hVisual, 7};     // not bound: nothing
    CHECK_EQ(scene.Send(&unbound, sizeof(unbound)), S_OK);
    scene.Frame(3.0);
    CHECK_NEAR(pVisual->m_layout.offsetX, 20.0f, 1e-3f);
    CHECK_NEAR(pVisual->m_layout.offsetY, 30.0f, 1e-3f);
    CHECK(!scene.Animation(11)->IsAnimate());       // nothing bound

    // Deleting a running animation sets its properties at this frame's time, and takes it out of the list.
    UINT cRunning = scene.Running();
    scene.SetTime(4.0);
    MILCMD_CHANNEL_DELETERESOURCE del = {MilCmdChannelDeleteResource, 12, TYPE_ANIMATION};
    CHECK_EQ(scene.Send(&del, sizeof(del)), S_OK);
    CHECK_NEAR(pVisual->m_layout.offsetY, 40.0f, 1e-3f);
    CHECK_EQ(scene.Running(), cRunning - 1);

    // A binding to no resource is malformed.
    MILCMD_ANIMATION_ADDBINDING bad = {MilCmdAnimationAddBinding, 11, 99, 0};
    CHECK_EQ(scene.Send(&bad, sizeof(bad)), UCEERR_MALFORMEDPACKET);
}

// The handoff: the curve moved to start at a value, over a duration (blend) or throughout (offset), and that value
// taken from another animation at this one's begin time.
TEST(Animation_Handoff)
{
    // 10 t from 0 to 100 at 10 s. Blend from 50 over 10 s: the curve scaled about its end, 50 to 100.
    {
        Scene scene;
        if (!scene.fReady)
            return;
        MilAnimationPrimitive rg[] = {scene.Cubic(0.0, 0.0f, 0.0f, 10.0f, 0.0f), scene.End(10.0, 100.0f)};
        CHECK_EQ(scene.Animate(10, 0, rg, 2, c_hVisual, MilAnimatedProperty::VisualOffsetX), S_OK);
        MILCMD_ANIMATION_SETHANDOFF handoff = {MilCmdAnimationSetHandoff, 10, MilAnimationHandoff::Blend,
                                               static_cast<UINT64>(scene.Ticks(10.0)), 0, 50.0f};
        CHECK_EQ(scene.Send(&handoff, sizeof(handoff)), S_OK);
        CMilVisual *pVisual = scene.Visual();
        scene.Frame(0.0);
        CHECK_NEAR(pVisual->m_layout.offsetX, 50.0f, 1e-3f);
        scene.Frame(5.0);
        CHECK_NEAR(pVisual->m_layout.offsetX, 75.0f, 1e-3f);
        scene.Frame(10.0);
        CHECK_NEAR(pVisual->m_layout.offsetX, 100.0f, 1e-3f);
    }

    // A curve that does not move (a constant 7, then 7): the distance fades out over the duration.
    {
        Scene scene;
        if (!scene.fReady)
            return;
        MilAnimationPrimitive rg[] = {scene.Cubic(0.0, 0.0f, 0.0f, 0.0f, 7.0f), scene.End(10.0, 7.0f)};
        CHECK_EQ(scene.Animate(10, 0, rg, 2, c_hVisual, MilAnimatedProperty::VisualOffsetX), S_OK);
        MILCMD_ANIMATION_SETHANDOFF handoff = {MilCmdAnimationSetHandoff, 10, MilAnimationHandoff::Blend,
                                               static_cast<UINT64>(scene.Ticks(4.0)), 0, 15.0f};
        CHECK_EQ(scene.Send(&handoff, sizeof(handoff)), S_OK);
        scene.Frame(1.0);
        CHECK_NEAR(scene.Visual()->m_layout.offsetX, 13.0f, 1e-3f);      // (1 - 1/4) * 8 + 7
        scene.Frame(5.0);
        CHECK_NEAR(scene.Visual()->m_layout.offsetX, 7.0f, 1e-3f);       // past the duration
    }

    // A source animation (10 t from time 0) gives the value at this one's begin time (3 s): 30. Offset: t + 30.
    {
        Scene scene;
        if (!scene.fReady)
            return;
        MilAnimationPrimitive rgSource[] = {scene.Cubic(0.0, 0.0f, 0.0f, 10.0f, 0.0f)};
        CHECK_EQ(scene.Animate(10, 0, rgSource, 1, 0, 0), S_OK);
        MilAnimationPrimitive rg[] = {scene.Cubic(0.0, 0.0f, 0.0f, 1.0f, 0.0f)};
        CHECK_EQ(scene.Animate(11, 1, rg, 1, c_hVisual, MilAnimatedProperty::VisualOffsetX), S_OK);
        MILCMD_ANIMATION_SETBEGINTIME begin = {MilCmdAnimationSetBeginTime, 11, c_qpcBegin + scene.Ticks(3.0)};
        CHECK_EQ(scene.Send(&begin, sizeof(begin)), S_OK);
        MILCMD_ANIMATION_SETHANDOFF handoff = {MilCmdAnimationSetHandoff, 11, MilAnimationHandoff::Offset, 0, 10, 0.0f,
                                               FALSE, 0, c_qpcBegin};
        CHECK_EQ(scene.Send(&handoff, sizeof(handoff)), S_OK);
        CMilAnimationDuce *pAnimation = scene.Animation(11);
        CHECK(pAnimation->m_pHandoffSource == scene.Animation(10));
        scene.Frame(4.0);
        CHECK_NEAR(scene.Visual()->m_layout.offsetX, 31.0f, 1e-3f);
        CHECK(pAnimation->m_pHandoffSource == nullptr);         // let go once its value is known
        CHECK_NEAR(pAnimation->m_handoffValue, 30.0f, 1e-3f);
        scene.Frame(5.0);
        CHECK_NEAR(scene.Visual()->m_layout.offsetX, 32.0f, 1e-3f);
    }

    // A source that began later gives nothing: the handoff value stays the command's.
    {
        Scene scene;
        if (!scene.fReady)
            return;
        MilAnimationPrimitive rgSource[] = {scene.Cubic(0.0, 0.0f, 0.0f, 10.0f, 0.0f)};
        CHECK_EQ(scene.Animate(10, 0, rgSource, 1, 0, 0), S_OK);
        MILCMD_ANIMATION_SETBEGINTIME later = {MilCmdAnimationSetBeginTime, 10, c_qpcBegin + scene.Ticks(1.0)};
        CHECK_EQ(scene.Send(&later, sizeof(later)), S_OK);
        MilAnimationPrimitive rg[] = {scene.Cubic(0.0, 0.0f, 0.0f, 1.0f, 0.0f)};
        CHECK_EQ(scene.Animate(11, 1, rg, 1, c_hVisual, MilAnimatedProperty::VisualOffsetX), S_OK);
        MILCMD_ANIMATION_SETHANDOFF handoff = {MilCmdAnimationSetHandoff, 11, MilAnimationHandoff::Offset, 0, 10, 5.0f};
        CHECK_EQ(scene.Send(&handoff, sizeof(handoff)), S_OK);
        scene.Frame(2.0);
        CHECK_NEAR(scene.Visual()->m_layout.offsetX, 7.0f, 1e-3f);
        CHECK(scene.Animation(11)->m_pHandoffSource != nullptr);
    }
}

// The application's notifications (10240's CoreUICallSend calls), posted to the channel the callback id came on: the
// handoff value once, at the first value; each time event once and in order, when the animation's time reaches it, in
// the frame it ends too. Cleared events, or no callback id: nothing.
TEST(Animation_Notifications)
{
    {
        Scene scene;
        if (!scene.fReady)
            return;
        MilAnimationPrimitive rg[] = {scene.Cubic(0.0, 0.0f, 0.0f, 10.0f, 0.0f), scene.End(2.0, 20.0f)};
        CHECK_EQ(scene.Animate(10, 0, rg, 2, c_hVisual, MilAnimatedProperty::VisualOffsetX), S_OK);
        const MilAnimationTimeEvent rgEvents[] = {{scene.Ticks(0.5), {0, 1}}, {scene.Ticks(1.5), {2, 3}}};
        Batch batch;
        MILCMD_ANIMATION_ADDTIMEEVENTS add = {MilCmdAnimationAddTimeEvents, 10};
        batch.AddWithData(&add, sizeof(add), rgEvents, sizeof(rgEvents));
        MILCMD_ANIMATION_SETCALLBACKID callback = {MilCmdAnimationSetCallbackId, 10, 7};
        batch.Add(&callback, sizeof(callback));
        CHECK_EQ(batch.Submit(scene.server), S_OK);
        const FakeChannel &channel = scene.server.channel;
        const UINT c = channel.m_cMessages;
        CHECK(c + 3 <= ARRAYSIZE(channel.m_rgMessages));
        if (c + 3 > ARRAYSIZE(channel.m_rgMessages))
            return;

        scene.Frame(0.0);
        CHECK_EQ(channel.m_cMessages, c + 1);
        const MIL_MESSAGE &handoff = channel.m_rgMessages[c];
        CHECK(handoff.type == MilMessageClass::AnimationHandoffValue);
        CHECK_EQ(handoff.animationHandoffValue.callbackId, 7u);
        CHECK_NEAR(handoff.animationHandoffValue.value, 0.0f, 0.0);
        scene.Frame(1.0);
        CHECK_EQ(channel.m_cMessages, c + 2);
        const MIL_MESSAGE &first = channel.m_rgMessages[c + 1];
        CHECK(first.type == MilMessageClass::AnimationTimeEvent);
        CHECK_EQ(first.animationTimeEvent.callbackId, 7u);
        CHECK(first.animationTimeEvent.rgValue[0] == 0 && first.animationTimeEvent.rgValue[1] == 1);
        scene.Frame(1.2);
        CHECK_EQ(channel.m_cMessages, c + 2);
        scene.Frame(2.5);
        CHECK_EQ(channel.m_cMessages, c + 3);
        CHECK(channel.m_rgMessages[c + 2].animationTimeEvent.rgValue[0] == 2);
        CHECK_EQ(scene.Running(), 0u);
    }

    {
        Scene scene;
        if (!scene.fReady)
            return;
        MilAnimationPrimitive rg[] = {scene.Cubic(0.0, 0.0f, 0.0f, 10.0f, 0.0f)};
        CHECK_EQ(scene.Animate(10, 0, rg, 1, c_hVisual, MilAnimatedProperty::VisualOffsetX), S_OK);
        CHECK_EQ(scene.Animate(11, 0, rg, 1, c_hVisual, MilAnimatedProperty::VisualOffsetY), S_OK);
        const MilAnimationTimeEvent event = {scene.Ticks(0.5), {0, 1}};
        Batch batch;
        MILCMD_ANIMATION_ADDTIMEEVENTS add = {MilCmdAnimationAddTimeEvents, 10};
        batch.AddWithData(&add, sizeof(add), &event, sizeof(event));
        MILCMD_ANIMATION_CLEARTIMEEVENTS clear = {MilCmdAnimationClearTimeEvents, 10};
        batch.Add(&clear, sizeof(clear));
        MILCMD_ANIMATION_SETCALLBACKID callback = {MilCmdAnimationSetCallbackId, 10, 7};
        batch.Add(&callback, sizeof(callback));
        add.handle = 11;
        batch.AddWithData(&add, sizeof(add), &event, sizeof(event));
        CHECK_EQ(batch.Submit(scene.server), S_OK);
        const UINT c = scene.server.channel.m_cMessages;
        scene.Frame(1.0);
        CHECK_EQ(scene.server.channel.m_cMessages, c + 1);      // 10's handoff value only
    }
}

// The manipulation transform's components (pulled forward from D5): the scale about the center, then the translation, as
// 10240's CManipulationTransform::CalculateMatrix composes them.
TEST(Animation_ManipulationTransformComponents)
{
    Server server;
    if (!server.fReady)
        return;
    Batch batch;
    batch.Create(1, TYPE_MANIPULATIONTRANSFORM);
    MILCMD_MANIPULATIONTRANSFORM_SETCOMPONENTS components = {MilCmdManipulationTransformSetComponents, 1,
                                                             {10.0f, 20.0f, 0.0f}, {0.0f, 0.0f, 0.0f},
                                                             {2.0f, 3.0f, 1.0f}, {5.0f, 5.0f, 0.0f}};
    batch.Add(&components, sizeof(components));
    CHECK_EQ(batch.Submit(server), S_OK);
    auto *pTransform = static_cast<CMilTransformDuce *>(server.Table()->GetResource(1, TYPE_MANIPULATIONTRANSFORM));
    const CMILMatrix *pMatrix = nullptr;
    CHECK(pTransform && SUCCEEDED(pTransform->GetMatrix(&pMatrix)) && pMatrix);
    if (!pMatrix)
        return;
    // (0, 0): (0 - 5) * 2 + 5 + 10 = 5, (0 - 5) * 3 + 5 + 20 = 10.
    CHECK_NEAR(pMatrix->m[0], 2.0f, 0.0);
    CHECK_NEAR(pMatrix->m[5], 3.0f, 0.0);
    CHECK_NEAR(pMatrix->m[12], 5.0f, 0.0);
    CHECK_NEAR(pMatrix->m[13], 10.0f, 0.0);
}

// D7e1: a scalar (10240's CScalar) sets its value into its bound properties in the frame after a new value or a new
// binding, then leaves the composition's list until the next one. A binding it lets go of gets the value once more.
TEST(Animation_Scalar)
{
    Scene scene;
    if (!scene.fReady)
        return;
    Batch batch;
    batch.Create(20, TYPE_SCALAR);
    MILCMD_SCALAR_SETVALUE value = {MilCmdScalarSetValue, 20, 7.5f};
    batch.Add(&value, sizeof(value));
    CHECK_EQ(batch.Submit(scene.server), S_OK);
    auto *pScalar = static_cast<CMilScalarDuce *>(scene.server.Table()->GetResource(20, TYPE_SCALAR));
    CMilVisual *pVisual = scene.Visual();
    CHECK(pScalar && pVisual);
    if (!pScalar || !pVisual)
        return;
    CHECK(pScalar->IsOfType(TYPE_BASEANIMATION) && !pScalar->IsOfType(TYPE_ANIMATION));
    CHECK_EQ(scene.Running(), 1u);
    scene.Frame(0.0);
    CHECK_EQ(scene.Running(), 0u);

    MILCMD_ANIMATION_ADDBINDING bind = {MilCmdAnimationAddBinding, 20, c_hVisual, MilAnimatedProperty::VisualOffsetX};
    CHECK_EQ(scene.Send(&bind, sizeof(bind)), S_OK);
    CHECK_EQ(scene.Running(), 1u);
    scene.Frame(0.1);
    CHECK_NEAR(pVisual->m_layout.offsetX, 7.5f, 0.0);
    CHECK_EQ(scene.Running(), 0u);

    CHECK_EQ(scene.Send(&value, sizeof(value)), S_OK);         // the same value: nothing to do
    CHECK_EQ(scene.Running(), 0u);
    value.value = -2.0f;
    CHECK_EQ(scene.Send(&value, sizeof(value)), S_OK);
    CHECK_EQ(scene.Running(), 1u);
    scene.Frame(0.2);
    CHECK_NEAR(pVisual->m_layout.offsetX, -2.0f, 0.0);

    // A new value, then the binding removed: the property gets it at the removal, and the scalar is out of the list.
    value.value = 4.0f;
    CHECK_EQ(scene.Send(&value, sizeof(value)), S_OK);
    MILCMD_ANIMATION_REMOVEBINDING unbind = {MilCmdAnimationRemoveBinding, 20, c_hVisual,
                                             MilAnimatedProperty::VisualOffsetX};
    CHECK_EQ(scene.Send(&unbind, sizeof(unbind)), S_OK);
    CHECK_NEAR(pVisual->m_layout.offsetX, 4.0f, 0.0);
    CHECK_EQ(pScalar->m_bindings.GetCount(), 0u);
    CHECK_EQ(scene.Running(), 0u);

    // Deleted with a value not yet set: set at the deletion (10240's ~CScalar).
    CHECK_EQ(scene.Send(&bind, sizeof(bind)), S_OK);
    scene.Frame(0.3);
    value.value = 9.0f;
    CHECK_EQ(scene.Send(&value, sizeof(value)), S_OK);
    MILCMD_CHANNEL_DELETERESOURCE del = {MilCmdChannelDeleteResource, 20, TYPE_SCALAR};
    CHECK_EQ(scene.Send(&del, sizeof(del)), S_OK);
    CHECK_NEAR(pVisual->m_layout.offsetX, 9.0f, 0.0);
    CHECK_EQ(scene.Running(), 0u);
}

// D7e1: an animation with a trigger (10240's CAnimationTrigger) waits for it: it begins when the trigger fires, at the
// trigger's time (0: the frame's). One given a trigger that has fired begins at that time. An unknown trigger is a
// malformed packet (BUG FIX: 10240 crashes), and a second trigger replaces the first.
TEST(Animation_Trigger)
{
    Scene scene;
    if (!scene.fReady)
        return;
    MilAnimationPrimitive rg[] = {scene.Cubic(0.0, 0.0f, 0.0f, 100.0f, 10.0f)};
    memcpy(scene.pPrimitives, rg, sizeof(rg));
    auto Triggered = [&](HMIL_RESOURCE h, HMIL_RESOURCE hTrigger, UINT property) {
        Batch batch;
        batch.Create(h, TYPE_ANIMATION);
        MILCMD_ANIMATION_SETTRIGGER trigger = {MilCmdAnimationSetTrigger, h, hTrigger};
        batch.Add(&trigger, sizeof(trigger));
        MILCMD_ANIMATION_SETPRIMITIVES primitives = {MilCmdAnimationSetPrimitives, h, c_hSection,
                                                     static_cast<UINT>(sizeof(rg)), 0};
        batch.Add(&primitives, sizeof(primitives));
        MILCMD_ANIMATION_ADDBINDING bind = {MilCmdAnimationAddBinding, h, c_hVisual, property};
        batch.Add(&bind, sizeof(bind));
        return batch.Submit(scene.server);
    };
    Batch batch;
    batch.Create(30, TYPE_ANIMATIONTRIGGER);
    batch.Create(31, TYPE_ANIMATIONTRIGGER);
    CHECK_EQ(batch.Submit(scene.server), S_OK);
    auto *pTrigger = static_cast<CMilAnimationTriggerDuce *>(scene.server.Table()->GetResource(30, TYPE_ANIMATIONTRIGGER));
    CMilVisual *pVisual = scene.Visual();
    CHECK(pTrigger && pVisual);
    if (!pTrigger || !pVisual)
        return;

    CHECK_EQ(Triggered(10, 30, MilAnimatedProperty::VisualOffsetX), S_OK);
    CHECK_EQ(pTrigger->m_animations.GetCount(), 1u);
    CHECK_EQ(scene.Running(), 0u);
    scene.Frame(1.0);
    CHECK_NEAR(pVisual->m_layout.offsetX, 0.0f, 0.0);
    MILCMD_ANIMATIONTRIGGER_TRIGGER fire = {MilCmdAnimationTriggerTrigger, 30, c_qpcBegin + scene.Ticks(1.0)};
    CHECK_EQ(scene.Send(&fire, sizeof(fire)), S_OK);
    CHECK_EQ(scene.Running(), 1u);
    scene.Frame(1.5);
    CHECK_NEAR(pVisual->m_layout.offsetX, 60.0f, 1e-3f);

    // A trigger that has fired: the animation begins at its time.
    CHECK_EQ(Triggered(11, 30, MilAnimatedProperty::VisualOffsetY), S_OK);
    CHECK_EQ(scene.Running(), 2u);
    scene.Frame(1.5);
    CHECK_NEAR(pVisual->m_layout.offsetY, 60.0f, 1e-3f);

    // Time 0: the frame's.
    CHECK_EQ(Triggered(12, 31, MilAnimatedProperty::VisualOffsetZ), S_OK);
    scene.SetTime(2.0);
    MILCMD_ANIMATIONTRIGGER_TRIGGER fireNow = {MilCmdAnimationTriggerTrigger, 31, 0};
    CHECK_EQ(scene.Send(&fireNow, sizeof(fireNow)), S_OK);
    scene.Frame(2.25);
    CHECK_NEAR(pVisual->m_layout.offsetZ, 35.0f, 1e-3f);

    // An unknown trigger; the same one again; another one, which takes the animation from the first one's list.
    MILCMD_ANIMATION_SETTRIGGER unknown = {MilCmdAnimationSetTrigger, 10, 99};
    CHECK_EQ(scene.Send(&unknown, sizeof(unknown)), UCEERR_MALFORMEDPACKET);
    MILCMD_ANIMATION_SETTRIGGER same = {MilCmdAnimationSetTrigger, 10, 30};
    CHECK_EQ(scene.Send(&same, sizeof(same)), S_OK);
    CHECK_EQ(pTrigger->m_animations.GetCount(), 2u);
    MILCMD_ANIMATION_SETTRIGGER other = {MilCmdAnimationSetTrigger, 10, 31};
    CHECK_EQ(scene.Send(&other, sizeof(other)), S_OK);
    CHECK_EQ(pTrigger->m_animations.GetCount(), 1u);
    CHECK(scene.Animation(10)->m_pTrigger != pTrigger);

    // The trigger deleted first: the animation keeps it (a reference); the animation deleted: out of its list.
    MILCMD_CHANNEL_DELETERESOURCE delTrigger = {MilCmdChannelDeleteResource, 30, TYPE_ANIMATIONTRIGGER};
    CHECK_EQ(scene.Send(&delTrigger, sizeof(delTrigger)), S_OK);
    CHECK(scene.Animation(11)->m_pTrigger == pTrigger);
    MILCMD_CHANNEL_DELETERESOURCE delAnimation = {MilCmdChannelDeleteResource, 11, TYPE_ANIMATION};
    CHECK_EQ(scene.Send(&delAnimation, sizeof(delAnimation)), S_OK);
}

// D7e1: a property bag (10240's CPropertyBag): typed values by the application's id. Adding an id twice, changing a
// missing one, changing one to another type, and an update that is neither: refused, with 10240's results. A scalar or
// an animation bound to a bag changes its value.
TEST(Animation_PropertyBag)
{
    Scene scene;
    if (!scene.fReady)
        return;
    struct Vector3Command
    {
        MILCMD_PROPERTYBAG_SETPROPERTY header;
        float rgf[3];
    };
    struct ScalarCommand
    {
        MILCMD_PROPERTYBAG_SETPROPERTY header;
        float value;
    };
    struct Vector2Command
    {
        MILCMD_PROPERTYBAG_SETPROPERTY header;
        float rgf[2];
    };
    Batch batch;
    batch.Create(40, TYPE_PROPERTYBAG);
    ScalarCommand scalar = {{MilCmdPropertyBagSetScalarProperty, 40, 1, MilPropertyBagUpdate::Add}, 2.5f};
    batch.Add(&scalar, sizeof(scalar));
    Vector3Command vector = {{MilCmdPropertyBagSetVector3Property, 40, 2, MilPropertyBagUpdate::Add}, {1.0f, 2.0f, 3.0f}};
    batch.Add(&vector, sizeof(vector));
    CHECK_EQ(batch.Submit(scene.server), S_OK);
    auto *pBag = static_cast<CMilPropertyBagDuce *>(scene.server.Table()->GetResource(40, TYPE_PROPERTYBAG));
    CHECK(pBag != nullptr);
    if (!pBag)
        return;
    CHECK_EQ(pBag->m_properties.GetCount(), 2u);

    CMilExpressionValue value;
    CHECK_EQ(MilProperties::Get(pBag, TYPE_PROPERTYBAG, 2, &value), S_OK);
    CHECK(value.fValid && value.type == MilExpressionType::Vector3);
    CHECK(value.rgf[0] == 1.0f && value.rgf[1] == 2.0f && value.rgf[2] == 3.0f);
    CHECK_EQ(MilProperties::Get(pBag, TYPE_PROPERTYBAG, 3, &value), HRESULT_FROM_WIN32(ERROR_NOT_FOUND));

    CHECK_EQ(scene.Send(&scalar, sizeof(scalar)), E_UNEXPECTED);
    scalar.header.update = MilPropertyBagUpdate::Change;
    scalar.header.property = 3;
    CHECK_EQ(scene.Send(&scalar, sizeof(scalar)), HRESULT_FROM_WIN32(ERROR_NOT_FOUND));
    Vector2Command vector2 = {{MilCmdPropertyBagSetVector2Property, 40, 1, MilPropertyBagUpdate::Change}, {0.0f, 0.0f}};
    CHECK_EQ(scene.Send(&vector2, sizeof(vector2)), E_INVALIDARG);
    scalar.header.property = 1;
    scalar.header.update = 2;
    CHECK_EQ(scene.Send(&scalar, sizeof(scalar)), E_INVALIDARG);
    scalar.header.update = MilPropertyBagUpdate::Change;
    scalar.value = -1.0f;
    CHECK_EQ(scene.Send(&scalar, sizeof(scalar)), S_OK);
    CHECK_EQ(MilProperties::Get(pBag, TYPE_PROPERTYBAG, 1, &value), S_OK);
    CHECK(value.type == MilExpressionType::Scalar && value.rgf[0] == -1.0f);

    // A scalar bound to property 1 changes it; an animation bound to property 2 (a vector3) is refused there and leaves
    // it.
    Batch bound;
    bound.Create(20, TYPE_SCALAR);
    MILCMD_SCALAR_SETVALUE set = {MilCmdScalarSetValue, 20, 6.0f};
    bound.Add(&set, sizeof(set));
    MILCMD_ANIMATION_ADDBINDING bind = {MilCmdAnimationAddBinding, 20, 40, 1};
    bound.Add(&bind, sizeof(bind));
    CHECK_EQ(bound.Submit(scene.server), S_OK);
    MilAnimationPrimitive rg[] = {scene.Cubic(0.0, 0.0f, 0.0f, 0.0f, 8.0f)};
    CHECK_EQ(scene.Animate(10, 0, rg, 1, 40, 2), S_OK);
    scene.Frame(0.5);
    CHECK_EQ(MilProperties::Get(pBag, TYPE_PROPERTYBAG, 1, &value), S_OK);
    CHECK(value.rgf[0] == 6.0f);
    CHECK_EQ(MilProperties::Get(pBag, TYPE_PROPERTYBAG, 2, &value), S_OK);
    CHECK(value.type == MilExpressionType::Vector3 && value.rgf[0] == 1.0f);
}

// D7e1: the typed properties (10240's CResource::SetProperty with a type, and IExpressionSource): a visual's offset and
// size as vectors, a 3D transform of components' vectors and matrix, a manipulation transform's vector3s and matrix,
// a 3D matrix transform's floats; and the values each source gives back.
TEST(Animation_TypedProperties)
{
    Server server;
    if (!server.fReady)
        return;
    Batch batch;
    batch.Create(1, TYPE_VISUAL);
    batch.Create(2, TYPE_COMPONENTTRANSFORM3D);
    batch.Create(3, TYPE_MANIPULATIONTRANSFORM);
    batch.Create(4, TYPE_MATRIXTRANSFORM3D);
    batch.Create(5, TYPE_RECTANGLEGEOMETRY);
    batch.Create(6, TYPE_TRANSLATETRANSFORM3D);
    batch.Create(7, TYPE_ROTATETRANSFORM3D);
    batch.Create(8, TYPE_EFFECTGROUP);
    CHECK_EQ(batch.Submit(server), S_OK);
    auto Get = [&](HMIL_RESOURCE h, MIL_RESOURCE_TYPE type) { return server.Table()->GetResource(h, type); };
    auto *pVisual = static_cast<CMilVisual *>(Get(1, TYPE_VISUAL));
    auto *pComponent = static_cast<CMilComponentTransform3DDuce *>(Get(2, TYPE_COMPONENTTRANSFORM3D));
    auto *pManipulation = static_cast<CMilManipulationTransformDuce *>(Get(3, TYPE_MANIPULATIONTRANSFORM));
    auto *pMatrix3D = static_cast<CMilMatrixTransform3DDuce *>(Get(4, TYPE_MATRIXTRANSFORM3D));
    CMilSlaveResource *pRectangle = Get(5, TYPE_RECTANGLEGEOMETRY);
    CMilSlaveResource *pTranslate = Get(6, TYPE_TRANSLATETRANSFORM3D);
    CMilSlaveResource *pRotate = Get(7, TYPE_ROTATETRANSFORM3D);
    CMilSlaveResource *pEffectGroup = Get(8, TYPE_EFFECTGROUP);
    CHECK(pVisual && pComponent && pManipulation && pMatrix3D && pRectangle && pTranslate && pRotate && pEffectGroup);
    if (!pVisual || !pComponent || !pManipulation || !pMatrix3D || !pRectangle || !pTranslate || !pRotate ||
        !pEffectGroup)
        return;
    CMilExpressionValue value;
    const float rgf[16] = {1.0f, 2.0f, 3.0f, 4.0f, 5.0f, 6.0f, 7.0f, 8.0f,
                           9.0f, 10.0f, 11.0f, 12.0f, 13.0f, 14.0f, 15.0f, 16.0f};

    // The visual: a vector2 size, a vector3 offset, a float opacity; a vector3 size refused.
    namespace P = MilAnimatedProperty;
    namespace E = MilExpressionType;
    CHECK_EQ(MilProperties::Set(pVisual, TYPE_VISUAL, P::VisualSize, E::Vector2, rgf + 4), S_OK);
    CHECK_EQ(MilProperties::Set(pVisual, TYPE_VISUAL, P::VisualOffset, E::Vector3, rgf), S_OK);
    const float half = 0.5f;
    CHECK_EQ(MilProperties::Set(pVisual, TYPE_VISUAL, P::VisualOpacity, E::Scalar, &half), S_OK);
    CHECK_EQ(MilProperties::Set(pVisual, TYPE_VISUAL, P::VisualSize, E::Vector3, rgf), E_INVALIDARG);
    CHECK(pVisual->m_layout.offsetX == 1.0f && pVisual->m_layout.offsetY == 2.0f && pVisual->m_layout.offsetZ == 3.0f);
    CHECK(pVisual->m_layout.width == 5.0f && pVisual->m_layout.height == 6.0f);
    CHECK_EQ(MilProperties::Get(pVisual, TYPE_VISUAL, P::VisualSize, &value), S_OK);
    CHECK(value.type == E::Vector2 && value.rgf[0] == 5.0f && value.rgf[1] == 6.0f);
    CHECK_EQ(MilProperties::Get(pVisual, TYPE_VISUAL, P::VisualOffset, &value), S_OK);
    CHECK(value.type == E::Vector3 && value.rgf[2] == 3.0f);
    CHECK_EQ(MilProperties::Get(pVisual, TYPE_VISUAL, P::VisualOpacity, &value), S_OK);
    CHECK(value.type == E::Scalar && value.rgf[0] == 0.5f);

    // The 3D transform of components: vectors, a quaternion, the matrix.
    CHECK_EQ(MilProperties::Set(pComponent, TYPE_COMPONENTTRANSFORM3D, P::ComponentScale, E::Vector3, rgf + 1), S_OK);
    CHECK_EQ(MilProperties::Set(pComponent, TYPE_COMPONENTTRANSFORM3D, P::ComponentOrientation, E::Vector4, rgf), S_OK);
    CHECK_EQ(MilProperties::Set(pComponent, TYPE_COMPONENTTRANSFORM3D, P::ComponentMatrix, E::Matrix4x4, rgf), S_OK);
    CHECK_EQ(MilProperties::Set(pComponent, TYPE_COMPONENTTRANSFORM3D, P::ComponentScale, E::Vector2, rgf), E_INVALIDARG);
    CHECK(pComponent->m_rgScale[0] == 2.0 && pComponent->m_rgScale[2] == 4.0);
    CHECK(pComponent->m_rgOrientation[3] == 4.0);
    CHECK(memcmp(pComponent->m_matrix.m, rgf, sizeof(rgf)) == 0);
    CHECK_EQ(MilProperties::Get(pComponent, TYPE_COMPONENTTRANSFORM3D, P::ComponentScale, &value), S_OK);
    CHECK(value.type == E::Vector3 && value.rgf[0] == 2.0f && value.rgf[2] == 4.0f);
    CHECK_EQ(MilProperties::Get(pComponent, TYPE_COMPONENTTRANSFORM3D, P::ComponentMatrix, &value), S_OK);
    CHECK(value.type == E::Matrix4x4 && value.rgf[15] == 16.0f);

    // The manipulation transform: vector3s only; the matrix it makes.
    const float rgTranslation[3] = {10.0f, 20.0f, 0.0f};
    CHECK_EQ(MilProperties::Set(pManipulation, TYPE_MANIPULATIONTRANSFORM, P::ManipulationTranslation, E::Vector3,
                                rgTranslation), S_OK);
    CHECK_EQ(MilProperties::Set(pManipulation, TYPE_MANIPULATIONTRANSFORM, P::ManipulationTranslation, E::Scalar, rgf),
             E_INVALIDARG);
    CHECK_EQ(MilProperties::Get(pManipulation, TYPE_MANIPULATIONTRANSFORM, P::ManipulationTranslation, &value), S_OK);
    CHECK(value.type == E::Vector3 && value.rgf[1] == 20.0f);
    CHECK_EQ(MilProperties::Get(pManipulation, TYPE_MANIPULATIONTRANSFORM, P::ManipulationMatrix, &value), S_OK);
    CHECK(value.type == E::Matrix4x4 && value.rgf[0] == 1.0f && value.rgf[12] == 10.0f && value.rgf[13] == 20.0f);

    // The 3D matrix transform: its 16 floats; a 17th refused.
    CHECK_EQ(MilProperties::Set(pMatrix3D, TYPE_MATRIXTRANSFORM3D, P::Matrix3DM44, E::Scalar, rgf + 1), S_OK);
    CHECK_EQ(MilProperties::Set(pMatrix3D, TYPE_MATRIXTRANSFORM3D, P::Matrix3DM44 + 1, E::Scalar, rgf), E_INVALIDARG);
    CHECK(pMatrix3D->m_matrix.m[15] == 2.0f);

    // A rectangle's right edge, a 3D translation, a 3D rotation's angle; a source without values.
    CHECK_EQ(MilProperties::Set(pRectangle, TYPE_RECTANGLEGEOMETRY, P::RectangleRight, E::Scalar, rgf + 4), S_OK);
    CHECK_EQ(MilProperties::Get(pRectangle, TYPE_RECTANGLEGEOMETRY, P::RectangleRight, &value), S_OK);
    CHECK(value.type == E::Scalar && value.rgf[0] == 5.0f);
    CHECK_EQ(MilProperties::Get(pRectangle, TYPE_RECTANGLEGEOMETRY, P::RectangleRadiusLast + 1, &value), E_INVALIDARG);
    // ... its position and its size, vector2s: moving it keeps its size.
    CHECK_EQ(MilProperties::Set(pRectangle, TYPE_RECTANGLEGEOMETRY, P::RectangleSize, E::Vector2, rgf + 6), S_OK);
    CHECK_EQ(MilProperties::Set(pRectangle, TYPE_RECTANGLEGEOMETRY, P::RectangleOffset, E::Vector2, rgf), S_OK);
    CHECK_EQ(MilProperties::Set(pRectangle, TYPE_RECTANGLEGEOMETRY, P::RectangleRight, E::Vector2, rgf), E_INVALIDARG);
    CHECK_EQ(MilProperties::Get(pRectangle, TYPE_RECTANGLEGEOMETRY, P::RectangleSize, &value), S_OK);
    CHECK(value.type == E::Vector2 && value.rgf[0] == 7.0f && value.rgf[1] == 8.0f);
    CHECK_EQ(MilProperties::Get(pRectangle, TYPE_RECTANGLEGEOMETRY, P::RectangleRight, &value), S_OK);
    CHECK(value.type == E::Scalar && value.rgf[0] == 8.0f);
    CHECK_EQ(MilProperties::Set(pTranslate, TYPE_TRANSLATETRANSFORM3D, P::Translate3DY, E::Scalar, rgf + 6), S_OK);
    CHECK_EQ(MilProperties::Get(pTranslate, TYPE_TRANSLATETRANSFORM3D, P::Translate3DY, &value), S_OK);
    CHECK(value.rgf[0] == 7.0f);
    CHECK_EQ(MilProperties::Set(pRotate, TYPE_ROTATETRANSFORM3D, P::Rotate3DAngle, E::Scalar, rgf + 8), S_OK);
    CHECK_EQ(MilProperties::Get(pRotate, TYPE_ROTATETRANSFORM3D, P::Rotate3DAngle, &value), S_OK);
    CHECK(value.rgf[0] == 9.0f);
    CHECK_EQ(MilProperties::Get(pEffectGroup, TYPE_EFFECTGROUP, 0, &value), E_INVALIDARG);
}

// OpenDWM's expressions and keyframe animations (docs/CMilBaseExpressionDuce.md, ../docs/dcomp-plan.md D7e2-D7e4), as
// 10240's dwmcore runs them: the value stack's operators; programs of nodes, their references and cache, targets and
// masks; keyframes over time with their curves, delays, iterations, pauses and stop behaviors; and the notifications of
// both and of a visual's properties. The frames are run by hand: the composition's frame time, then the animations and
// the expressions, in its animate pass's order.

#include "Test.h"
#include "ServerHarness.h"
#include "CMilExpressionDuce.h"
#include "CMilExpressionValue.h"
#include "CMilExpressionValueStack.h"
#include "CMilInteractionTrackerDuce.h"
#include "CMilKeyframeAnimationDuce.h"
#include "KeyframeInterpolation.h"
#include "CMilPropertyBagDuce.h"
#include "CMilVisual.h"
#include "MilProperties.h"

#include <math.h>
#include <string.h>

using namespace TestServer;

namespace
{
namespace E = MilExpressionType;
namespace Op = MilExpressionOp;

const HMIL_RESOURCE c_hSection = 1;     // the programs and keyframes
const HMIL_RESOURCE c_hCache = 2;       // the expressions' caches
const HMIL_RESOURCE c_hVisual = 3;
const HMIL_RESOURCE c_hBag = 4;         // properties 1 and 2 scalars, 3 a vector3, all 0 at first
const UINT c_cbSection = 4096;
const UINT c_cbEntry = 72;              // a cache entry's room: {type, 16 floats}
const UINT64 c_qpcBegin = 1000000000;   // time 0 of the scene

bool IsNaN(float value)
{
    return value != value;
}

// A program: nodes, each an operator and its operands (MilExpressionOp).
struct Program
{
    BYTE rgb[512];
    UINT cb = 0;

    Program &Bytes(const void *pv, UINT c)
    {
        memcpy(rgb + cb, pv, c);
        cb += c;
        return *this;
    }
    Program &Node(UINT op) { return Bytes(&op, sizeof(op)); }
    Program &Constant(UINT op, const float *pf, UINT c) { return Node(op).Bytes(pf, c * sizeof(float)); }
    Program &Scalar(float value) { return Constant(Op::Scalar, &value, 1); }
    Program &Reference(HMIL_RESOURCE h, UINT property, UINT kind, UINT ibCache)
    {
        MilExpressionReferenceNode node = {Op::Reference, h, property, {}, kind, ibCache};
        return Bytes(&node, sizeof(node));
    }
    // A 16-byte node: the swizzle's first 12 bytes (a vector's indices are in its byte 8).
    Program &Swizzle(BYTE cIndices, BYTE indices)
    {
        MilExpressionSwizzle swizzle = {};
        swizzle.cIndices = cIndices;
        swizzle.kind = MilExpressionMaskKind::Vector;
        swizzle.data = indices;
        return Node(Op::Swizzle).Bytes(&swizzle, 12);
    }
};

MilKeyframe Keyframe(float time, UINT kind, float v0, float v1 = 0.0f, float v2 = 0.0f)
{
    MilKeyframe keyframe = {};
    keyframe.time = time;
    keyframe.valueKind = kind;
    keyframe.rgf[0] = v0;
    keyframe.rgf[1] = v1;
    keyframe.rgf[2] = v2;
    return keyframe;
}

// A scene: two sections (programs and keyframes; caches), a visual, a property bag, and frames at seconds from
// c_qpcBegin.
struct Scene
{
    Server server;
    HANDLE rghSection[2] = {};
    BYTE *rgpb[2] = {};
    INT64 frequency = 1;
    bool fReady = false;

    struct ScalarProperty
    {
        MILCMD_PROPERTYBAG_SETPROPERTY header;
        float value;
    };
    struct Vector3Property
    {
        MILCMD_PROPERTYBAG_SETPROPERTY header;
        float rgf[3];
    };

    Scene()
    {
        if (!server.fReady)
            return;
        frequency = server.pComposition->m_qpcFrequency.QuadPart;
        SetTime(0.0);
        Batch batch;
        for (UINT i = 0; i < 2; ++i)
        {
            rghSection[i] = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, c_cbSection, nullptr);
            if (rghSection[i])
                rgpb[i] = static_cast<BYTE *>(MapViewOfFile(rghSection[i], FILE_MAP_WRITE, 0, 0, c_cbSection));
            CHECK(rgpb[i] != nullptr);
            if (!rgpb[i])
                return;
            batch.Create(c_hSection + i, TYPE_SHAREDSECTION);
            MILCMD_SHAREDSECTION section = {MilCmdSharedSection, c_hSection + i,
                                            reinterpret_cast<UINT64>(rghSection[i]), c_cbSection};
            batch.Add(&section, sizeof(section));
        }
        batch.Create(c_hVisual, TYPE_VISUAL);
        batch.Create(c_hBag, TYPE_PROPERTYBAG);
        ScalarProperty scalar = {{MilCmdPropertyBagSetScalarProperty, c_hBag, 1, MilPropertyBagUpdate::Add}, 0.0f};
        batch.Add(&scalar, sizeof(scalar));
        scalar.header.property = 2;
        batch.Add(&scalar, sizeof(scalar));
        Vector3Property vector = {{MilCmdPropertyBagSetVector3Property, c_hBag, 3, MilPropertyBagUpdate::Add}, {}};
        batch.Add(&vector, sizeof(vector));
        CHECK_EQ(batch.Submit(server), S_OK);
        fReady = true;
    }

    ~Scene()
    {
        for (UINT i = 0; i < 2; ++i)
        {
            if (rgpb[i])
                UnmapViewOfFile(rgpb[i]);
            if (rghSection[i])
                CloseHandle(rghSection[i]);
        }
    }

    INT64 Ticks(double seconds) const { return static_cast<INT64>(seconds * static_cast<double>(frequency)); }
    void SetTime(double seconds) { server.pComposition->SetFrameTime(c_qpcBegin + Ticks(seconds)); }
    void Frame(double seconds)
    {
        SetTime(seconds);
        server.pComposition->UpdateAnimations();       // UpdateAnimateResources' order
        server.pComposition->GetExpressionManager()->Update(server.pComposition);
    }

    HRESULT Send(const void *pvCommand, UINT cbCommand)
    {
        Batch batch;
        batch.Add(pvCommand, cbCommand);
        return batch.Submit(server);
    }

    // Expression h: the program at ib of the first section, its value's type; with cache entries, the cache at ibCache
    // of the second.
    HRESULT Expression(HMIL_RESOURCE h, const Program &program, UINT ib, UINT outputType, UINT cCacheEntries = 0,
                       UINT ibCache = 0, bool fRecompute = true, bool fClearCache = true)
    {
        memcpy(rgpb[0] + ib, program.rgb, program.cb);
        Batch batch;
        batch.Create(h, TYPE_EXPRESSION);
        MILCMD_EXPRESSION_SETNODESINFO nodes = {MilCmdExpressionSetNodesInfo, h, c_hSection, program.cb, ib, 8,
                                                cCacheEntries ? c_hCache : 0, cCacheEntries * c_cbEntry, ibCache,
                                                fClearCache, cCacheEntries, fRecompute, outputType};
        batch.Add(&nodes, sizeof(nodes));
        return batch.Submit(server);
    }

    // Keyframe animation h: the keyframes at ib of the first section.
    HRESULT Keyframes(HMIL_RESOURCE h, UINT valueType, const MilKeyframe *rg, UINT c, UINT ib, float delay = 0.0f,
                      INT iterations = 0, UINT stopBehavior = MilKeyframeStopBehavior::LeaveCurrentValue)
    {
        memcpy(rgpb[0] + ib, rg, c * sizeof(MilKeyframe));
        Batch batch;
        batch.Create(h, TYPE_KEYFRAMEANIMATION);
        MILCMD_KEYFRAMEANIMATION_SETKEYFRAMEDATA data = {MilCmdKeyframeAnimationSetKeyframeData, h, valueType, c,
                                                         c_hSection, ib, c * static_cast<UINT>(sizeof(MilKeyframe)),
                                                         delay, iterations, stopBehavior};
        batch.Add(&data, sizeof(data));
        return batch.Submit(server);
    }

    // 19041's keyframe animation h of a visual's opacity, from ibKeyframes of the first section; data's playing fields.
    HRESULT Keyframes19041(HMIL_RESOURCE h, const MilKeyframe *rg, UINT c, UINT ib,
                           MILCMD_KEYFRAMEANIMATION_SETKEYFRAMEDATA19041 data)
    {
        memcpy(rgpb[0] + ib, rg, c * sizeof(MilKeyframe));
        Batch batch;
        batch.Create(h, TYPE_KEYFRAMEANIMATION);
        MILCMD_BASEEXPRESSION_SETTARGET19041 target = {MilCmdBaseExpressionSetTarget19041, h, 1, c_hVisual,
                                                       MilAnimatedProperty::VisualOpacity, 0, 0, 0, E::Scalar};
        batch.Add(&target, sizeof(target));
        data.type = MilCmdKeyframeAnimationSetKeyframeData19041;
        data.handle = h;
        data.cKeyframes = c;
        data.hSection = c_hSection;
        data.ibKeyframes = ib;
        data.cbKeyframes = c * static_cast<UINT>(sizeof(MilKeyframe));
        batch.Add(&data, sizeof(data));
        return batch.Submit(server);
    }
    HRESULT SetFloat(MILCMD command, HMIL_RESOURCE h, float value)
    {
        MILCMD_KEYFRAMEANIMATION_SETFLOAT set = {static_cast<UINT>(command), h, value};
        return Send(&set, sizeof(set));
    }

    HRESULT Playback(HMIL_RESOURCE h, UINT state, double seconds)
    {
        MILCMD_KEYFRAMEANIMATION_UPDATEPLAYBACKSTATE playback = {MilCmdKeyframeAnimationUpdatePlaybackState, h, state,
                                                                 c_qpcBegin + Ticks(seconds), FALSE};
        return Send(&playback, sizeof(playback));
    }

    // The expression's value into the target's property (none: 0), with a mask of the target's floats.
    HRESULT Target(HMIL_RESOURCE h, HMIL_RESOURCE hTarget, UINT property, USHORT cMask = 0,
                   USHORT maskKind = MilExpressionMaskKind::Vector, UINT64 maskData = 0)
    {
        MILCMD_BASEEXPRESSION_SETTARGET target = {MilCmdBaseExpressionSetTarget, h, hTarget != 0, hTarget, property,
                                                  maskData, cMask, maskKind};
        return Send(&target, sizeof(target));
    }

    HRESULT Callback(HMIL_RESOURCE h, UINT callbackId)
    {
        MILCMD_NOTIFICATIONRESOURCE_SETCALLBACKID callback = {MilCmdNotificationResourceSetCallbackId, h, callbackId};
        return Send(&callback, sizeof(callback));
    }

    HRESULT SetBagScalar(UINT property, float value)
    {
        ScalarProperty scalar = {{MilCmdPropertyBagSetScalarProperty, c_hBag, property, MilPropertyBagUpdate::Change},
                                 value};
        return Send(&scalar, sizeof(scalar));
    }

    CMilExpressionValue Bag(UINT property)
    {
        CMilExpressionValue value;
        CMilSlaveResource *pBag = server.Table()->GetResource(c_hBag, TYPE_PROPERTYBAG);
        CHECK_EQ(MilProperties::Get(pBag, TYPE_PROPERTYBAG, property, &value), S_OK);
        return value;
    }
    float BagScalar(UINT property) { return Bag(property).rgf[0]; }

    CMilVisual *Visual() { return static_cast<CMilVisual *>(server.Table()->GetResource(c_hVisual, TYPE_VISUAL)); }
    UINT StackDepth() { return server.pComposition->GetExpressionManager()->GetStack()->GetDepth(); }
    bool Playing() { return server.pComposition->GetExpressionManager()->IsPlaying(); }
};
}

// The value stack's operators, 10240's CExpressionValueStack: componentwise on two values of a type (the lower one with
// the top one), scalars' remainders, minimums, maximums and clamps (a NaN on top wins), scales, transforms of row
// vectors, values made of scalars, matrices made of vectors, and swizzles. A refused operator leaves the stack.
TEST(Expression_ValueStack)
{
    CMilExpressionValueStack stack;
    const float a[4] = {1.0f, 2.0f, 3.0f, 4.0f};
    const float b[4] = {3.0f, 5.0f, -2.0f, 0.5f};
    auto Scalar = [&](float value) { CHECK_EQ(stack.PushValue(E::Scalar, &value), S_OK); };
    auto Vector3 = [&](float x, float y, float z) {
        const float rgf[3] = {x, y, z};
        CHECK_EQ(stack.PushValue(E::Vector3, rgf), S_OK);
    };
    auto Is = [&](UINT type, float v0, float v1 = 0.0f, float v2 = 0.0f, float v3 = 0.0f) {
        const CMilExpressionValue &top = stack.Top();
        const float rgf[4] = {v0, v1, v2, v3};
        UINT c = GetExpressionTypeChannelCount(type);
        bool fSame = top.type == type;
        for (UINT i = 0; i < c && i < 4; ++i)
            fSame = fSame && (top.rgf[i] == rgf[i] || (top.rgf[i] - rgf[i]) * (top.rgf[i] - rgf[i]) < 1e-10f);
        return fSame;
    };

    CHECK_EQ(stack.PushValue(E::Vector2, a), S_OK);
    CHECK_EQ(stack.PushValue(E::Vector2, b), S_OK);
    CHECK_EQ(stack.Subtract(), S_OK);
    CHECK_EQ(stack.GetDepth(), 1u);
    CHECK(Is(E::Vector2, -2.0f, -3.0f));
    CHECK_EQ(stack.Negate(), S_OK);
    CHECK(Is(E::Vector2, 2.0f, 3.0f));
    CHECK_EQ(stack.PushValue(E::Vector2, b), S_OK);
    CHECK_EQ(stack.Multiply(), S_OK);
    CHECK(Is(E::Vector2, 6.0f, 15.0f));
    CHECK_EQ(stack.PushValue(E::Vector2, b), S_OK);
    CHECK_EQ(stack.Divide(), S_OK);
    CHECK(Is(E::Vector2, 2.0f, 3.0f));
    CHECK_EQ(stack.PushValue(E::Vector4, b), S_OK);
    CHECK_EQ(stack.Absolute(), S_OK);
    CHECK(Is(E::Vector4, 3.0f, 5.0f, 2.0f, 0.5f));
    stack.Pop();
    CHECK_EQ(stack.PushValue(E::Vector3, a), S_OK);
    CHECK_EQ(stack.Add(), E_FAIL);
    CHECK_EQ(stack.GetDepth(), 2u);
    stack.Pop();
    const float zero[2] = {1.0f, 0.0f};
    CHECK_EQ(stack.PushValue(E::Vector2, zero), S_OK);
    CHECK_EQ(stack.Divide(), E_FAIL);
    CHECK_EQ(stack.GetDepth(), 2u);
    stack.SetDepth(0);
    CHECK_EQ(stack.Add(), E_FAIL);

    auto Binary = [&](HRESULT (CMilExpressionValueStack::*pfn)(), float x, float y, float *pResult) {
        stack.SetDepth(0);
        Scalar(x);
        Scalar(y);
        HRESULT hr = (stack.*pfn)();
        *pResult = stack.Top().rgf[0];
        return hr;
    };
    const float nan = sqrtf(-1.0f);
    float r = 0.0f;
    CHECK(Binary(&CMilExpressionValueStack::Modulus, -1.0f, 3.0f, &r) == S_OK && r == 2.0f);
    CHECK(Binary(&CMilExpressionValueStack::Modulus, 7.0f, 3.0f, &r) == S_OK && r == 1.0f);
    CHECK_EQ(Binary(&CMilExpressionValueStack::Modulus, 7.0f, 0.0f, &r), E_FAIL);
    CHECK_EQ(Binary(&CMilExpressionValueStack::Modulus, 7.0f, -2.0f, &r), E_FAIL);
    CHECK(Binary(&CMilExpressionValueStack::Modulus, 7.0f, nan, &r) == S_OK && IsNaN(r));
    CHECK(Binary(&CMilExpressionValueStack::Min, 2.0f, 5.0f, &r) == S_OK && r == 2.0f);
    CHECK(Binary(&CMilExpressionValueStack::Min, 5.0f, 2.0f, &r) == S_OK && r == 2.0f);
    CHECK(Binary(&CMilExpressionValueStack::Min, 2.0f, nan, &r) == S_OK && IsNaN(r));
    CHECK(Binary(&CMilExpressionValueStack::Max, 2.0f, 5.0f, &r) == S_OK && r == 5.0f);
    CHECK(Binary(&CMilExpressionValueStack::Max, 5.0f, 2.0f, &r) == S_OK && r == 5.0f);
    CHECK(Binary(&CMilExpressionValueStack::Max, 2.0f, nan, &r) == S_OK && IsNaN(r));
    stack.SetDepth(0);
    Scalar(5.0f);
    Scalar(0.0f);
    Scalar(3.0f);
    CHECK_EQ(stack.Clamp(), S_OK);
    CHECK(stack.GetDepth() == 1 && Is(E::Scalar, 3.0f));
    Scalar(-1.0f);
    Scalar(0.0f);
    Scalar(3.0f);
    CHECK_EQ(stack.Clamp(), S_OK);
    CHECK(Is(E::Scalar, 0.0f));

    // Scale: any value by the scalar on top.
    stack.SetDepth(0);
    Vector3(1.0f, 2.0f, 3.0f);
    Scalar(2.0f);
    CHECK_EQ(stack.Scale(), S_OK);
    CHECK(Is(E::Vector3, 2.0f, 4.0f, 6.0f));
    Vector3(1.0f, 1.0f, 1.0f);
    CHECK_EQ(stack.Scale(), E_FAIL);

    // Transform: a vector2 by a 3x2 matrix, a vector4 by a 4x4 one; another value stays and the matrix goes.
    stack.SetDepth(0);
    const float rgVector2[2] = {1.0f, 2.0f};
    const float rgMatrix[6] = {2.0f, 0.0f, 0.0f, 3.0f, 10.0f, 20.0f};
    CHECK_EQ(stack.PushValue(E::Vector2, rgVector2), S_OK);
    CHECK_EQ(stack.PushValue(E::Matrix3x2, rgMatrix), S_OK);
    CHECK_EQ(stack.Transform(), S_OK);
    CHECK(stack.GetDepth() == 1 && Is(E::Vector2, 12.0f, 26.0f));
    Vector3(1.0f, 2.0f, 3.0f);
    CHECK_EQ(stack.PushValue(E::Matrix3x2, rgMatrix), S_OK);
    CHECK_EQ(stack.Transform(), S_OK);
    CHECK(stack.GetDepth() == 2 && Is(E::Vector3, 1.0f, 2.0f, 3.0f));

    // Values of scalars, the first one lowest; matrices of a vector3 (translation, scale) or an axis and an angle in
    // degrees. The product of two 4x4 matrices is the lower one's, then the top one's.
    stack.SetDepth(0);
    Scalar(1.0f);
    Scalar(2.0f);
    Scalar(3.0f);
    CHECK_EQ(stack.MakeVector(3), S_OK);
    CHECK(stack.GetDepth() == 1 && Is(E::Vector3, 1.0f, 2.0f, 3.0f));
    Scalar(4.0f);
    CHECK_EQ(stack.MakeVector(2), E_FAIL);
    stack.SetDepth(0);
    for (UINT i = 0; i < 6; ++i)
        Scalar(rgMatrix[i]);
    CHECK_EQ(stack.MakeMatrix3x2(), S_OK);
    CHECK(stack.GetDepth() == 1 && stack.Top().type == E::Matrix3x2 && memcmp(stack.Top().rgf, rgMatrix, 24) == 0);

    const float rgPoint[4] = {1.0f, 0.0f, 0.0f, 1.0f};
    stack.SetDepth(0);
    CHECK_EQ(stack.PushValue(E::Vector4, rgPoint), S_OK);
    Vector3(1.0f, 2.0f, 3.0f);
    CHECK_EQ(stack.TranslateMatrix(), S_OK);
    CHECK_EQ(stack.Transform(), S_OK);
    CHECK(Is(E::Vector4, 2.0f, 2.0f, 3.0f, 1.0f));
    stack.SetDepth(0);
    CHECK_EQ(stack.PushValue(E::Vector4, rgPoint), S_OK);
    Vector3(1.0f, 0.0f, 0.0f);
    CHECK_EQ(stack.TranslateMatrix(), S_OK);
    Vector3(2.0f, 2.0f, 2.0f);
    CHECK_EQ(stack.ScaleMatrix(), S_OK);
    CHECK_EQ(stack.Multiply(), S_OK);
    CHECK_EQ(stack.Transform(), S_OK);
    CHECK(Is(E::Vector4, 4.0f, 0.0f, 0.0f, 1.0f));
    stack.SetDepth(0);
    CHECK_EQ(stack.PushValue(E::Vector4, rgPoint), S_OK);
    Vector3(0.0f, 0.0f, 1.0f);
    Scalar(90.0f);
    CHECK_EQ(stack.AxisAngleRotateMatrix(), S_OK);
    CHECK_EQ(stack.Transform(), S_OK);
    CHECK(Is(E::Vector4, 0.0f, 1.0f, 0.0f, 1.0f));
    Scalar(90.0f);
    CHECK_EQ(stack.TranslateMatrix(), E_FAIL);

    // Swizzles: a vector's floats by 2-bit indices, a matrix's by 4-bit ones, the first in the highest bits, as a value
    // of their count; an index past the value's floats, or a count of no type, fails.
    stack.SetDepth(0);
    MilExpressionSwizzle swizzle = {};
    swizzle.cIndices = 2;
    swizzle.kind = MilExpressionMaskKind::Vector;
    swizzle.data = (3 << 2) | 0;
    const BYTE *pbSwizzle = reinterpret_cast<const BYTE *>(&swizzle);
    CHECK_EQ(stack.PushValue(E::Vector4, a), S_OK);
    CHECK_EQ(stack.Swizzle(pbSwizzle), S_OK);
    CHECK(Is(E::Vector2, 4.0f, 1.0f));
    CHECK_EQ(stack.Swizzle(pbSwizzle), E_FAIL);
    swizzle.cIndices = 5;
    swizzle.data = 0;
    CHECK_EQ(stack.Swizzle(pbSwizzle), E_FAIL);
    Vector3(1.0f, 2.0f, 3.0f);
    CHECK_EQ(stack.TranslateMatrix(), S_OK);
    swizzle.cIndices = 3;
    swizzle.kind = MilExpressionMaskKind::Matrix;
    swizzle.data = 0xCDE;
    CHECK_EQ(stack.Swizzle(pbSwizzle), S_OK);
    CHECK(Is(E::Vector3, 1.0f, 2.0f, 3.0f));
    UINT index = 0;
    swizzle.kind = 3;
    CHECK_EQ(CMilExpressionValueStack::GetSwizzleIndex(pbSwizzle, 0, &index), E_FAIL);
}

// Expressions, 10240's CExpression: a program run each frame into its target's property, or once. A reference reads a
// property after the expressions that set it, and keeps it in the expression's cache: a CacheFirst one reads the
// cache's when it has one, a Live one the property's, and the cache's when the property cannot be read. A cycle reads
// the property as it is. A mask puts the value in some of the target's floats. A program that fails changes nothing.
TEST(Expression_Programs)
{
    {
        Scene scene;
        if (!scene.fReady)
            return;
        CMilVisual *pVisual = scene.Visual();
        CHECK_EQ(scene.SetBagScalar(1, 3.0f), S_OK);
        Program twice;
        twice.Reference(c_hBag, 1, MilExpressionReference::Live, 0).Scalar(2.0f).Node(Op::Multiply);
        CHECK_EQ(scene.Expression(10, twice, 0, E::Scalar, 1, 0), S_OK);
        CHECK_EQ(scene.Target(10, c_hVisual, MilAnimatedProperty::VisualOffsetX), S_OK);
        Program negated;
        negated.Reference(c_hBag, 1, MilExpressionReference::Live, 0).Node(Op::Negate);
        CHECK_EQ(scene.Expression(11, negated, 128, E::Scalar, 1, c_cbEntry, false), S_OK);
        CHECK_EQ(scene.Target(11, c_hVisual, MilAnimatedProperty::VisualOffsetY), S_OK);
        // CacheFirst, with a value in its cache.
        const UINT scalarType = E::Scalar;
        const float cached = 7.0f;
        memcpy(scene.rgpb[1] + 2 * c_cbEntry, &scalarType, 4);
        memcpy(scene.rgpb[1] + 2 * c_cbEntry + 8, &cached, 4);
        Program first;
        first.Reference(c_hBag, 1, MilExpressionReference::CacheFirst, 0);
        CHECK_EQ(scene.Expression(12, first, 256, E::Scalar, 1, 2 * c_cbEntry, true, false), S_OK);
        CHECK_EQ(scene.Target(12, c_hVisual, MilAnimatedProperty::VisualOffsetZ), S_OK);
        // Live, of a property the bag lacks: the cache's value, or a failure.
        const float fallback = 9.0f;
        memcpy(scene.rgpb[1] + 3 * c_cbEntry, &scalarType, 4);
        memcpy(scene.rgpb[1] + 3 * c_cbEntry + 8, &fallback, 4);
        Program missing;
        missing.Reference(c_hBag, 9, MilExpressionReference::Live, 0);
        CHECK_EQ(scene.Expression(13, missing, 384, E::Scalar, 1, 3 * c_cbEntry, true, false), S_OK);
        CHECK_EQ(scene.Target(13, c_hBag, 2), S_OK);
        CHECK_EQ(scene.Expression(14, missing, 384, E::Scalar, 1, 4 * c_cbEntry), S_OK);
        CHECK_EQ(scene.Target(14, c_hVisual, MilAnimatedProperty::VisualOpacity), S_OK);

        scene.Frame(0.0);
        CHECK(pVisual->m_layout.offsetX == 6.0f && pVisual->m_layout.offsetY == -3.0f);
        CHECK_EQ(pVisual->m_layout.offsetZ, 7.0f);
        CHECK_EQ(scene.BagScalar(2), 9.0f);
        CMilExpressionValue opacity;
        CHECK_EQ(MilProperties::Get(pVisual, TYPE_VISUAL, MilAnimatedProperty::VisualOpacity, &opacity), S_OK);
        CHECK_EQ(opacity.rgf[0], 1.0f);
        CHECK_EQ(scene.StackDepth(), 0u);
        // The cache's entry: its type, then its floats.
        UINT type = 0;
        float value = 0.0f;
        memcpy(&type, scene.rgpb[1], 4);
        memcpy(&value, scene.rgpb[1] + 8, 4);
        CHECK(type == E::Scalar && value == 3.0f);
        CHECK_EQ(scene.SetBagScalar(1, 4.0f), S_OK);
        scene.Frame(0.1);
        CHECK(pVisual->m_layout.offsetX == 8.0f && pVisual->m_layout.offsetY == -3.0f);
        CHECK_EQ(pVisual->m_layout.offsetZ, 7.0f);
        memcpy(&value, scene.rgpb[1] + 8, 4);
        CHECK_EQ(value, 4.0f);
    }

    // The expressions that set a property come before a reference to it, whatever their order; a cycle reads it as it
    // is.
    {
        Scene scene;
        if (!scene.fReady)
            return;
        CMilVisual *pVisual = scene.Visual();
        CHECK_EQ(scene.SetBagScalar(1, 3.0f), S_OK);
        Program plusOne;
        plusOne.Reference(c_hBag, 2, MilExpressionReference::Live, 0).Scalar(1.0f).Node(Op::Add);
        CHECK_EQ(scene.Expression(21, plusOne, 0, E::Scalar, 1, 0), S_OK);
        CHECK_EQ(scene.Target(21, c_hVisual, MilAnimatedProperty::VisualOffsetX), S_OK);
        Program twice;
        twice.Reference(c_hBag, 1, MilExpressionReference::Live, 0).Scalar(2.0f).Node(Op::Multiply);
        CHECK_EQ(scene.Expression(20, twice, 128, E::Scalar, 1, c_cbEntry), S_OK);
        CHECK_EQ(scene.Target(20, c_hBag, 2), S_OK);
        CHECK_EQ(scene.Expression(22, twice, 128, E::Scalar, 1, 2 * c_cbEntry), S_OK);
        CHECK_EQ(scene.Target(22, c_hBag, 1), S_OK);
        scene.Frame(0.0);
        CHECK_EQ(scene.BagScalar(1), 6.0f);
        CHECK_EQ(scene.BagScalar(2), 12.0f);
        CHECK_EQ(pVisual->m_layout.offsetX, 13.0f);
        scene.Frame(0.1);
        CHECK_EQ(scene.BagScalar(1), 12.0f);
        CHECK_EQ(pVisual->m_layout.offsetX, 25.0f);
    }

    // Masks and swizzles; programs that fail.
    {
        Scene scene;
        if (!scene.fReady)
            return;
        CMilVisual *pVisual = scene.Visual();
        MILCMD_VISUAL_SETOFFSET offset = {MilCmdVisualSetOffset, c_hVisual, 1.0, 2.0, 3.0};
        CHECK_EQ(scene.Send(&offset, sizeof(offset)), S_OK);
        const float rgPair[2] = {5.0f, 6.0f};
        Program pair;
        pair.Constant(Op::Vector2, rgPair, 2);
        CHECK_EQ(scene.Expression(30, pair, 0, E::Vector2), S_OK);
        CHECK_EQ(scene.Target(30, c_hVisual, MilAnimatedProperty::VisualOffset, 2, MilExpressionMaskKind::Vector,
                              (2 << 2) | 0),
                 S_OK);
        const float rgFour[4] = {1.0f, 2.0f, 3.0f, 4.0f};
        Program third;
        third.Constant(Op::Vector4, rgFour, 4).Swizzle(1, 2);
        CHECK_EQ(scene.Expression(31, third, 128, E::Scalar), S_OK);
        CHECK_EQ(scene.Target(31, c_hBag, 1), S_OK);
        CHECK_EQ(scene.Expression(32, pair, 0, E::Vector2), S_OK);
        CHECK_EQ(scene.Target(32, c_hBag, 3, 2, MilExpressionMaskKind::Matrix, 0x01), S_OK);
        CHECK_EQ(scene.Expression(33, pair, 0, E::Vector2), S_OK);
        CHECK_EQ(scene.Target(33, c_hBag, 3, 1, 3, 0), E_FAIL);
        Program unknown;
        unknown.Scalar(1.0f).Node(23);
        CHECK_EQ(scene.Expression(34, unknown, 256, E::Scalar), S_OK);
        CHECK_EQ(scene.Target(34, c_hBag, 2), S_OK);
        Program empty;
        empty.Scalar(1.0f).Scalar(2.0f);
        CHECK_EQ(scene.Expression(35, empty, 384, E::Scalar), S_OK);
        CHECK_EQ(scene.Target(35, c_hBag, 2), S_OK);
        scene.Frame(0.0);
        CHECK(pVisual->m_layout.offsetX == 6.0f && pVisual->m_layout.offsetY == 2.0f);
        CHECK_EQ(pVisual->m_layout.offsetZ, 5.0f);
        CHECK_EQ(scene.BagScalar(1), 3.0f);
        CMilExpressionValue vector = scene.Bag(3);
        CHECK(vector.type == E::Vector3 && vector.rgf[0] == 0.0f && vector.rgf[1] == 0.0f);
        CHECK_EQ(scene.BagScalar(2), 0.0f);
        CHECK_EQ(scene.StackDepth(), 0u);
    }

    // SETNODESINFO, once: a program's section and at least one node's bytes; a cache section with entries or neither,
    // 8 bytes for each.
    {
        Scene scene;
        if (!scene.fReady)
            return;
        Batch batch;
        batch.Create(40, TYPE_EXPRESSION);
        CHECK_EQ(batch.Submit(scene.server), S_OK);
        MILCMD_EXPRESSION_SETNODESINFO nodes = {MilCmdExpressionSetNodesInfo, 40, 0, 8, 0, 8, 0, 0, 0, 0, 0, 1,
                                                E::Scalar};
        CHECK_EQ(scene.Send(&nodes, sizeof(nodes)), UCEERR_MALFORMEDPACKET);
        nodes.hNodeSection = c_hSection;
        nodes.cbNodes = 3;
        CHECK_EQ(scene.Send(&nodes, sizeof(nodes)), UCEERR_MALFORMEDPACKET);
        nodes.cbNodes = 8;
        nodes.hCacheSection = c_hCache;
        CHECK_EQ(scene.Send(&nodes, sizeof(nodes)), UCEERR_MALFORMEDPACKET);
        nodes.cCacheEntries = 2;
        nodes.cbCache = 15;
        CHECK_EQ(scene.Send(&nodes, sizeof(nodes)), UCEERR_MALFORMEDPACKET);
        nodes.cbCache = 16;
        CHECK_EQ(scene.Send(&nodes, sizeof(nodes)), S_OK);
        CHECK_EQ(scene.Send(&nodes, sizeof(nodes)), UCEERR_MALFORMEDPACKET);
    }
}

// A frame in which nothing the expressions read has changed computes none of them (CMilExpressionManager::Update); what
// they show is what computing them would.
TEST(Expression_UnchangedFrames)
{
    Scene scene;
    if (!scene.fReady)
        return;
    auto Idle = [&scene](double from, double to)
    {
        for (double s = from; s <= to + 1e-9; s += 0.125)
            scene.Frame(s);
    };
    Program twice;
    twice.Reference(c_hBag, 1, MilExpressionReference::Live, 0).Scalar(2.0f).Node(Op::Multiply);
    CHECK_EQ(scene.SetBagScalar(1, 3.0f), S_OK);
    CHECK_EQ(scene.Expression(10, twice, 0, E::Scalar, 1, 0), S_OK);
    CHECK_EQ(scene.Target(10, c_hBag, 2), S_OK);
    Idle(0.0, 1.0);
    CHECK_EQ(scene.BagScalar(2), 6.0f);
    // A source, then the target itself, set by the application.
    CHECK_EQ(scene.SetBagScalar(1, 4.0f), S_OK);
    Idle(1.125, 1.125);
    CHECK_EQ(scene.BagScalar(2), 8.0f);
    Idle(1.25, 2.0);
    CHECK_EQ(scene.SetBagScalar(2, 1.0f), S_OK);
    CHECK_EQ(scene.BagScalar(2), 1.0f);
    Idle(2.125, 2.125);
    CHECK_EQ(scene.BagScalar(2), 8.0f);

    // An animation paused at a quarter stays there, and goes on from there however long that was.
    Idle(2.25, 3.0);
    const MilKeyframe rg[] = {Keyframe(0.0f, MilKeyframeValueKind::Scalar, 0.0f),
                              Keyframe(1.0f, MilKeyframeValueKind::Scalar, 1.0f)};
    CHECK_EQ(scene.Keyframes(50, E::Scalar, rg, 2, 1024), S_OK);
    CHECK_EQ(scene.Target(50, c_hVisual, MilAnimatedProperty::VisualOpacity), S_OK);
    CHECK_EQ(scene.Playback(50, MilKeyframePlayback::Play, 3.0), S_OK);
    Idle(3.0, 3.25);
    CHECK_EQ(scene.Visual()->m_opacity, 0.25f);
    CHECK_EQ(scene.Playback(50, MilKeyframePlayback::Pause, 0.0), S_OK);
    Idle(3.25, 9.0);
    CHECK_EQ(scene.Visual()->m_opacity, 0.25f);
    CHECK_EQ(scene.Playback(50, MilKeyframePlayback::Play, 0.0), S_OK);
    Idle(9.125, 9.25);
    CHECK_EQ(scene.Visual()->m_opacity, 0.5f);
    Idle(9.375, 10.0);
    CHECK_EQ(scene.Visual()->m_opacity, 1.0f);

    // One that reads what it sets changes at every frame.
    Program next;
    next.Reference(c_hBag, 2, MilExpressionReference::Live, 0).Scalar(1.0f).Node(Op::Add);
    CHECK_EQ(scene.Target(10, 0, 0), S_OK);
    CHECK_EQ(scene.SetBagScalar(2, 0.0f), S_OK);
    CHECK_EQ(scene.Expression(11, next, 128, E::Scalar, 1, c_cbEntry), S_OK);
    CHECK_EQ(scene.Target(11, c_hBag, 2), S_OK);
    Idle(10.125, 11.0);
    CHECK_EQ(scene.BagScalar(2), 8.0f);
    CHECK_EQ(scene.StackDepth(), 0u);
}

// Keyframe animations, 10240's CKeyframeAnimation: from the begin the application gives, linear or cubic Bezier segments
// between keyframes (constants or expressions' values), after a delay, for iterations, paused and resumed; at the end
// or when stopped, the stop behavior's value, and the application told. While one plays, frames keep coming.
TEST(Keyframe_Animations)
{
    const MilKeyframe rgLinear[2] = {Keyframe(0.0f, MilKeyframeValueKind::Scalar, 0.0f),
                                     Keyframe(1.0f, MilKeyframeValueKind::Scalar, 10.0f)};
    {
        Scene scene;
        if (!scene.fReady)
            return;
        CHECK_EQ(scene.Keyframes(50, E::Scalar, rgLinear, 2, 0), S_OK);
        CHECK_EQ(scene.Target(50, c_hBag, 1), S_OK);
        CHECK_EQ(scene.Callback(50, 6), S_OK);
        scene.Frame(0.0);
        CHECK(!scene.Playing());
        CHECK_EQ(scene.Playback(50, MilKeyframePlayback::Play, 0.0), S_OK);
        CHECK(scene.Playing());
        const FakeChannel &channel = scene.server.channel;
        const UINT c = channel.m_cMessages;
        scene.Frame(0.0);
        CHECK_EQ(scene.BagScalar(1), 0.0f);
        scene.Frame(0.5);
        CHECK_NEAR(scene.BagScalar(1), 5.0f, 1e-4f);
        CHECK_EQ(channel.m_cMessages, c);
        scene.Frame(1.5);
        CHECK_EQ(scene.BagScalar(1), 10.0f);
        CHECK(!scene.Playing());
        CHECK_EQ(channel.m_cMessages, c + 1);
        const MIL_MESSAGE &completed = channel.m_rgMessages[c];
        CHECK(completed.type == MilMessageClass::ExpressionStateChange);
        CHECK_EQ(completed.expressionStateChange.callbackId, 6u);
        CHECK_EQ(completed.expressionStateChange.event, static_cast<UINT>(MilExpressionEvent::Completed));
        CHECK_EQ(completed.expressionStateChange.valueType, static_cast<UINT>(E::Scalar));
        CHECK_EQ(completed.expressionStateChange.pValue[0], 10.0f);
        CHECK_EQ(scene.SetBagScalar(1, 3.0f), S_OK);
        scene.Frame(2.0);
        CHECK_EQ(scene.BagScalar(1), 10.0f);
        CHECK_EQ(channel.m_cMessages, c + 1);
    }

    // One iteration more: the second run starts with the time past the first's end; at its end, the initial value.
    {
        Scene scene;
        if (!scene.fReady)
            return;
        CHECK_EQ(scene.Keyframes(50, E::Scalar, rgLinear, 2, 0, 0.0f, 1, MilKeyframeStopBehavior::SetToInitialValue),
                 S_OK);
        CHECK_EQ(scene.Target(50, c_hBag, 1), S_OK);
        CHECK_EQ(scene.Playback(50, MilKeyframePlayback::Play, 0.0), S_OK);
        scene.Frame(0.0);
        scene.Frame(1.5);
        CHECK_EQ(scene.BagScalar(1), 10.0f);
        scene.Frame(1.75);
        CHECK_NEAR(scene.BagScalar(1), 7.5f, 1e-4f);
        CHECK(scene.Playing());
        scene.Frame(2.5);
        CHECK_EQ(scene.BagScalar(1), 0.0f);
        CHECK(!scene.Playing());
    }

    // A delay, a pause and a resume, then a stop: the final value, and the application told it stopped.
    {
        Scene scene;
        if (!scene.fReady)
            return;
        CHECK_EQ(scene.Keyframes(50, E::Scalar, rgLinear, 2, 0, 0.5f, 0, MilKeyframeStopBehavior::SetToFinalValue),
                 S_OK);
        CHECK_EQ(scene.Target(50, c_hBag, 1), S_OK);
        CHECK_EQ(scene.Callback(50, 6), S_OK);
        CHECK_EQ(scene.Playback(50, MilKeyframePlayback::Play, 0.0), S_OK);
        const FakeChannel &channel = scene.server.channel;
        const UINT c = channel.m_cMessages;
        scene.Frame(0.0);
        scene.Frame(0.5);
        CHECK_EQ(scene.BagScalar(1), 0.0f);
        scene.Frame(1.0);
        CHECK_NEAR(scene.BagScalar(1), 5.0f, 1e-4f);
        CHECK_EQ(scene.Playback(50, MilKeyframePlayback::Pause, 0.0), S_OK);
        scene.Frame(1.5);
        CHECK_NEAR(scene.BagScalar(1), 5.0f, 1e-4f);
        CHECK(!scene.Playing());
        CHECK_EQ(scene.Playback(50, MilKeyframePlayback::Play, 0.0), S_OK);
        scene.Frame(1.75);
        CHECK_NEAR(scene.BagScalar(1), 7.5f, 1e-4f);
        CHECK(scene.Playing());
        CHECK_EQ(scene.Playback(50, MilKeyframePlayback::Stop, 0.0), S_OK);
        scene.Frame(2.0);
        CHECK_EQ(scene.BagScalar(1), 10.0f);
        CHECK(!scene.Playing());
        CHECK_EQ(channel.m_cMessages, c + 1);
        const MIL_MESSAGE &stopped = channel.m_rgMessages[c];
        CHECK_EQ(stopped.expressionStateChange.event, static_cast<UINT>(MilExpressionEvent::Stopped));
        CHECK_EQ(stopped.expressionStateChange.pValue[0], 10.0f);
    }

    // A cubic Bezier segment (CSS's ease: at half the time, 0.8024 of the way); vector3 keyframes into a visual's offset,
    // the second an expression's value.
    {
        Scene scene;
        if (!scene.fReady)
            return;
        MilKeyframe rgEase[2] = {rgLinear[0], rgLinear[1]};
        rgEase[1].interpolation = 1;
        rgEase[1].rgBezier[0] = 0.25f;
        rgEase[1].rgBezier[1] = 0.1f;
        rgEase[1].rgBezier[2] = 0.25f;
        rgEase[1].rgBezier[3] = 1.0f;
        CHECK_EQ(scene.Keyframes(50, E::Scalar, rgEase, 2, 0), S_OK);
        CHECK_EQ(scene.Target(50, c_hBag, 1), S_OK);
        CHECK_EQ(scene.Playback(50, MilKeyframePlayback::Play, 0.0), S_OK);

        const float rgEnd[3] = {10.0f, 20.0f, 30.0f};
        Program end;
        end.Constant(Op::Vector3, rgEnd, 3);
        CHECK_EQ(scene.Expression(51, end, 512, E::Vector3), S_OK);
        MilKeyframe rgVector[2] = {Keyframe(0.0f, MilKeyframeValueKind::Vector3, 0.0f, 0.0f, 0.0f),
                                   Keyframe(1.0f, MilKeyframeValueKind::Expression, 0.0f)};
        CHECK_EQ(scene.Keyframes(52, E::Vector3, rgVector, 2, 128), S_OK);
        struct
        {
            MILCMD_KEYFRAMEANIMATION_ADDEXPRESSIONRESOURCES header;
            HMIL_RESOURCE h;
        } add = {{MilCmdKeyframeAnimationAddExpressionResources, 52, 1}, 51};
        CHECK_EQ(scene.Send(&add, sizeof(add)), S_OK);
        add.h = c_hBag;
        CHECK_EQ(scene.Send(&add, sizeof(add)), UCEERR_MALFORMEDPACKET);
        CHECK_EQ(scene.Target(52, c_hVisual, MilAnimatedProperty::VisualOffset), S_OK);
        CHECK_EQ(scene.Playback(52, MilKeyframePlayback::Play, 0.0), S_OK);
        scene.Frame(0.0);
        scene.Frame(0.5);
        CHECK_NEAR(scene.BagScalar(1), 8.024034f, 1e-3f);
        CMilVisual *pVisual = scene.Visual();
        CHECK_NEAR(pVisual->m_layout.offsetX, 5.0f, 1e-4f);
        CHECK_NEAR(pVisual->m_layout.offsetY, 10.0f, 1e-4f);
        CHECK_NEAR(pVisual->m_layout.offsetZ, 15.0f, 1e-4f);
        scene.Frame(1.0);
        CHECK(pVisual->m_layout.offsetX == 10.0f && pVisual->m_layout.offsetZ == 30.0f);
    }

    // SETKEYFRAMEDATA, once: a section with 48 bytes for each keyframe, a scalar or vector type, constants or
    // expressions, linear or cubic, a stop behavior of three. UPDATEPLAYBACKSTATE with keyframes, of three states.
    // BUG FIX: two plays before a frame count once (10240 counts both, and asks for frames for ever).
    {
        Scene scene;
        if (!scene.fReady)
            return;
        Batch batch;
        batch.Create(53, TYPE_KEYFRAMEANIMATION);
        CHECK_EQ(batch.Submit(scene.server), S_OK);
        CHECK_EQ(scene.Playback(53, MilKeyframePlayback::Play, 0.0), UCEERR_MALFORMEDPACKET);
        memcpy(scene.rgpb[0], rgLinear, sizeof(rgLinear));
        MILCMD_KEYFRAMEANIMATION_SETKEYFRAMEDATA data = {MilCmdKeyframeAnimationSetKeyframeData, 53, E::Matrix4x4, 2,
                                                         c_hSection, 0, 96, 0.0f, 0, 0};
        CHECK_EQ(scene.Send(&data, sizeof(data)), UCEERR_MALFORMEDPACKET);
        data.valueType = E::Scalar;
        data.cbKeyframes = 95;
        CHECK_EQ(scene.Send(&data, sizeof(data)), UCEERR_MALFORMEDPACKET);
        data.cbKeyframes = 96;
        data.stopBehavior = 3;
        CHECK_EQ(scene.Send(&data, sizeof(data)), UCEERR_MALFORMEDPACKET);
        data.stopBehavior = 0;
        MilKeyframe bad = rgLinear[1];
        bad.valueKind = 6;
        memcpy(scene.rgpb[0] + 48, &bad, sizeof(bad));
        CHECK_EQ(scene.Send(&data, sizeof(data)), UCEERR_MALFORMEDPACKET);
        bad.valueKind = MilKeyframeValueKind::Scalar;
        bad.interpolation = 2;
        memcpy(scene.rgpb[0] + 48, &bad, sizeof(bad));
        CHECK_EQ(scene.Send(&data, sizeof(data)), UCEERR_MALFORMEDPACKET);
        memcpy(scene.rgpb[0] + 48, &rgLinear[1], sizeof(bad));
        CHECK_EQ(scene.Send(&data, sizeof(data)), S_OK);
        CHECK_EQ(scene.Send(&data, sizeof(data)), UCEERR_MALFORMEDPACKET);
        CHECK_EQ(scene.Playback(53, 3, 0.0), UCEERR_MALFORMEDPACKET);

        CHECK_EQ(scene.Target(53, c_hBag, 1), S_OK);
        CHECK_EQ(scene.Playback(53, MilKeyframePlayback::Play, 0.0), S_OK);
        CHECK_EQ(scene.Playback(53, MilKeyframePlayback::Play, 0.0), S_OK);
        scene.Frame(0.0);
        scene.Frame(1.5);
        CHECK_EQ(scene.BagScalar(1), 10.0f);
        CHECK(!scene.Playing());
    }
}

// The notifications (10240's CoreUICallSend calls), posted to the channel the callback id came on: an expression's
// target let go of (8, with the target's value), set to none when there was none (16, with 0), right away or, from
// SETBINDINGBROKEN, after the frame's expressions; a visual's offset and size when they change and the mask has their
// bits. No callback id: nothing.
TEST(Expression_Notifications)
{
    Scene scene;
    if (!scene.fReady)
        return;
    const FakeChannel &channel = scene.server.channel;
    Program constant;
    constant.Scalar(1.5f);
    CHECK_EQ(scene.Expression(60, constant, 0, E::Scalar), S_OK);
    CHECK_EQ(scene.Expression(61, constant, 0, E::Scalar), S_OK);
    UINT c = channel.m_cMessages;
    CHECK_EQ(scene.Target(61, 0, 0), S_OK);
    CHECK_EQ(scene.Callback(60, 9), S_OK);
    CHECK_EQ(channel.m_cMessages, c);
    CHECK_EQ(scene.Target(60, 0, 0), S_OK);
    CHECK_EQ(channel.m_cMessages, c + 1);
    const MIL_MESSAGE &noTarget = channel.m_rgMessages[c];
    CHECK(noTarget.type == MilMessageClass::ExpressionStateChange);
    CHECK_EQ(noTarget.expressionStateChange.callbackId, 9u);
    CHECK_EQ(noTarget.expressionStateChange.event, static_cast<UINT>(MilExpressionEvent::NoTarget));
    CHECK_EQ(noTarget.expressionStateChange.valueType, static_cast<UINT>(E::Scalar));
    CHECK_EQ(noTarget.expressionStateChange.pValue[0], 0.0f);

    CHECK_EQ(scene.Target(60, c_hBag, 1), S_OK);
    scene.Frame(0.0);
    CHECK_EQ(scene.BagScalar(1), 1.5f);
    CHECK_EQ(scene.Target(60, 0, 0), S_OK);
    CHECK_EQ(channel.m_cMessages, c + 2);
    const MIL_MESSAGE &broken = channel.m_rgMessages[c + 1];
    CHECK_EQ(broken.expressionStateChange.event, static_cast<UINT>(MilExpressionEvent::BindingBroken));
    CHECK_EQ(broken.expressionStateChange.pValue[0], 1.5f);

    CHECK_EQ(scene.Target(60, c_hBag, 1), S_OK);
    MILCMD_BASEEXPRESSION_SETBINDINGBROKEN binding = {MilCmdBaseExpressionSetBindingBroken, 60};
    CHECK_EQ(scene.Send(&binding, sizeof(binding)), S_OK);
    CHECK_EQ(channel.m_cMessages, c + 2);
    CHECK_EQ(scene.SetBagScalar(1, 4.0f), S_OK);
    scene.Frame(0.1);
    CHECK_EQ(scene.BagScalar(1), 4.0f);
    CHECK_EQ(channel.m_cMessages, c + 3);
    CHECK_EQ(channel.m_rgMessages[c + 2].expressionStateChange.event,
             static_cast<UINT>(MilExpressionEvent::BindingBroken));
    CHECK_EQ(channel.m_rgMessages[c + 2].expressionStateChange.pValue[0], 4.0f);

    // A visual's property changes.
    c = channel.m_cMessages;
    CHECK_EQ(scene.Callback(c_hVisual, 12), S_OK);
    MILCMD_VISUAL_SETPROPERTYCHANGEMASK mask = {MilCmdVisualSetPropertyChangeMask, c_hVisual,
                                                1u << MilAnimatedProperty::VisualOffset};
    CHECK_EQ(scene.Send(&mask, sizeof(mask)), S_OK);
    MILCMD_VISUAL_SETOFFSET offset = {MilCmdVisualSetOffset, c_hVisual, 1.0, 2.0, 3.0};
    CHECK_EQ(scene.Send(&offset, sizeof(offset)), S_OK);
    CHECK_EQ(scene.Send(&offset, sizeof(offset)), S_OK);
    CMilVisual *pVisual = scene.Visual();
    const float rgSize[2] = {40.0f, 30.0f};
    CHECK_EQ(MilProperties::Set(pVisual, TYPE_VISUAL, MilAnimatedProperty::VisualSize, E::Vector2, rgSize), S_OK);
    CHECK_EQ(channel.m_cMessages, c + 1);
    const MIL_MESSAGE &moved = channel.m_rgMessages[c];
    CHECK(moved.type == MilMessageClass::PropertyChange);
    CHECK_EQ(moved.propertyChange.callbackId, 12u);
    CHECK_EQ(moved.propertyChange.property, static_cast<UINT>(MilAnimatedProperty::VisualOffset));
    CHECK_EQ(moved.propertyChange.valueType, static_cast<UINT>(E::Vector3));
    CHECK(moved.propertyChange.rgf[0] == 1.0f && moved.propertyChange.rgf[1] == 2.0f &&
          moved.propertyChange.rgf[2] == 3.0f);
    mask.mask = 1u << MilAnimatedProperty::VisualSize;
    CHECK_EQ(scene.Send(&mask, sizeof(mask)), S_OK);
    offset.offsetX = 5.0;
    CHECK_EQ(scene.Send(&offset, sizeof(offset)), S_OK);
    const float rgLarger[2] = {50.0f, 30.0f};
    CHECK_EQ(MilProperties::Set(pVisual, TYPE_VISUAL, MilAnimatedProperty::VisualSize, E::Vector2, rgLarger), S_OK);
    CHECK_EQ(channel.m_cMessages, c + 2);
    const MIL_MESSAGE &resized = channel.m_rgMessages[c + 1];
    CHECK_EQ(resized.propertyChange.property, static_cast<UINT>(MilAnimatedProperty::VisualSize));
    CHECK_EQ(resized.propertyChange.valueType, static_cast<UINT>(E::Vector2));
    CHECK(resized.propertyChange.rgf[0] == 50.0f && resized.propertyChange.rgf[1] == 30.0f);
}

// 19041's keyframe animation driven by a DComp animation (direction 4; XAML's storyboards): the driver's value is the
// progress over the keyframes, so the driver has the waits and repeats. As a dot of XAML's ProgressRing: a wait, one turn,
// the rest of the period, and again for ever.
TEST(Expression19041_DrivenKeyframes)
{
    Scene scene;
    if (!scene.fReady)
        return;
    const HMIL_RESOURCE hDriver = 90, hKf = 91;
    const UINT ibPrimitives = 0, ibKeyframes = 512;
    auto opacity = [&] { return static_cast<float>(scene.Visual()->m_opacity); };
    auto isNear = [](float a, float b) { return fabsf(a - b) < 2e-3f; };

    MilAnimationPrimitive rgPrimitives[4] = {};
    rgPrimitives[0].type = MilAnimationPrimitiveType::Cubic;            // 0 for 0.5 s
    rgPrimitives[1].type = MilAnimationPrimitiveType::Cubic;            // then 0 to 1 in 1 s
    rgPrimitives[1].time = scene.Ticks(0.5);
    rgPrimitives[1].rgf[2] = 1.0f;
    rgPrimitives[2].type = MilAnimationPrimitiveType::Cubic;            // then 1 for 0.5 s
    rgPrimitives[2].time = scene.Ticks(1.5);
    rgPrimitives[2].rgf[3] = 1.0f;
    rgPrimitives[3].type = MilAnimationPrimitiveType::Repeat;           // from the start, every 2 s
    rgPrimitives[3].time = scene.Ticks(2.0);
    rgPrimitives[3].duration = scene.Ticks(2.0);
    memcpy(scene.rgpb[0] + ibPrimitives, rgPrimitives, sizeof(rgPrimitives));
    MilKeyframe rgKeyframes[2] = {Keyframe(0.0f, 1, 0.2f), Keyframe(4.0f, 1, 1.0f)};   // 4 s, played in 1
    memcpy(scene.rgpb[0] + ibKeyframes, rgKeyframes, sizeof(rgKeyframes));

    MILCMD_BASEEXPRESSION_SETTARGET19041 target = {};
    target.type = MilCmdBaseExpressionSetTarget19041;
    target.handle = hKf;
    target.fHasTarget = 1;
    target.hTarget = c_hVisual;
    target.property = MilAnimatedProperty::VisualOpacity;
    target.outputType = E::Scalar;
    MILCMD_KEYFRAMEANIMATION_SETKEYFRAMEDATA19041 data = {};
    data.type = MilCmdKeyframeAnimationSetKeyframeData19041;
    data.handle = hKf;
    data.cKeyframes = 2;
    data.hSection = c_hSection;
    data.ibKeyframes = ibKeyframes;
    data.cbKeyframes = sizeof(rgKeyframes);
    data.iterationCount = 1.0f;
    data.direction = MilKeyframeDirection::Driven;
    data.hDriver = hDriver;
    MILCMD_ANIMATION_SETPRIMITIVES primitives = {MilCmdAnimationSetPrimitives, hDriver, c_hSection,
                                                 sizeof(rgPrimitives), ibPrimitives};
    MILCMD_ANIMATION_ADDBINDING binding = {MilCmdAnimationAddBinding, hDriver, hKf,
                                           MilAnimatedProperty::KeyframeProgress};
    MILCMD_KEYFRAMEANIMATION_UPDATEPLAYBACKSTATE play = {MilCmdKeyframeAnimationUpdatePlaybackState, hKf,
                                                         MilKeyframePlayback::Play, 0, TRUE};
    {
        Batch batch;
        batch.Create(hDriver, TYPE_ANIMATION);
        batch.Create(hKf, TYPE_KEYFRAMEANIMATION);
        batch.Add(&primitives, sizeof(primitives));
        batch.Add(&target, sizeof(target));
        CHECK_EQ(batch.Submit(scene.server), S_OK);
    }
    CHECK_EQ(scene.Callback(hKf, 43), S_OK);

    // The driver: a DComp animation, and with direction 4 only.
    data.hDriver = c_hVisual;
    CHECK_EQ(scene.Send(&data, sizeof(data)), UCEERR_MALFORMEDPACKET);
    data.hDriver = hDriver;
    data.direction = 0;
    CHECK_EQ(scene.Send(&data, sizeof(data)), UCEERR_MALFORMEDPACKET);
    data.direction = MilKeyframeDirection::Driven;
    CHECK_EQ(scene.Send(&data, sizeof(data)), S_OK);
    CHECK_EQ(scene.Send(&play, sizeof(play)), S_OK);
    CHECK_EQ(scene.Send(&binding, sizeof(binding)), S_OK);

    // Two periods, then one much later: it still turns, and its application was told nothing.
    UINT cMessages = scene.server.channel.m_cMessages;
    const double rgStart[3] = {0.0, 2.0, 200.0};
    for (UINT i = 0; i < 3; ++i)
    {
        scene.Frame(rgStart[i] + 0.25);
        CHECK(isNear(opacity(), 0.2f));
        scene.Frame(rgStart[i] + 1.0);
        CHECK(isNear(opacity(), 0.6f));
        scene.Frame(rgStart[i] + 1.75);
        CHECK(isNear(opacity(), 1.0f));
    }
    CHECK_EQ(scene.server.channel.m_cMessages, cMessages);

    // The driver at its end stops it: the application hears stopped, then completed.
    rgPrimitives[3].type = MilAnimationPrimitiveType::End;
    rgPrimitives[3].duration = 0;
    rgPrimitives[3].rgf[0] = 1.0f;
    memcpy(scene.rgpb[0] + ibPrimitives, rgPrimitives, sizeof(rgPrimitives));
    scene.Frame(203.0);
    CHECK(isNear(opacity(), 1.0f));
    CHECK_EQ(scene.server.channel.m_cMessages, cMessages + 2);
    CHECK_EQ(scene.server.channel.m_rgMessages[cMessages].expressionStateChange.event,
             static_cast<UINT>(MilExpressionEvent::Stopped));
    CHECK_EQ(scene.server.channel.m_rgMessages[cMessages + 1].expressionStateChange.event,
             static_cast<UINT>(MilExpressionEvent::Completed));
    CHECK(!scene.server.pComposition->GetExpressionManager()->IsPlaying());
}

// The easings of a keyframe's progress: 0 and 1 stay (but for steps' single frames), the easing modes mirror each other,
// and each function's middle is its formula's.
TEST(Keyframe_Easings)
{
    namespace K = MilKeyframeInterpolation;
    auto Near = [](double a, double b) { return fabs(a - b) < 1e-4; };
    struct
    {
        UINT interpolation;
        float rg[4];
        double in, out;         // at a quarter, easing in and out
    } rgCases[] = {
        {K::XamlBack, {0, 1.0f}, 0.015625 - 0.25 * 0.70710678, 1.0 - (0.421875 - 0.75 * 0.70710678)},
        {K::XamlCircle, {0}, 1.0 - 0.96824584, 1.0 - (1.0 - 0.66143783)},
        {K::XamlExponential, {0, 2.0f}, 0.64872127 / 6.38905610, 1.0 - 3.48168907 / 6.38905610},
        {K::XamlPower, {0, 3.0f}, 0.015625, 1.0 - 0.421875},
        {K::XamlSine, {0}, 1.0 - 0.92387953, 1.0 - (1.0 - 0.38268343)},
        {K::XamlElastic, {0, 0.0f, 0.0f}, 0.25 * 0.38268343, 1.0 - 0.75 * 0.92387953},
        {K::XamlBounce, {0, 0.0f, 2.0f}, 0.4375, 0.0625},
    };
    for (auto &c : rgCases)
    {
        CHECK(Near(KeyframeInterpolation::Ease(c.interpolation, c.rg, 0.0f), 0.0));
        CHECK(Near(KeyframeInterpolation::Ease(c.interpolation, c.rg, 1.0f), c.interpolation == K::XamlBounce ? 0.0 : 1.0) ||
              Near(KeyframeInterpolation::Ease(c.interpolation, c.rg, 1.0f), 1.0));
        CHECK(Near(KeyframeInterpolation::Ease(c.interpolation, c.rg, 0.25f), c.in));
        c.rg[0] = 1.0f;
        CHECK(Near(KeyframeInterpolation::Ease(c.interpolation, c.rg, 0.25f), c.out));
        c.rg[0] = 2.0f;
        CHECK(Near(KeyframeInterpolation::Ease(c.interpolation, c.rg, 0.5f), 0.5));
    }
    CHECK(!KeyframeInterpolation::IsValid(3) && !KeyframeInterpolation::IsValid(K::XamlSine + 1));

    // Four steps, from 0 to 1; with a single first and last frame, three between them.
    const float rgSteps[4] = {4.0f, 0.0f, 4.0f, 0.0f}, rgSingle[4] = {4.0f, 0.0f, 4.0f, 3.0f};
    const float rgAt[5] = {0.0f, 0.19f, 0.5f, 0.95f, 1.0f};
    const double rgEven[5] = {0.0, 0.0, 0.5, 1.0, 1.0}, rgEnds[5] = {0.0, 0.25, 0.5, 0.75, 1.0};
    for (UINT i = 0; i < 5; ++i)
    {
        CHECK(Near(KeyframeInterpolation::Ease(K::Step, rgSteps, rgAt[i]), rgEven[i]));
        CHECK(Near(KeyframeInterpolation::Ease(K::Step, rgSingle, rgAt[i]), rgEnds[i]));
    }

    // Red to blue: through violet in RGB, magenta in HSL (the short way round).
    const double rgRed[4] = {1, 0, 0, 1}, rgBlue[4] = {0, 0, 1, 0.5};
    double rg[4];
    KeyframeInterpolation::Combine(KeyframeInterpolation::Linear, 0.5, rgRed, rgBlue, rg);
    CHECK(Near(rg[0], 0.5) && Near(rg[1], 0.0) && Near(rg[2], 0.5) && Near(rg[3], 0.75));
    KeyframeInterpolation::Combine(KeyframeInterpolation::Hsl, 0.5, rgRed, rgBlue, rg);
    CHECK(Near(rg[0], 1.0) && Near(rg[1], 0.0) && Near(rg[2], 1.0) && Near(rg[3], 0.75));
    KeyframeInterpolation::Combine(KeyframeInterpolation::RgbLinear, 0.5, rgRed, rgBlue, rg);
    CHECK(fabs(rg[0] - 0.7354) < 1e-3 && Near(rg[1], 0.0) && fabs(rg[2] - 0.7354) < 1e-3);
    // A quarter turn, half way; and the same turn's other quaternion.
    const double rgNone[4] = {0, 0, 0, 1}, rgQuarter[4] = {0, 0, 0.70710678, 0.70710678},
                 rgOther[4] = {0, 0, -0.70710678, -0.70710678};
    KeyframeInterpolation::Combine(KeyframeInterpolation::Spherical, 0.5, rgNone, rgQuarter, rg);
    CHECK(Near(rg[2], 0.38268343) && Near(rg[3], 0.92387953));
    KeyframeInterpolation::Combine(KeyframeInterpolation::Spherical, 0.5, rgNone, rgOther, rg);
    CHECK(Near(rg[2], -0.38268343) && Near(rg[3], -0.92387953));
}

// 19041's keyframe animations: directions, a part of an iteration, the delay behaviors, a controller's progress, rate
// and time seeks, and the stop behavior's value when the binding goes.
// 19041's natural animations (docs/CMilNaturalAnimationDuce.md), of a visual's opacity.
TEST(Expression19041_NaturalAnimations)
{
    struct Motion : Scene
    {
        // From 0.1 to 0.5.
        Motion(MILCMD kind, float a, float b, float delay, UINT delayBehavior, UINT stop)
        {
            Visual()->SetOpacity(0.3f);
            Batch batch;
            batch.Create(50, TYPE_NATURALANIMATION);
            MILCMD_BASEEXPRESSION_SETTARGET19041 target = {MilCmdBaseExpressionSetTarget19041, 50, 1, c_hVisual,
                                                           MilAnimatedProperty::VisualOpacity, 0, 0, 0, E::Scalar};
            batch.Add(&target, sizeof(target));
            MILCMD_NATURALANIMATION_SETMOTION motion = {static_cast<UINT>(kind), 50, {a, b}};
            batch.Add(&motion, sizeof(motion));
            MILCMD_NATURALANIMATION_SETCOMMONPARAMETERS common = {MilCmdNaturalAnimationSetCommonParameters, 50, delay,
                                                                  delayBehavior, stop, FALSE, c_qpcBegin};
            batch.Add(&common, sizeof(common));
            MILCMD_RESOURCE_SETVALUEPROPERTY value = {MilCmdResourceSetValueProperty, 50,
                                                      MilAnimatedProperty::NaturalInitialValue, E::Scalar, {0.1f}};
            batch.Add(&value, sizeof(value));
            value.property = MilAnimatedProperty::NaturalFinalValue;
            value.rgf[0] = 0.5f;
            batch.Add(&value, sizeof(value));
            CHECK_EQ(batch.Submit(server), S_OK);
        }
        bool At(double seconds, double value)
        {
            Frame(seconds);
            if (fabs(Visual()->m_opacity - value) < 4e-3)
                return true;
            printf("at %g: %g, not %g\n", seconds, Visual()->m_opacity, value);
            return false;
        }
    };
    {
        // A damped oscillation: a ratio of 0.5, and a period of 1 s for a whole turn (the parameter is a radian's).
        Motion spring(MilCmdNaturalAnimationSetSpringParameters, 0.5f, 0.15915494f, 0.0f,
                      MilKeyframeDelayBehavior::TargetsOwnValue, MilKeyframeStopBehavior::LeaveCurrentValue);
        const double omega = 6.283185307179586, damping = 0.5 * omega, damped = omega * sqrt(0.75);
        CHECK(spring.At(0.0, 0.1));
        for (UINT i = 1; i <= 10; ++i)
        {
            const double t = i * 0.1 - 0.01;            // a step of its integration behind
            const double offset = 0.4 * exp(-damping * t) * (cos(damped * t) + damping / damped * sin(damped * t));
            CHECK(spring.At(i * 0.1, 0.5 - offset));
        }
        CHECK(spring.Playing());
        CHECK(spring.At(10.0, 0.5) && spring.At(10.1, 0.5) && !spring.Playing());
    }
    {
        // A fall at 100 times the acceleration. At so small a distance Windows' bounce goes through the final value and
        // comes back: its greatest value on 19041 is 0.635 (wucsuite's bounce.small.slow).
        Motion bounce(MilCmdNaturalAnimationSetBounceParameters, 0.045f, 0.5f, 0.0f,
                      MilKeyframeDelayBehavior::TargetsOwnValue, MilKeyframeStopBehavior::SetToInitialValue);
        CHECK(bounce.At(0.0, 0.1) && bounce.At(0.2, 0.1812) && bounce.At(0.3, 0.2892));
        CHECK(bounce.At(0.65, 0.635));
        CHECK(bounce.At(20.0, 0.1) && !bounce.Playing());       // at rest: back to where it began
    }
    {
        Motion own(MilCmdNaturalAnimationSetBounceParameters, 0.05f, 0.5f, 1.0f, MilKeyframeDelayBehavior::TargetsOwnValue,
                   MilKeyframeStopBehavior::LeaveCurrentValue);
        CHECK(own.At(0.0, 0.3) && own.At(0.9, 0.3) && own.At(1.2, 0.19025));
        Motion first(MilCmdNaturalAnimationSetBounceParameters, 0.05f, 0.5f, 1.0f, MilKeyframeDelayBehavior::InitialValue,
                     MilKeyframeStopBehavior::LeaveCurrentValue);
        CHECK(first.At(0.0, 0.1) && first.At(0.9, 0.1) && first.At(1.2, 0.19025));
    }
}

// 19041's initial value expressions: one computed once, before the first value of the animation it is of.
TEST(Expression19041_InitialValueExpressions)
{
    Scene s;
    Program program;
    program.Reference(c_hBag, 1, MilExpressionReference::Live, 0);
    CHECK_EQ(s.Expression(51, program, 512, E::Scalar, 1, 0), S_OK);
    const UINT mark[2] = {MilCmdBaseExpressionSetInitialValueExpression, 51};
    CHECK_EQ(s.Send(mark, sizeof(mark)), S_OK);
    CHECK_EQ(s.Target(51, c_hBag, 2), S_OK);
    const MilKeyframe rgLinear[2] = {Keyframe(0.0f, 1, 0.0f), Keyframe(1.0f, 1, 1.0f)};
    MILCMD_KEYFRAMEANIMATION_SETKEYFRAMEDATA19041 data = {};
    data.iterationCount = 1.0f;
    CHECK_EQ(s.Keyframes19041(50, rgLinear, 2, 0, data), S_OK);
    struct { MILCMD_BASEEXPRESSION_ADDINITIALVALUEEXPRESSIONS cmd; HMIL_RESOURCE h; } add = {
        {MilCmdBaseExpressionAddInitialValueExpressions, 50, 1}, 51};
    CHECK_EQ(s.Send(&add, sizeof(add)), S_OK);
    CHECK_EQ(s.SetBagScalar(1, 5.0f), S_OK);
    // On its own it is computed in no frame.
    CMilBaseExpressionDuce *pInitial = static_cast<CMilBaseExpressionDuce *>(s.server.Table()->GetResource(51, TYPE_EXPRESSION));
    CMilExpressionManager *pManager = s.server.pComposition->GetExpressionManager();
    CHECK(pInitial->m_fInitialValueExpression && !pInitial->m_output.fValid);
    CHECK_EQ(s.Playback(50, MilKeyframePlayback::Play, 0.0), S_OK);
    s.Frame(0.0);
    CHECK(s.BagScalar(2) == 5.0f);
    CHECK_EQ(s.SetBagScalar(1, 7.0f), S_OK);
    s.Frame(0.5);
    CHECK(s.BagScalar(2) == 5.0f);
    CHECK(fabs(s.Visual()->m_opacity - 0.5) < 2e-3);
    CHECK(pManager->IsPlaying());
    // A handle of no expression.
    add.h = c_hVisual;
    CHECK_EQ(s.Send(&add, sizeof(add)), UCEERR_MALFORMEDPACKET);
}

// 19041's interaction tracker (docs/CMilInteractionTrackerDuce.md), without a user's input.
namespace
{
struct Tracker : Scene
{
    static const HMIL_RESOURCE c_h = 60;
    CMilInteractionTrackerDuce *p = nullptr;

    // Limits of 0 and max, a scale from 0.5 to 4, and all the messages.
    explicit Tracker(float max, float decay = 0.5f)
    {
        Batch batch;
        batch.Create(c_h, TYPE_INTERACTIONTRACKER);
        MILCMD_NOTIFICATIONRESOURCE_SETCALLBACKID callback = {MilCmdNotificationResourceSetCallbackId, c_h, 9};
        batch.Add(&callback, sizeof(callback));
        MILCMD_INTERACTIONTRACKER_SETCALLBACKMASK mask = {MilCmdInteractionTrackerSetCallbackMask, c_h, 0x1003};
        batch.Add(&mask, sizeof(mask));
        MILCMD_INTERACTIONTRACKER_SETDECAYRATES rates = {MilCmdInteractionTrackerSetDecayRates, c_h,
                                                         {1.0f - decay, 1.0f - decay, 1.0f - decay}};
        batch.Add(&rates, sizeof(rates));
        MILCMD_RESOURCE_SETVALUEPROPERTY value = {MilCmdResourceSetValueProperty, c_h,
                                                  MilAnimatedProperty::TrackerMaxPosition, E::Vector2, {max, max}};
        batch.Add(&value, sizeof(value));
        MILCMD_RESOURCE_SETSCALARPROPERTY scalar = {MilCmdResourceSetScalarProperty, c_h,
                                                    MilAnimatedProperty::TrackerMinScale, 0.5f};
        batch.Add(&scalar, sizeof(scalar));
        scalar.property = MilAnimatedProperty::TrackerMaxScale;
        scalar.value = 4.0f;
        batch.Add(&scalar, sizeof(scalar));
        CHECK_EQ(batch.Submit(server), S_OK);
        p = static_cast<CMilInteractionTrackerDuce *>(server.Table()->GetResource(c_h, TYPE_INTERACTIONTRACKER));
    }
    void Position(float x, float y, INT id, UINT clamping = 0, UINT update = 0,
                  UINT command = MilCmdInteractionTrackerSetRequestedPosition)
    {
        MILCMD_INTERACTIONTRACKER_REQUESTPOSITION request = {command, c_h, x, y, clamping, update, id};
        CHECK_EQ(Send(&request, sizeof(request)), S_OK);
    }
    void ScaleTo(float scale, float x, float y, INT id, UINT command = MilCmdInteractionTrackerSetRequestedScale)
    {
        MILCMD_INTERACTIONTRACKER_REQUESTSCALE request = {command, c_h, scale, {x, y}, id};
        CHECK_EQ(Send(&request, sizeof(request)), S_OK);
    }
    void Impulse(float x, float y, INT id)
    {
        MILCMD_INTERACTIONTRACKER_POSITIONIMPULSE impulse = {MilCmdInteractionTrackerApplyPositionImpulse, c_h, x, y, id};
        CHECK_EQ(Send(&impulse, sizeof(impulse)), S_OK);
    }
    void Animate(UINT command, HMIL_RESOURCE h, INT id)
    {
        MILCMD_INTERACTIONTRACKER_REQUESTANIMATION animation = {command, c_h, TRUE, h, {}, 0, id};
        CHECK_EQ(Send(&animation, sizeof(animation)), S_OK);
    }
    // A modifier of an axis: while the condition holds, the value.
    void Modify(UINT modifier, UINT kind, float condition, float value)
    {
        Program yes, no;
        CHECK_EQ(Expression(70, yes.Scalar(condition), 1024, E::Scalar), S_OK);
        CHECK_EQ(Expression(71, no.Scalar(value), 1088, E::Scalar), S_OK);
        Batch batch;
        batch.Create(72, TYPE_CONDITIONALEXPRESSION);
        struct { MILCMD_CONDITIONALEXPRESSION_ADDCONDITIONS cmd; HMIL_RESOURCE rgh[2]; } add = {
            {MilCmdConditionalExpressionAddConditions, 72, 1}, {70, 71}};
        batch.Add(&add, sizeof(add));
        struct { MILCMD_INTERACTIONTRACKER_SETINERTIAMODIFIERS cmd; UINT kind; } set = {
            {MilCmdInteractionTrackerSetInertiaModifiers, c_h, modifier, 72, sizeof(UINT)}, kind};
        batch.Add(&set, sizeof(set));
        CHECK_EQ(batch.Submit(server), S_OK);
    }
    void Run(double from, double to)
    {
        for (double t = from; t < to; t += 1.0 / 60)
            Frame(t);
        Frame(to);
    }
    bool At(float x, float y, float scale, float tolerance = 1e-3f)
    {
        if (fabsf(p->m_rgPosition[0] - x) <= tolerance && fabsf(p->m_rgPosition[1] - y) <= tolerance &&
            fabsf(p->m_scale - scale) <= tolerance)
            return true;
        printf("(%g, %g) %g, not (%g, %g) %g\n", p->m_rgPosition[0], p->m_rgPosition[1], p->m_scale, x, y, scale);
        return false;
    }
    // The tracker's messages since the last call: a letter each (V values, N inertia, R ignored, I idle, C custom), with
    // the request's id.
    UINT cSeen = 0;
    bool Told(const char *pszExpected)
    {
        char sz[256] = "";
        const FakeChannel &channel = server.channel;
        for (; cSeen < channel.m_cMessages; ++cSeen)
        {
            const MIL_MESSAGE &message = channel.m_rgMessages[cSeen];
            if (message.type != MilMessageClass::InteractionTrackerChange)
                continue;
            const auto &change = message.interactionTrackerChange;
            char szOne[16];
            sprintf_s(szOne, "%c%d ", "VNRIUC"[change.callback], change.requestId);
            strcat_s(sz, szOne);
        }
        if (!strcmp(sz, pszExpected))
            return true;
        printf("told '%s', not '%s'\n", sz, pszExpected);
        return false;
    }
};
}

TEST(Expression19041_InteractionTrackerRequests)
{
    Tracker t(1000.0f);
    t.Frame(0.0);
    CHECK(t.At(0, 0, 1) && t.Told(""));
    // Within the limits, and past them on request, for a frame: then it comes back.
    t.Position(200, 2000, 1);
    CHECK(t.At(200, 1000, 1));
    t.Frame(0.1);
    CHECK(t.Told("V1 "));
    t.Position(50, -30, 2, 0, 0, MilCmdInteractionTrackerSetRequestedDeltaPosition);
    CHECK(t.At(250, 970, 1));
    // About a point of the content: it stays where it is, (position + point) / scale.
    t.Position(100, 100, 3);
    t.ScaleTo(2.0f, 50, 0, 4);
    CHECK(t.At((100.0f + 50) * 2 - 50, 200, 2));
    t.ScaleTo(9.0f, 0, 0, 5);
    CHECK(t.At(500, 400, 4));
    t.Position(1100, 0, 6, MilTrackerClamping::Disabled);
    t.Frame(0.2);
    // It is back within the limits after the frame, but expressions keep the position asked for.
    CHECK(t.At(1000, 0, 4) && t.p->m_rgShownPosition[0] == 1100);
    // A greater minimum moves the maximum.
    MILCMD_RESOURCE_SETVALUEPROPERTY value = {MilCmdResourceSetValueProperty, Tracker::c_h,
                                              MilAnimatedProperty::TrackerMinPosition, E::Vector2, {1200, 10}};
    CHECK_EQ(t.Send(&value, sizeof(value)), S_OK);
    CHECK(t.At(1200, 10, 4) && t.p->m_rgMaxPosition[0] == 1200 && t.p->m_rgMaxPosition[1] == 1000);
    // Only what is past the place is shifted.
    struct { MILCMD_INTERACTIONTRACKER_APPLYPOSITIONSHIFT cmd; MilInteractionTrackerShift rg[2]; } shift = {
        {MilCmdInteractionTrackerApplyPositionShift, Tracker::c_h, 2}, {{0, -50, 1000}, {1, 5, 500}}};
    CHECK_EQ(t.Send(&shift, sizeof(shift)), S_OK);
    CHECK(t.At(1150, 10, 4));
    shift.rg[1].axis = 2;
    CHECK_EQ(t.Send(&shift, sizeof(shift)), UCEERR_MALFORMEDPACKET);
}

// Trackers bound to each other: the values of the bound axes, the leader's states, and the end of the binding.
TEST(Expression19041_InteractionTrackerBindings)
{
    Tracker t(1000);
    const HMIL_RESOURCE c_hOther = 61;
    Batch batch;
    batch.Create(c_hOther, TYPE_INTERACTIONTRACKER);
    MILCMD_RESOURCE_SETVALUEPROPERTY limit = {MilCmdResourceSetValueProperty, c_hOther,
                                              MilAnimatedProperty::TrackerMaxPosition, E::Vector2, {1000, 1000}};
    batch.Add(&limit, sizeof(limit));
    CHECK_EQ(batch.Submit(t.server), S_OK);
    auto *pOther = static_cast<CMilInteractionTrackerDuce *>(t.server.Table()->GetResource(c_hOther, TYPE_INTERACTIONTRACKER));
    t.Position(50, 40, 1);
    MILCMD_INTERACTIONTRACKER_SETBINDING bind = {MilCmdInteractionTrackerSetBinding, Tracker::c_h, c_hOther, 1};
    CHECK_EQ(t.Send(&bind, sizeof(bind)), S_OK);
    CHECK(pOther->m_rgPosition[0] == 50 && pOther->m_rgPosition[1] == 0);
    t.Frame(0);
    t.Position(70, 60, 2);
    CHECK(pOther->m_rgPosition[0] == 70 && pOther->m_rgPosition[1] == 0);
    t.Impulse(100, 100, 3);
    t.Run(0.1, 0.5);
    CHECK(t.p->m_state == MilInteractionTrackerState::Inertia && pOther->m_state == MilInteractionTrackerState::Inertia);
    CHECK(t.p->m_rgPosition[0] > 71 && pOther->m_rgPosition[0] == t.p->m_rgPosition[0] && pOther->m_rgPosition[1] == 0);
    // The one that follows stops; the one that led goes on alone.
    bind.axes = 0;
    CHECK_EQ(t.Send(&bind, sizeof(bind)), S_OK);
    const float stopped = pOther->m_rgPosition[0];
    t.Run(0.6, 0.8);
    CHECK(pOther->m_state == MilInteractionTrackerState::Idle && pOther->m_rgPosition[0] == stopped);
    CHECK(t.p->m_state == MilInteractionTrackerState::Inertia && t.p->m_rgPosition[0] > stopped);
    // Itself, and no tracker.
    bind.axes = 7;
    bind.hOther = Tracker::c_h;
    CHECK_EQ(t.Send(&bind, sizeof(bind)), UCEERR_MALFORMEDPACKET);
    bind.hOther = 99;
    CHECK(FAILED(t.Send(&bind, sizeof(bind))));
}

TEST(Expression19041_InteractionTrackerInertia)
{
    const double ln2 = 0.6931471805599453;
    {
        // Half the velocity left after each second, until 30 pixels a second.
        Tracker t(10000.0f);
        t.Frame(0.0);
        t.Impulse(1000, 0, 1);
        t.Frame(0.0);
        CHECK(t.Told("N1 ") && t.At(0, 0, 1) && t.Playing());
        t.Frame(1.0);
        CHECK(t.At(static_cast<float>(500 / ln2), 0, 1, 0.05f) && t.Told("V1 "));
        CMilExpressionValue rest;
        CHECK_EQ(t.p->GetSourcePropertyValue(MilAnimatedProperty::TrackerNaturalRestingPosition, &rest), S_OK);
        CHECK_NEAR(rest.rgf[0], static_cast<float>(970 / ln2), 0.1f);
        t.Frame(5.0);
        CHECK(t.p->m_state == MilInteractionTrackerState::Inertia);
        t.Frame(5.1);
        CHECK(t.At(static_cast<float>(970 / ln2), 0, 1, 0.1f) && t.p->m_state == MilInteractionTrackerState::Idle);
        t.Frame(5.2);
        t.Frame(5.3);
        CHECK(t.Told("V1 V1 I1 ") && !t.Playing());
    }
    {
        // Past the limit, and back to it.
        Tracker t(100.0f);
        t.Frame(0.0);
        t.Impulse(2000, 0, 1);
        float greatest = 0.0f;
        for (UINT i = 0; i <= 120; ++i)
        {
            t.Frame(i / 60.0);
            greatest = t.p->m_rgPosition[0] > greatest ? t.p->m_rgPosition[0] : greatest;
        }
        CHECK(greatest > 110 && greatest < 200);
        CHECK(t.At(100, 0, 1) && t.p->m_state == MilInteractionTrackerState::Idle);
    }
    {
        // The scale's, about a point: the position follows, and that point of the content stays.
        Tracker t(10000.0f);
        t.Position(100, 100, 1);
        t.ScaleTo(1.0f, 60, 40, 2, MilCmdInteractionTrackerApplyScaleImpulse);
        t.Run(0.0, 10.0);
        const float scale = t.p->m_scale;
        CHECK_NEAR(scale, static_cast<float>(1 + 0.95 / ln2), 0.01f);
        CHECK(t.At(160 * scale - 60, 140 * scale - 40, scale, 0.5f));
    }
    {
        // A resting value, by a condition; and one that does not hold.
        Tracker t(10000.0f);
        t.Modify(0, MilInertiaModifierKind::RestingValue, 1.0f, 300.0f);
        t.Impulse(1000, 1000, 1);
        t.Run(0.0, 6.0);
        CHECK(t.At(300, static_cast<float>(970 / ln2), 1, 0.2f));
        Tracker none(10000.0f);
        none.Modify(0, MilInertiaModifierKind::RestingValue, 0.0f, 300.0f);
        none.Impulse(1000, 0, 1);
        none.Run(0.0, 6.0);
        CHECK(none.At(static_cast<float>(970 / ln2), 0, 1, 0.2f));
    }
    {
        // An acceleration: 100 a second squared, for 20 s at most.
        Tracker t(10000.0f);
        t.Modify(1, MilInertiaModifierKind::Motion, 1.0f, 100.0f);
        t.Impulse(0, 100, 1);
        t.Run(0.0, 2.0);
        CHECK(t.At(0, 100 * 2.0f + 50 * 4.0f, 1, 5.0f));
    }
}

TEST(Expression19041_InteractionTrackerAnimations)
{
    Tracker t(100.0f);
    t.Frame(0.0);
    CHECK_EQ(t.SetBagScalar(1, 1.0f), S_OK);
    // The position to (80, 200): past the limit when it ends, so inertia brings it back.
    const MilKeyframe rg[2] = {Keyframe(0.0f, MilKeyframeValueKind::Vector3, 0, 0),
                               Keyframe(1.0f, MilKeyframeValueKind::Vector3, 80, 200)};
    CHECK_EQ(t.Keyframes(50, E::Vector3, rg, 2, 0), S_OK);
    CHECK_EQ(t.Target(50, Tracker::c_h, MilAnimatedProperty::TrackerPosition), S_OK);
    CHECK_EQ(t.Playback(50, MilKeyframePlayback::Play, 0.0), S_OK);
    t.Animate(MilCmdInteractionTrackerSetPositionAnimation, 50, 3);
    CHECK(t.p->m_state == MilInteractionTrackerState::CustomAnimation);
    t.Frame(0.0);
    t.Frame(0.5);
    CHECK(t.At(40, 100, 1) && t.Told("C3 V3 "));
    t.Frame(1.0);
    CHECK(t.At(80, 200, 1) && t.p->m_state == MilInteractionTrackerState::Inertia);
    t.Run(1.0, 4.0);
    CHECK(t.At(80, 100, 1) && t.p->m_state == MilInteractionTrackerState::Idle);

    // A request ends the next one, which moves it no more.
    CHECK_EQ(t.Keyframes(51, E::Vector3, rg, 2, 128), S_OK);
    CHECK_EQ(t.Target(51, Tracker::c_h, MilAnimatedProperty::TrackerPosition), S_OK);
    CHECK_EQ(t.Playback(51, MilKeyframePlayback::Play, 4.0), S_OK);
    t.Animate(MilCmdInteractionTrackerSetPositionAnimation, 51, 4);
    t.Frame(4.25);
    CHECK(t.At(20, 50, 1));
    t.Position(7, 8, 5);
    t.Frame(4.5);
    CHECK(t.At(7, 8, 1) && t.p->m_state == MilInteractionTrackerState::Idle);
}

TEST(Expression19041_KeyframePlayback)
{
    const MilKeyframe rgLinear[2] = {Keyframe(0.0f, 1, 0.0f), Keyframe(1.0f, 1, 1.0f)};
    struct Animation : Scene
    {
        Animation(const MilKeyframe *rg, float iterations, UINT direction, float delay = 0.0f, UINT delayBehavior = 0,
                  UINT stop = MilKeyframeStopBehavior::LeaveCurrentValue)
        {
            MILCMD_KEYFRAMEANIMATION_SETKEYFRAMEDATA19041 data = {};
            data.iterationCount = iterations;
            data.direction = direction;
            data.delay = delay;
            data.delayBehavior = delayBehavior;
            data.stopBehavior = stop;
            Visual()->SetOpacity(0.6f);
            CHECK_EQ(Keyframes19041(50, rg, 2, 0, data), S_OK);
        }
        bool At(double seconds, float value)
        {
            Frame(seconds);
            const float alpha = static_cast<float>(Visual()->m_opacity);
            if (fabsf(alpha - value) < 2e-3f)
                return true;
            printf("at %g: %g, not %g\n", seconds, alpha, value);
            return false;
        }
    };
    {
        Animation a(rgLinear, 2.0f, MilKeyframeDirection::Reverse);
        CHECK_EQ(a.Playback(50, MilKeyframePlayback::Play, 0.0), S_OK);
        CHECK(a.At(0.0, 1.0f) && a.At(0.25, 0.75f) && a.At(0.9, 0.1f) && a.At(1.25, 0.0f) && a.At(1.5, 0.5f));
        CHECK(a.At(2.1, 0.0f) && !a.Playing());
    }
    {
        // Two and a half iterations, forth and back: it ends in the middle of the third.
        Animation a(rgLinear, 2.5f, MilKeyframeDirection::Alternate);
        CHECK_EQ(a.Playback(50, MilKeyframePlayback::Play, 0.0), S_OK);
        CHECK(a.At(0.0, 0.0f) && a.At(0.75, 0.75f) && a.At(1.0, 1.0f) && a.At(1.25, 0.75f) && a.At(2.0, 0.0f));
        CHECK(a.At(2.25, 0.25f) && a.Playing() && a.At(2.75, 0.5f) && !a.Playing());
    }
    {
        Animation a(rgLinear, -1.0f, MilKeyframeDirection::AlternateReverse);
        CHECK_EQ(a.Playback(50, MilKeyframePlayback::Play, 0.0), S_OK);
        CHECK(a.At(0.0, 1.0f) && a.At(0.25, 0.75f) && a.At(1.0, 0.0f) && a.At(1.25, 0.25f));
        // A long frame shows the end of the iteration it was in, and passes several.
        CHECK(a.At(4.5, 1.0f) && a.At(4.75, 0.25f) && a.Playing());
    }
    {
        // The delay: the target's own value, or the first keyframe's.
        Animation own(rgLinear, 1.0f, MilKeyframeDirection::Normal, 1.0f, MilKeyframeDelayBehavior::TargetsOwnValue);
        CHECK_EQ(own.Playback(50, MilKeyframePlayback::Play, 0.0), S_OK);
        CHECK(own.At(0.0, 0.6f) && own.At(0.9, 0.6f) && own.At(1.25, 0.25f));
        Animation first(rgLinear, 1.0f, MilKeyframeDirection::Normal, 1.0f, MilKeyframeDelayBehavior::InitialValue);
        CHECK_EQ(first.Playback(50, MilKeyframePlayback::Play, 0.0), S_OK);
        CHECK(first.At(0.0, 0.0f) && first.At(0.9, 0.0f) && first.At(1.25, 0.25f));
    }
    {
        // Paused, then moved by its controller: over both ways of an alternating one, and to the end and back.
        Animation a(rgLinear, 2.0f, MilKeyframeDirection::Alternate);
        CHECK_EQ(a.Playback(50, MilKeyframePlayback::Pause, 0.0), S_OK);
        CHECK_EQ(a.SetFloat(MilCmdKeyframeAnimationSetProgress, 50, 0.25f), S_OK);
        CHECK(a.At(0.0, 0.5f) && a.At(0.5, 0.5f));
        CHECK_EQ(a.SetFloat(MilCmdKeyframeAnimationSetProgress, 50, 0.875f), S_OK);
        CHECK(a.At(1.0, 0.25f));
        CHECK_EQ(a.SetFloat(MilCmdKeyframeAnimationSetProgress, 50, 1.0f), S_OK);
        CHECK(a.At(1.5, 0.0f) && a.At(1.6, 0.0f));
        CHECK_EQ(a.SetFloat(MilCmdKeyframeAnimationSetProgress, 50, 0.4f), S_OK);
        CHECK(a.At(1.7, 0.8f));
        CHECK_EQ(a.Playback(50, MilKeyframePlayback::Play, 0.0), S_OK);
        CHECK(a.At(1.7, 0.8f) && a.At(1.8, 0.9f));
    }
    {
        // A progress over the delay too, a time seek, and playback at twice the rate and back.
        Animation a(rgLinear, 1.0f, MilKeyframeDirection::Normal, 1.0f);
        MILCMD_KEYFRAMEANIMATION_SETPROGRESSBEHAVIOR behavior = {MilCmdKeyframeAnimationSetProgressBehavior, 50, 1};
        CHECK_EQ(a.Send(&behavior, sizeof(behavior)), S_OK);
        CHECK_EQ(a.Playback(50, MilKeyframePlayback::Pause, 0.0), S_OK);
        CHECK_EQ(a.SetFloat(MilCmdKeyframeAnimationSetProgress, 50, 0.75f), S_OK);
        CHECK(a.At(0.0, 0.5f));
        MILCMD_KEYFRAMEANIMATION_SETSEEKSTATE seek = {MilCmdKeyframeAnimationSetSeekState, 50, 0, 12000000, 1};
        CHECK_EQ(a.Send(&seek, sizeof(seek)), S_OK);
        CHECK(a.At(0.5, 0.2f));
        CHECK_EQ(a.SetFloat(MilCmdKeyframeAnimationSetPlaybackRate, 50, 2.0f), S_OK);
        CHECK_EQ(a.Playback(50, MilKeyframePlayback::Play, 0.0), S_OK);
        a.Frame(0.5);
        a.Frame(0.5);
        CHECK(a.At(0.75, 0.7f));
        CHECK_EQ(a.SetFloat(MilCmdKeyframeAnimationSetPlaybackRate, 50, -1.0f), S_OK);
        CHECK(a.At(1.25, 0.2f) && a.Playing() && a.At(1.5, 0.0f) && !a.Playing());
    }
    {
        // What it is stopped at when its application lets go.
        Animation a(rgLinear, 1.0f, MilKeyframeDirection::Normal, 0.0f, 0, MilKeyframeStopBehavior::SetToFinalValue);
        CHECK_EQ(a.Playback(50, MilKeyframePlayback::Play, 0.0), S_OK);
        CHECK(a.At(0.0, 0.0f) && a.At(0.5, 0.5f));
        MILCMD_BASEEXPRESSION_SETBINDINGBROKEN broken = {MilCmdBaseExpressionSetBindingBroken, 50, 1};
        CHECK_EQ(a.Send(&broken, sizeof(broken)), S_OK);
        CHECK(a.At(0.6, 1.0f) && a.At(0.7, 1.0f) && !a.Playing());
    }
}

// 19041 CExpression (0x94/0x95/0x96, 19041 opcodes + 19041 cache types) and CKeyframeAnimation (0xE6 with StartingValue
// keyframe + playback rate + completion notification).
TEST(Expression19041_ExpressionsAndKeyframes)
{
    Scene scene;
    if (!scene.fReady)
        return;

    // 1. 19041 CExpression: if (bag[1] > 5.0) then bag[1] * 2.0 else 1.0 -> Visual.Opacity.
    CHECK_EQ(scene.SetBagScalar(1, 3.0f), S_OK);
    const HMIL_RESOURCE hExpr = 80;
    {
        Batch b;
        b.Create(hExpr, TYPE_EXPRESSION);
        CHECK_EQ(b.Submit(scene.server), S_OK);
    }
    MILCMD_BASEEXPRESSION_SETTARGET19041 tgt = {};
    tgt.type = MilCmdBaseExpressionSetTarget19041;
    tgt.handle = hExpr;
    tgt.fHasTarget = 1;
    tgt.hTarget = c_hVisual;
    tgt.property = MilAnimatedProperty::VisualOpacity;
    tgt.outputType = E::Scalar;
    CHECK_EQ(scene.Send(&tgt, sizeof(tgt)), S_OK);

    struct SourcesCmd { MILCMD_EXPRESSION_SETSOURCES hdr; HMIL_RESOURCE h; };
    SourcesCmd srcs = {{MilCmdExpressionSetSources, hExpr, 1, 1}, c_hBag};
    CHECK_EQ(scene.Send(&srcs, sizeof(srcs)), S_OK);

    struct RefCmd { MILCMD_EXPRESSION_SETREFERENCEINFO hdr; MilExpressionReferenceInfo19041 ref; };
    RefCmd refs = {{MilCmdExpressionSetReferenceInfo, hExpr, 1, 1}, {1, 134, MilExpressionReference::Live, 0, 0, 0}};
    CHECK_EQ(scene.Send(&refs, sizeof(refs)), S_OK);

    // Build 19041 bytecode:
    // Ref(0), Scalar(5.0), GreaterThan(57), Conditional(cbTrue=20, cbFalse=8)
    //   True:  Ref(0) [8B], Scalar(2.0) [8B], Mul(15) [4B] = 20B
    //   False: Scalar(1.0) [8B] = 8B
    Program prog;
    UINT opRef = 9, refIdx = 0, opScalar = 1, opGt = 57, opCond = 51, cbTrue = 20, cbFalse = 8, opMul = 15;
    float f5 = 5.0f, f2 = 2.0f, f1 = 1.0f;
    prog.Bytes(&opRef, 4).Bytes(&refIdx, 4)
        .Bytes(&opScalar, 4).Bytes(&f5, 4)
        .Bytes(&opGt, 4)
        .Bytes(&opCond, 4).Bytes(&cbTrue, 4).Bytes(&cbFalse, 4)
        .Bytes(&opRef, 4).Bytes(&refIdx, 4)
        .Bytes(&opScalar, 4).Bytes(&f2, 4)
        .Bytes(&opMul, 4)
        .Bytes(&opScalar, 4).Bytes(&f1, 4);
    memcpy(scene.rgpb[0], prog.rgb, prog.cb);

    MILCMD_EXPRESSION_SETNODESINFO19041 nodes = {};
    nodes.type = MilCmdExpressionSetNodesInfo19041;
    nodes.handle = hExpr;
    nodes.hNodeSection = c_hSection;
    nodes.cbNodes = prog.cb;
    nodes.ibNodes = 0;
    nodes.hCacheSection = c_hCache;
    nodes.cbCache = 64;
    nodes.ibCache = 0;
    nodes.fClearCache = 1;
    nodes.cCacheEntries = 1;
    nodes.fMustRecompute = 1;
    CHECK_EQ(scene.Send(&nodes, sizeof(nodes)), S_OK);

    scene.Frame(0.0);
    CHECK(fabsf(static_cast<float>(scene.Visual()->m_opacity) - 1.0f) < 1e-4f);
    // Cache entry 0 should have been written with 19041 Scalar type (18).
    UINT cachedType = 0;
    memcpy(&cachedType, scene.rgpb[1], 4);
    CHECK_EQ(cachedType, 18u);

    CHECK_EQ(scene.SetBagScalar(1, 6.0f), S_OK);
    scene.Frame(0.1);
    CHECK(fabsf(static_cast<float>(scene.Visual()->m_opacity) - 12.0f) < 1e-4f);

    // Detach expression before keyframe test.
    tgt.fHasTarget = 0;
    tgt.hTarget = 0;
    CHECK_EQ(scene.Send(&tgt, sizeof(tgt)), S_OK);

    // 2. 19041 CKeyframeAnimation with StartingValue (kind 3) -> Constant 0.25 (kind 1) over 1.0s.
    scene.Visual()->SetOpacity(0.75f);
    const HMIL_RESOURCE hKf = 81;
    {
        Batch b;
        b.Create(hKf, TYPE_KEYFRAMEANIMATION);
        CHECK_EQ(b.Submit(scene.server), S_OK);
    }
    CHECK_EQ(scene.Callback(hKf, 42), S_OK);
    MILCMD_BASEEXPRESSION_SETTARGET19041 kfTgt = {};
    kfTgt.type = MilCmdBaseExpressionSetTarget19041;
    kfTgt.handle = hKf;
    kfTgt.fHasTarget = 1;
    kfTgt.hTarget = c_hVisual;
    kfTgt.property = MilAnimatedProperty::VisualOpacity;
    kfTgt.outputType = E::Scalar;
    CHECK_EQ(scene.Send(&kfTgt, sizeof(kfTgt)), S_OK);

    MilKeyframe kfs[2] = {};
    kfs[0].time = 0.0f;
    kfs[0].interpolation = 0;
    kfs[0].valueKind = 3; // StartingValue (0.75f)
    kfs[1].time = 1.0f;
    kfs[1].interpolation = 0;
    kfs[1].valueKind = 1; // Constant
    kfs[1].rgf[0] = 0.25f;
    memcpy(scene.rgpb[0] + 512, kfs, sizeof(kfs));

    MILCMD_KEYFRAMEANIMATION_SETKEYFRAMEDATA19041 kfCmd = {};
    kfCmd.type = MilCmdKeyframeAnimationSetKeyframeData19041;
    kfCmd.handle = hKf;
    kfCmd.cKeyframes = 2;
    kfCmd.hSection = c_hSection;
    kfCmd.ibKeyframes = 512;
    kfCmd.cbKeyframes = sizeof(kfs);
    kfCmd.delay = 0.0f;
    kfCmd.iterationCount = 1.0f;
    kfCmd.direction = 0;
    kfCmd.stopBehavior = MilKeyframeStopBehavior::SetToFinalValue;
    CHECK_EQ(scene.Send(&kfCmd, sizeof(kfCmd)), S_OK);

    scene.SetTime(1.0);
    MILCMD_KEYFRAMEANIMATION_UPDATEPLAYBACKSTATE play = {
        MilCmdKeyframeAnimationUpdatePlaybackState, hKf, MilKeyframePlayback::Play, 0, 1};
    CHECK_EQ(scene.Send(&play, sizeof(play)), S_OK);

    UINT cMsgBefore = scene.server.channel.m_cMessages;
    scene.Frame(1.0);
    CHECK(fabsf(static_cast<float>(scene.Visual()->m_opacity) - 0.75f) < 1e-4f);
    scene.Frame(1.5);
    CHECK(fabsf(static_cast<float>(scene.Visual()->m_opacity) - 0.50f) < 1e-3f);
    scene.Frame(2.1);
    CHECK(fabsf(static_cast<float>(scene.Visual()->m_opacity) - 0.25f) < 1e-4f);
    CHECK(scene.server.channel.m_cMessages > cMsgBefore);
    CHECK_EQ(scene.server.channel.m_rgMessages[scene.server.channel.m_cMessages - 1].expressionStateChange.event,
             static_cast<UINT>(MilExpressionEvent::Completed));

    // 3. 19041 Matrix3x2 * Matrix3x2 and Matrix4x4(Matrix3x2) promotion (used by XAML ScrollViewer / StartMenu).
    CMilExpressionValueStack stack;
    float mA[6] = {2.0f, 0.0f, 0.0f, 2.0f, 10.0f, 20.0f};
    float mB[6] = {1.0f, 0.0f, 0.0f, 1.0f, 5.0f, -5.0f};
    CHECK_EQ(stack.PushValue(E::Matrix3x2, mA), S_OK);
    CHECK_EQ(stack.PushValue(E::Matrix3x2, mB), S_OK);
    CHECK_EQ(stack.Multiply19041(), S_OK);
    CHECK_EQ(stack.Top().type, static_cast<UINT>(E::Matrix3x2));
    CHECK(fabsf(stack.Top().rgf[0] - 2.0f) < 1e-5f && fabsf(stack.Top().rgf[4] - 15.0f) < 1e-5f &&
          fabsf(stack.Top().rgf[5] - 15.0f) < 1e-5f);
    CHECK_EQ(stack.MakeMatrix4x4_19041(), S_OK);
    CHECK_EQ(stack.Top().type, static_cast<UINT>(E::Matrix4x4));
    CHECK(fabsf(stack.Top().rgf[0] - 2.0f) < 1e-5f && fabsf(stack.Top().rgf[5] - 2.0f) < 1e-5f &&
          fabsf(stack.Top().rgf[10] - 1.0f) < 1e-5f && fabsf(stack.Top().rgf[12] - 15.0f) < 1e-5f &&
          fabsf(stack.Top().rgf[15] - 1.0f) < 1e-5f);

    // 4. 19041 Swizzle (op 101: kind at +4, cIndices at +8, data at +12): Vector3(3, 7, 11).y -> 7.0f.
    const HMIL_RESOURCE hSwiz = 82;
    {
        Batch b;
        b.Create(hSwiz, TYPE_EXPRESSION);
        CHECK_EQ(b.Submit(scene.server), S_OK);
    }
    MILCMD_BASEEXPRESSION_SETTARGET19041 swizTgt = {};
    swizTgt.type = MilCmdBaseExpressionSetTarget19041;
    swizTgt.handle = hSwiz;
    swizTgt.fHasTarget = 1;
    swizTgt.hTarget = c_hVisual;
    swizTgt.property = MilAnimatedProperty::VisualOpacity;
    swizTgt.outputType = E::Scalar;
    CHECK_EQ(scene.Send(&swizTgt, sizeof(swizTgt)), S_OK);

    Program swizProg;
    UINT opVec3 = 3, opSwiz = 101, kindVec = 1, cIdx = 1, idxY = 1;
    float v3[3] = {3.0f, 7.0f, 11.0f};
    swizProg.Bytes(&opVec3, 4).Bytes(v3, sizeof(v3))
        .Bytes(&opSwiz, 4).Bytes(&kindVec, 4).Bytes(&cIdx, 4).Bytes(&idxY, 4);
    memcpy(scene.rgpb[0] + 1024, swizProg.rgb, swizProg.cb);

    MILCMD_EXPRESSION_SETNODESINFO19041 swizNodes = {};
    swizNodes.type = MilCmdExpressionSetNodesInfo19041;
    swizNodes.handle = hSwiz;
    swizNodes.hNodeSection = c_hSection;
    swizNodes.cbNodes = swizProg.cb;
    swizNodes.ibNodes = 1024;
    swizNodes.fMustRecompute = 1;
    CHECK_EQ(scene.Send(&swizNodes, sizeof(swizNodes)), S_OK);

    scene.Frame(3.0);
    CHECK(fabsf(static_cast<float>(scene.Visual()->m_opacity) - 7.0f) < 1e-4f);
}

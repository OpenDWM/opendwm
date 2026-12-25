// PORT10: build 10240's DirectComposition stream (docs/dcomp-plan.md §5.1): the header list KernelFrame reads, and the
// rows DCompDecoder translates each command of an application channel with. Included once, by DCompStream.cpp, which
// lists it with the builds it covers.
//
// Read from 10240's binaries (shared/dll/win10_10240/; docs/dcompmap.md, generated) and checked against the D0 tapes
// (tools/win10/tape10/dcomptape.py). Sizes are command sizes (docs/dcompmap.md's): from the opcode, without the item's
// size DWORD. The rows cover every opcode of the D0 tapes' application channels, and those a takeover's log named
// unknown (D2g); a row marked with a phase (D2c, D3, ...) is unsupported until that phase.

namespace
{
using namespace DCompStream;

#define COPY(op, cb, ours, cbOurs, ...)     {op, cb, false, ActCopy, ours, cbOurs, {__VA_ARGS__}}
#define COPYV(op, cb, ours, cbOurs, ...)    {op, cb, true, ActCopy, ours, cbOurs, {__VA_ARGS__}}
#define ROW(op, cb, action)                 {op, cb, false, action, 0, 0, {}}
#define ROWV(op, cb, action)                {op, cb, true, action, 0, 0, {}}

const OpRow c_rgOps10240[] =
{
    // PARTITION_FORCERENDER {four flags @+4, +8, +12, +16}, which win32kbase's CSystemChannel::ForceRender 0x1C00D6B38
    // puts on the system channel: from NtDCompositionEnableDDASupport (0x1C00D56A0) with +8 set, when a Desktop
    // Duplication client arrives (platform/Duplication.h), and from DCompositionForceRender (0x1C00D5290) without.
    // 10240's dwmcore renders all of the next frame either way (Partition_ForceRender 0x180095480 →
    // CComposition::ForceFullRender 0x180095468: its duplication targets for +8, else every target); its other flags
    // set state of 10240's renderer (render target manager +117 and +118, hardware protection) that ours does not have.
    ROW(0x05, 20, ActForceRender),
    // Telemetry (PARTITION_TELEMETRY*: touch interactions, 0x07-0x09, the kernel's CTelemetryInfo; the animation scenario
    // references): 10240 records them for its diagnostics, nothing on screen.
    ROWV(0x07, 4, ActIgnore),
    ROW(0x08, 44, ActIgnore),
    ROW(0x09, 12, ActIgnore),
    ROWV(0x0B, 4, ActIgnore),
    ROWV(0x0C, 4, ActIgnore),
    ROW(0x0D, 28, ActIgnore),
    ROW(0x0E, 28, ActIgnore),
    // PARTITION_SYNCHRONIZE {HANDLE event @+4, flag @+12}: KernelFrame sets and closes the event.
    ROW(0x11, 16, ActSynchronize),
    // CHANNEL_CREATERESOURCE, CHANNEL_DELETERESOURCE {handle, type}: Windows 7's 0x0A and 0x0B, the same layout.
    {0x12, 12, false, ActCreate, MilCmdChannelCreateResource, 12, {}},
    {0x13, 12, false, ActDelete, MilCmdChannelDeleteResource, 12, {}},
    // CHANNEL_DUPLICATEHANDLEONTARGET {source channel, source handle, handle here} (10240 dwmcore
    // CComposition::Channel_DuplicateHandleOnTarget 0x18004C3B4): Windows 7's CHANNEL_DUPLICATEHANDLE on the source
    // channel {handle, target channel, duplicate}.
    {0x15, 16, false, ActDuplicate, MilCmdChannelDuplicateHandle, 16, {}},
    // CHANNEL_SETCALLBACKID {conversation, item, kind, process id} (CComposition::Channel_SetCallbackId 0x18004C324;
    // dcomp's CMessageConversationHost::Initialize sends it, through NtDCompositionSetChannelCallbackId): kind 1 names
    // the application's CoreMessaging conversation its animations' messages go to (AppMessages.h); kind 0, a
    // Windows.UI.Composition compositor's for its batches, is on no tape and not kept.
    ROW(0x17, 20, ActCallbackId),

    // Visuals (10240 CVisual).
    // VISUAL_SETOFFSET {x, y, z doubles}: OpenDWM's extended form, the same layout.
    COPY(0x27, 32, MilCmdVisualSetOffset, 32, {8, 8, 24}),
    // VISUAL_SETRELATIVEOFFSET, VISUAL_SETSIZE, VISUAL_SETRELATIVESIZE {two doubles}: OpenDWM's own.
    COPY(0x28, 24, MilCmdVisualSetRelativeOffset, 24, {8, 8, 16}),
    COPY(0x29, 24, MilCmdVisualSetSize, 24, {8, 8, 16}),
    COPY(0x2A, 24, MilCmdVisualSetRelativeSize, 24, {8, 8, 16}),
    // VISUAL_SETTRANSFORM {transform}: a 2D or 3D transform (OpenDWM's extended VISUAL_SETTRANSFORM).
    COPY(0x2B, 12, MilCmdVisualSetTransform, 12, {8, 8, 4}),
    // VISUAL_SETTRANSFORMPARENT {visual} (CVisual::ProcessSetTransformParent 0x18002BF4C; the kernel's
    // CVisualMarshaler::EmitTransformParent 0x1C0022D58): OpenDWM's, the same layout (D5c: XAML's sticky list headers,
    // Start's All apps).
    COPY(0x2C, 12, MilCmdVisualSetTransformParent, 16, {8, 8, 4}),
    // VISUAL_SETEFFECT {effect}: an effect group or a 3D transform (CVisual::ProcessSetEffect 0x18002C020).
    COPY(0x2D, 12, MilCmdVisualSetEffect, 12, {8, 8, 4}),
    // VISUAL_SETCLIP {geometry}
    COPY(0x2E, 12, MilCmdVisualSetClip, 12, {8, 8, 4}),
    // VISUAL_SETRENDEROPTIONS {flags, interpolation, border, two fields the kernel leaves 0, composite, opacity,
    // backface, transform mode, property 31, 0} (CVisual::ProcessSetRenderOptions 0x18002C0C0; the kernel's
    // CVisualMarshaler::EmitRenderOptions 0x1C0022A80 from dcomp's IDCompositionVisual setters): OpenDWM's
    // VISUAL_SETMODES {flags, interpolation, composite, opacity, backface, transform mode, border}, 10240's flags and
    // values (the border mode since D7c-edges).
    COPY(0x2F, 52, MilCmdVisualSetModes, 36, {8, 8, 8}, {28, 16, 16}, {16, 32, 4}),
    // VISUAL_SETOPTIONS {transparent for input, pixel snapping} (CVisual::ProcessSetOptions 0x18002C188): OpenDWM's, the
    // same layout (D7b).
    COPY(0x30, 16, MilCmdVisualSetOptions, 16, {8, 8, 8}),
    // VISUAL_SETCONTENT {content}: a primitive group (OpenDWM's extended VISUAL_SETCONTENT; CVisual::ProcessSetContent
    // 0x18002C220).
    COPY(0x31, 12, MilCmdVisualSetContent, 12, {8, 8, 4}),
    // VISUAL_REMOVEALLCHILDREN {}, VISUAL_REMOVECHILD {child}, VISUAL_INSERTCHILDAT {child, index}: Windows 7's, the
    // same layouts; the index is the position among the children (10240 CVisual::InsertChildAt 0x18002AF60).
    COPY(0x32, 8, MilCmdVisualRemoveAllChildren, 8, {}),
    COPY(0x33, 12, MilCmdVisualRemoveChild, 12, {8, 8, 4}),
    COPY(0x34, 16, MilCmdVisualInsertChildAt, 16, {8, 8, 8}),
    // VISUAL_SETMODESTODEFAULT {} (CVisual::ProcessSetModesToDefault 0x180003FDC): OpenDWM's.
    COPY(0x3C, 8, MilCmdVisualSetModesToDefault, 8),
    // VISUAL_SETHEATMAPMODE {colour, enable} (CVisual::ProcessSetHeatMapMode 0x180104B48) and VISUAL_SETREDRAWREGIONMODE
    // {enable} (ProcessSetRedrawRegionMode 0x180104B94; dcomp's IDCompositionVisualDebug): OpenDWM's, the same layouts
    // (D7b).
    COPY(0x3D, 28, MilCmdVisualSetHeatMapMode, 28, {8, 8, 20}),
    COPY(0x3E, 12, MilCmdVisualSetRedrawRegionMode, 12, {8, 8, 4}),
    ROW(0x3F, 12, ActUnsupported),      // VISUAL_SETINTERACTION (D5)
    // VISUAL_SETOPACITY {opacity float} (the dispatcher's case 0x41: CVisual::SetOpacity 0x180105068; dcomp's
    // IDCompositionVisual3::SetOpacity): OpenDWM's, the same layout (D7b).
    COPY(0x41, 12, MilCmdVisualSetOpacity, 12, {8, 8, 4}),

    // GEOMETRY_SETTRANSFORM {3x2 matrix doubles} on a clip (CGeometry::ProcessSetTransform 0x180107A8C; the kernel's
    // CBaseClipMarshaler::EmitUpdateCommands): OpenDWM's, the same layout (D7a).
    COPY(0x5B, 56, MilCmdGeometrySetTransform, 56, {8, 8, 48}),
    // RECTANGLEGEOMETRY_SETRECTANGLE {left, top, right, bottom floats; 8 corner radii; flag @+56} (10240
    // CRectangleGeometry::ProcessSetRectangle 0x180014E00): Windows 7's RECTANGLEGEOMETRY {x, y, width, height
    // doubles; animations}. The D0 tapes have no radius and no flag.
    {0x5C, 60, false, ActRectangle, MilCmdRectangleGeometry, 44, {}},

    // The shell's desktop render targets (D5).
    ROW(0x5E, 40, ActUnsupported),      // DESKTOPRENDERTARGET_CREATE
    ROW(0x62, 12, ActUnsupported),      // DESKTOPRENDERTARGET_SETDCOMPRENDERTARGETGROUP
    ROW(0x63, 28, ActUnsupported),      // DCOMPRENDERTARGET_CREATE

    // Animations (D3; 10240 CAnimation, CBaseAnimation): OpenDWM's, the same layouts but for BEGINTIME. The commands
    // 0x76-0x7F are on Start's and Settings' channels on the VM (0x78, 0x7D-0x7F on no D0 tape).
    // BASEANIMATION_ADDBINDING, _REMOVEBINDING {target, property} (CBaseAnimation::ProcessAddBinding 0x180082FBC,
    // ProcessRemoveBinding 0x1800830CC).
    COPY(0x76, 16, MilCmdAnimationAddBinding, 16, {8, 8, 8}),
    COPY(0x77, 16, MilCmdAnimationRemoveBinding, 16, {8, 8, 8}),
    // ANIMATION_BEGINTIME {QPC time, 0} (the dispatcher's inline handler; win32kbase CAnimationMarshaler::EmitBeginTime
    // 0x1C0025230 writes the second QWORD 0): OpenDWM's {QPC time}.
    COPY(0x78, 24, MilCmdAnimationSetBeginTime, 16, {8, 8, 8}),
    // ANIMATION_SETPRIMITIVES {section, size, offset} (CAnimation::ProcessSetPrimitives 0x180022344).
    COPY(0x7A, 20, MilCmdAnimationSetPrimitives, 20, {8, 8, 12}),
    ROW(0x7B, 24, ActIgnore),           // ANIMATION_TELEMETRYSETANIMATIONSCENARIOGUID
    // ANIMATION_SETTRIGGER {trigger} (CAnimation::ProcessSetTrigger 0x180007350; D7e1).
    COPY(0x7C, 12, MilCmdAnimationSetTrigger, 12, {8, 8, 4}),
    // ANIMATION_SETHANDOFF {type, duration, source, value, source paused, source offset, source reference}
    // (CAnimation::ProcessSetHandoff 0x180007520).
    COPY(0x7D, 48, MilCmdAnimationSetHandoff, 48, {8, 8, 40}),
    // ANIMATION_SETPAUSED {BOOL}, ANIMATION_SETSEEK {offset, reference} (ProcessSetPaused 0x180007584, ProcessSetSeek
    // 0x1800223EC).
    COPY(0x7E, 12, MilCmdAnimationSetPaused, 12, {8, 8, 4}),
    COPY(0x7F, 24, MilCmdAnimationSetSeek, 24, {8, 8, 16}),
    // ANIMATION_SETINSTANCE {} (inline: CAnimation +96 |= 8).
    COPY(0x80, 8, MilCmdAnimationSetInstance, 8, {}),
    // The application's notifications (CMilAnimationDuce.md): 0x81 clears the time events (inline), 0x82 adds some
    // {time, two values}... (CAnimation::ProcessAddTimeEvents 0x18002242C), 0x83 the callback id they and the handoff
    // value go to {id} (ProcessSetCallbackId 0x180022494). XAML ends a storyboard when told.
    COPY(0x81, 8, MilCmdAnimationClearTimeEvents, 8, {}),
    COPYV(0x82, 8, MilCmdAnimationAddTimeEvents, 8, {}),
    COPY(0x83, 12, MilCmdAnimationSetCallbackId, 12, {8, 8, 4}),
    // Windows.UI.Composition's animation objects (D7e1; docs/dcomp-plan.md D7e: no application of the 10240 VM sends
    // them), OpenDWM's, the same layouts: SCALAR_SETVALUE {float} (CScalar::ProcessSetValue 0x180108138); further down
    // ANIMATIONTRIGGER_TRIGGER and the property bags'.
    COPY(0x84, 12, MilCmdScalarSetValue, 12, {8, 8, 4}),
    // PRIMITIVECOLOR_SETVALUE {colour} (CPrimitiveColor::ProcessSetValue 0x180108478): OpenDWM's, the same layout (D7c).
    COPY(0x85, 24, MilCmdPrimitiveColorSetValue, 24, {8, 8, 16}),

    // COMPOSITIONSURFACEBITMAP {surface handle, flags} (CCompositionSurfaceBitmap::ProcessUpdate 0x180071270): OpenDWM's,
    // the same layout. dwmcore copies the handle of a surface it did not know; KernelFrame closes this one (rgOwned).
    COPY(0x90, 20, MilCmdCompositionSurfaceBitmap, 20, {8, 8, 12}),
    // HWNDBITMAP {hwnd (8)} (CHwndBitmap::ProcessUpdate 0x18010B550): OpenDWM's, the same layout. HWNDBITMAP_UPDATEVISUAL
    // (0x92), which shows a visual instead, is on no tape.
    COPY(0x91, 16, MilCmdHwndBitmap, 16, {8, 8, 8}),
    // EFFECTGROUP {opacity double, flags, 3D transform} (CEffectGroup::ProcessUpdate 0x180023FB0): OpenDWM's.
    COPY(0x97, 24, MilCmdEffectGroup, 24, {8, 8, 16}),

    // Primitive groups, XAML's content: OpenDWM's, the same layouts. ADDPRIMITIVES {section, size, offset}
    // (CPrimitiveGroup::ProcessAddPrimitives 0x180056F38), SETDIRTYRECT {count} + rectangles (ProcessSetDirtyRect
    // 0x180057164), SETBOUNDSRECT {left, top, right, bottom} (ProcessSetBoundsRect 0x18005738C).
    COPY(0x9B, 20, MilCmdPrimitiveGroupAddPrimitives, 20, {8, 8, 12}),
    // ADDSURFACERESOURCES {count} + surface handles (ProcessAddSurfaceResources 0x180057014), CLEARSURFACERESOURCES {}
    // (ProcessClearSurfaceResources 0x18005713C): OpenDWM's, the same layouts.
    COPYV(0x9C, 12, MilCmdPrimitiveGroupAddSurfaceResources, 12, {8, 8, 4}),
    COPY(0x9D, 8, MilCmdPrimitiveGroupClearSurfaceResources, 8, {}),
    // ADDCOLORRESOURCES {count} + primitive-colour handles (ProcessAddColorResources 0x18010CC8C), CLEARCOLORRESOURCES {}
    // (ProcessClearColorResources 0x18010CE5C): OpenDWM's, the same layouts (D7c).
    COPYV(0x9E, 12, MilCmdPrimitiveGroupAddColorResources, 12, {8, 8, 4}),
    COPY(0x9F, 8, MilCmdPrimitiveGroupClearColorResources, 8, {}),
    COPYV(0xA0, 12, MilCmdPrimitiveGroupSetDirtyRect, 12, {8, 8, 4}),
    COPY(0xA1, 24, MilCmdPrimitiveGroupSetBoundsRect, 24, {8, 8, 16}),
    // ANIMATIONTRIGGER_TRIGGER {QPC time} (CAnimationTrigger::ProcessTrigger 0x180008840): OpenDWM's, the same layout
    // (D7e1).
    COPY(0xA2, 16, MilCmdAnimationTriggerTrigger, 16, {8, 8, 8}),

    // Interactions and manipulations (D5).
    ROWV(0xA4, 20, ActUnsupported),     // INTERACTION_UPDATECONFIGURATION
    ROW(0xA5, 16, ActUnsupported),      // INTERACTION_SETINPUTSINK
    ROW(0xA6, 12, ActUnsupported),      // INTERACTION_CREATIONCOMMAND
    ROW(0xA8, 20, ActUnsupported),      // INTERACTION_UPDATEFLAGS

    // Expressions and keyframe animations (D7e2, D7e3): OpenDWM's, the same layouts. BASEEXPRESSION_SETTARGET {has a
    // target, target, property, mask indices, mask count, mask kind} (CBaseExpression::ProcessSetTarget 0x18010E878),
    // SETBINDINGBROKEN {} (0x18010E7D0); 0xAB sets the expression's tracing cookie, which only 10240's traces carry.
    // EXPRESSION_SETNODESINFO {node section and range, stack size, cache section and range, clear, entries, recompute,
    // output type} (CExpression::ProcessSetNodesInfo 0x180110024). KEYFRAMEANIMATION_SETKEYFRAMEDATA {type, count,
    // section and range, delay, iterations, stop behavior} (CKeyframeAnimation::ProcessSetKeyframeData 0x180111270),
    // ADDEXPRESSIONRESOURCES {count} + base expression handles (0x180110EF0), UPDATEPLAYBACKSTATE {state, QPC begin, now}
    // (0x1801117DC).
    COPY(0xA9, 32, MilCmdBaseExpressionSetTarget, 32, {8, 8, 24}),
    COPY(0xAA, 8, MilCmdBaseExpressionSetBindingBroken, 12, {}),
    ROW(0xAB, 12, ActIgnore),           // BASEEXPRESSION_SETTRACINGCOOKIE
    COPY(0xAC, 52, MilCmdExpressionSetNodesInfo, 52, {8, 8, 44}),
    COPY(0xAD, 40, MilCmdKeyframeAnimationSetKeyframeData, 40, {8, 8, 32}),
    COPYV(0xAE, 12, MilCmdKeyframeAnimationAddExpressionResources, 12, {8, 8, 4}),
    COPY(0xAF, 24, MilCmdKeyframeAnimationUpdatePlaybackState, 24, {8, 8, 16}),
    // MANIPULATIONTRANSFORM_SETCOMPONENTS {translation, a second vector3, scale, center} (CManipulationTransform::
    // ProcessSetComponents 0x18007F1CC): OpenDWM's, the same layout. Pulled forward from D5 for D3: XAML's Start parks a
    // scroll content far away with an instance animation, and its manipulation transform brings it back.
    COPY(0xB0, 56, MilCmdManipulationTransformSetComponents, 56, {8, 8, 48}),
    ROW(0xB1, 12, ActUnsupported),      // MANIPULATIONTRANSFORM_SETTRACINGCOOKIE
    // NOTIFICATIONRESOURCE_SETCALLBACKID {id} (CNotificationResource::ProcessSetCallbackId 0x180111AA8) of a base
    // expression or a visual, and 0xB3, a visual's property-change mask (the dispatcher's inline handler:
    // CPropertyChangeResource +48): OpenDWM's, the same layouts (D7e4).
    COPY(0xB2, 12, MilCmdNotificationResourceSetCallbackId, 12, {8, 8, 4}),
    COPY(0xB3, 12, MilCmdVisualSetPropertyChangeMask, 12, {8, 8, 4}),
    // FILTEREFFECT_UPDATEINPUTS {+8, count} + 28-byte records (CFilterEffect::ProcessUpdateInputs 0x180112120): OpenDWM's
    // SETINPUTS, the same layout.
    COPYV(0xB4, 16, MilCmdFilterEffectSetInputs, 16, {8, 8, 8}),
    // TABLETRANSFEREFFECT_UPDATETABLE {fAppend, channel} + floats (CTableTransferEffect::ProcessUpdateTable
    // 0x180114030): OpenDWM's, the same layout (D7d).
    COPYV(0xB8, 16, MilCmdTableTransferEffectUpdateTable, 16, {8, 8, 8}),
    // PROPERTYBAGBASE_SET*PROPERTY {id, add or change, value} (CPropertyBagBase::ProcessSetScalarProperty 0x180116560 ..):
    // OpenDWM's, the same layouts (D7e1). 0xC4 sets the bag's tracing cookie (the dispatcher's inline handler:
    // CPropertyBagBase +48), which only 10240's traces carry.
    COPY(0xBE, 20, MilCmdPropertyBagSetScalarProperty, 20, {8, 8, 12}),
    COPY(0xBF, 24, MilCmdPropertyBagSetVector2Property, 24, {8, 8, 16}),
    COPY(0xC0, 28, MilCmdPropertyBagSetVector3Property, 28, {8, 8, 20}),
    COPY(0xC1, 32, MilCmdPropertyBagSetVector4Property, 32, {8, 8, 24}),
    COPY(0xC2, 40, MilCmdPropertyBagSetMatrix3x2Property, 40, {8, 8, 32}),
    COPY(0xC3, 80, MilCmdPropertyBagSetMatrix4x4Property, 80, {8, 8, 72}),
    ROW(0xC4, 12, ActIgnore),           // PROPERTYBAGBASE_SETTRACINGCOOKIE
    // Windows.UI.Composition's primitive (D7c): PRIMITIVE_COLORSTATEUPDATE {colour} (CPrimitive::ProcessColorStateUpdate
    // 0x180117900) and PRIMITIVE_SURFACESTATEUPDATE {ratio, stretch, surface, source rectangle, -, matrix, ratio}
    // (ProcessSurfaceStateUpdate 0x180117A24): OpenDWM's, the same layouts. PRIMITIVE_EFFECTSTATEUPDATE {compiled effect}
    // waits for D7f's compiled effects.
    COPY(0xC5, 24, MilCmdPrimitiveColorStateUpdate, 24, {8, 8, 16}),
    ROW(0xC6, 12, ActUnsupported),
    COPY(0xC7, 104, MilCmdPrimitiveSurfaceStateUpdate, 104, {8, 8, 96}),

    // Filter effects (D4, D7d), each effect's ProcessUpdate: GAUSSIANBLUREFFECT {deviation, optimization, border}
    // (0x1800114F0), BRIGHTNESSEFFECT {white point, black point} (0x180117F5C), COLORMATRIXEFFECT {5x4 matrix, alpha mode,
    // clamp} (0x180117FD0), HUEROTATIONEFFECT {degrees} and SATURATIONEFFECT {saturation} (CSaturationEffect's
    // 0x180118C90), SHADOWEFFECT {colour, deviation, optimization} (0x180118D54), TURBULENCEEFFECT {offset, base frequency,
    // size, octaves, seed, noise, stitchable} (0x180118E84), FLOODEFFECT {colour} (0x180118378),
    // ARITHMETICCOMPOSITEEFFECT {coefficients, clamp} (0x180117EE4), LINEARTRANSFEREFFECT {intercept, slope, disable per
    // channel, clamp} (0x180118838), TABLETRANSFEREFFECT {disable per channel, clamp} (0x180118DE0), COMPOSITEEFFECT and
    // BLENDEFFECT {mode} (CBlendEffect's 0x180118320) and AFFINETRANSFORM2DEFFECT {3x2 matrix, interpolation, border,
    // sharpness} (0x180117E34): OpenDWM's, the same layouts.
    COPY(0xD9, 20, MilCmdGaussianBlurEffect, 20, {8, 8, 12}),
    COPY(0xDA, 24, MilCmdBrightnessEffect, 24, {8, 8, 16}),
    COPY(0xDB, 96, MilCmdColorMatrixEffect, 96, {8, 8, 88}),
    COPY(0xDC, 12, MilCmdHueRotationEffect, 12, {8, 8, 4}),
    COPY(0xDD, 32, MilCmdShadowEffect, 32, {8, 8, 24}),
    COPY(0xDE, 12, MilCmdSaturationEffect, 12, {8, 8, 4}),
    COPY(0xDF, 48, MilCmdTurbulenceEffect, 48, {8, 8, 40}),
    COPY(0xE0, 24, MilCmdFloodEffect, 24, {8, 8, 16}),
    COPY(0xE1, 28, MilCmdArithmeticCompositeEffect, 28, {8, 8, 20}),
    COPY(0xE2, 60, MilCmdLinearTransferEffect, 60, {8, 8, 52}),
    COPY(0xE3, 28, MilCmdTableTransferEffect, 28, {8, 8, 20}),
    COPY(0xE4, 12, MilCmdCompositeEffect, 12, {8, 8, 4}),
    COPY(0xE5, 12, MilCmdBlendEffect, 12, {8, 8, 4}),
    COPY(0xE6, 44, MilCmdAffineTransform2DEffect, 44, {8, 8, 36}),

    // 3D transforms. TRANSLATETRANSFORM3D {x, y, z} (CTranslateTransform3D::ProcessUpdate 0x180006D20),
    // SCALETRANSFORM3D {scale x, y, z, center x, y, z} (CScaleTransform3D::ProcessUpdate 0x180118CE8; not on the D0
    // tapes, the DirectComposition Effects sample's tiles) and ROTATETRANSFORM3D {angle, axis, center}
    // (CRotateTransform3D::ProcessUpdate 0x180118C20): OpenDWM's.
    COPY(0xE7, 32, MilCmdTranslateTransform3D, 32, {8, 8, 24}),
    COPY(0xE8, 56, MilCmdScaleTransform3D, 56, {8, 8, 48}),
    COPY(0xE9, 64, MilCmdRotateTransform3D, 64, {8, 8, 56}),
    // MATRIXTRANSFORM3D {4x4 floats} (CMatrixTransform3D::ProcessUpdate 0x18007ED60): Windows 7's, the same layout.
    COPY(0xEA, 72, MilCmdMatrixTransform3D, 72, {8, 8, 64}),
    // COMPONENTTRANSFORM3D {center, orientation, axis, angle, scale doubles; 4x4 floats} (CComponentTransform3D::
    // ProcessUpdate 0x180118204): OpenDWM's, the same layout (D7a).
    COPY(0xEB, 184, MilCmdComponentTransform3D, 184, {8, 8, 176}),
    // TRANSFORM3DGROUP {cbChildren, 0} + 3D transform handles (CTransform3DGroup::ProcessUpdate 0x180081358): OpenDWM's
    // {cbChildren} + the same handles.
    COPYV(0xEC, 16, MilCmdTransform3DGroup, 12, {8, 8, 4}),
    ROWV(0xED, 12, ActUnsupported),     // DCOMPRENDERTARGETGROUP (D5)

    // 2D transforms: Windows 7's, which end with handles of animation values (0 here).
    // TRANSFORMGROUP {cbChildren, 0} + child handles (10240 CTransformGroup::ProcessUpdate 0x18007FF30): Windows 7's
    // {cbChildren} + the same handles.
    COPYV(0xEE, 16, MilCmdTransformGroup, 12, {8, 8, 4}),
    // TRANSLATETRANSFORM {x, y} (CTranslateTransform::ProcessUpdate 0x18007FBB8).
    COPY(0xEF, 24, MilCmdTranslateTransform, 32, {8, 8, 16}),
    // SCALETRANSFORM {scale x, scale y, center x, center y} (the handler is CSkewTransform's folded body, 0x18007F598;
    // CScaleTransform::GetRealization 0x18007F3A0 reads them so).
    COPY(0xF0, 40, MilCmdScaleTransform, 56, {8, 8, 32}),
    // ROTATETRANSFORM {angle, center x, center y} (CRotateTransform::ProcessUpdate 0x180080428) and SKEWTRANSFORM {angle
    // x, angle y, center x, center y} (CSkewTransform::ProcessUpdate 0x18007F598): OpenDWM's, the same layouts. Not on
    // the D0 tapes; a client of our DWM animates rotations (D7a).
    COPY(0xF1, 32, MilCmdRotateTransform, 32, {8, 8, 24}),
    COPY(0xF2, 40, MilCmdSkewTransform, 40, {8, 8, 32}),
    // MATRIXTRANSFORM {3x2 matrix} (CMatrixTransform::ProcessUpdate 0x18007F9F8).
    COPY(0xF3, 56, MilCmdMatrixTransform, 60, {8, 8, 48}),
    // GEOMETRYGROUP {cbChildren, fAppend} + clip handles (CGeometryGroup::ProcessUpdate 0x1801184D0; the kernel's
    // CClipGroupMarshaler): OpenDWM's, the same layout (D7a).
    COPYV(0xF5, 16, MilCmdGeometryGroup, 16, {8, 8, 8}),

    // SHAREDSECTION {section handle, size} (CSharedSection::ProcessUpdate 0x180084A64): OpenDWM's, the same layout.
    // dwmcore maps a view of the section; the handle stays KernelFrame's to close (rgOwned below).
    COPY(0xFB, 20, MilCmdSharedSection, 20, {8, 8, 12}),
};

#undef COPY
#undef COPYV
#undef ROW
#undef ROWV

// 10240's resources start at their defaults with their cached value out of date (10240 CResourceFactory::Create
// 0x180068F74): a matrix transform is the identity, a scale transform scales by 1, the rest are 0. Windows 7's
// transforms and geometries compute their value only after an update: these first updates give them 10240's defaults.
// (The D0 tapes create many transforms they never update; animations drive some of them.)
const MILCMD_TRANSLATETRANSFORM c_initTranslate = {MilCmdTranslateTransform};
const MILCMD_SCALETRANSFORM c_initScale = {MilCmdScaleTransform, 0, 1.0, 1.0};
const MILCMD_MATRIXTRANSFORM c_initMatrix = {MilCmdMatrixTransform, 0, {1.0, 0.0, 0.0, 1.0, 0.0, 0.0}};
const MILCMD_TRANSFORMGROUP c_initGroup = {MilCmdTransformGroup};
const MILCMD_RECTANGLEGEOMETRY c_initRectangle = {MilCmdRectangleGeometry};
const MILCMD_MATRIXTRANSFORM3D c_initMatrix3D = {MilCmdMatrixTransform3D, 0, {1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f,
                                                                         0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f}};

#define INIT(cmd) &cmd, sizeof(cmd)

// The resource types the decoder creates (docs/dcompmap.md).
const TypeRow c_rgTypes10240[] =
{
    // OpenDWM's effect group and 3D transforms start at 10240's defaults themselves.
    {8, TYPE_EFFECTGROUP, nullptr, 0},                  // CEffectGroup
    // Filter effects (CMilFilterEffectDuce) start at 10240's defaults themselves.
    {10, TYPE_GAUSSIANBLUREFFECT, nullptr, 0},          // CGaussianBlurEffect
    {11, TYPE_BRIGHTNESSEFFECT, nullptr, 0},            // CBrightnessEffect
    {12, TYPE_COLORMATRIXEFFECT, nullptr, 0},           // CColorMatrixEffect
    {13, TYPE_HUEROTATIONEFFECT, nullptr, 0},           // CHueRotationEffect
    {14, TYPE_SHADOWEFFECT, nullptr, 0},                // CShadowEffect
    {15, TYPE_SATURATIONEFFECT, nullptr, 0},            // CSaturationEffect
    {16, TYPE_TURBULENCEEFFECT, nullptr, 0},            // CTurbulenceEffect
    {17, TYPE_FLOODEFFECT, nullptr, 0},                 // CFloodEffect
    {18, TYPE_ARITHMETICCOMPOSITEEFFECT, nullptr, 0},   // CArithmeticCompositeEffect
    {19, TYPE_LINEARTRANSFEREFFECT, nullptr, 0},        // CLinearTransferEffect
    {20, TYPE_TABLETRANSFEREFFECT, nullptr, 0},         // CTableTransferEffect
    {21, TYPE_COMPOSITEEFFECT, nullptr, 0},             // CCompositeEffect
    {22, TYPE_BLENDEFFECT, nullptr, 0},                 // CBlendEffect
    {23, TYPE_AFFINETRANSFORM2DEFFECT, nullptr, 0},     // CAffineTransform2DEffect
    {25, TYPE_TRANSLATETRANSFORM3D, nullptr, 0},        // CTranslateTransform3D
    {26, TYPE_SCALETRANSFORM3D, nullptr, 0},            // CScaleTransform3D
    {27, TYPE_ROTATETRANSFORM3D, nullptr, 0},           // CRotateTransform3D
    {28, TYPE_MATRIXTRANSFORM3D, INIT(c_initMatrix3D)}, // CMatrixTransform3D: Windows 7's starts at 0
    {29, TYPE_COMPONENTTRANSFORM3D, nullptr, 0},        // CComponentTransform3D
    {30, TYPE_TRANSFORM3DGROUP, nullptr, 0},            // CTransform3DGroup
    {31, TYPE_VISUAL, nullptr, 0},                      // CVisual
    {54, TYPE_TRANSFORMGROUP, INIT(c_initGroup)},       // CTransformGroup
    {55, TYPE_TRANSLATETRANSFORM, INIT(c_initTranslate)},   // CTranslateTransform
    {56, TYPE_SCALETRANSFORM, INIT(c_initScale)},       // CScaleTransform
    {57, TYPE_ROTATETRANSFORM, nullptr, 0},             // CRotateTransform: OpenDWM's starts at 10240's defaults
    {58, TYPE_SKEWTRANSFORM, nullptr, 0},               // CSkewTransform: the same
    {59, TYPE_MATRIXTRANSFORM, INIT(c_initMatrix)},     // CMatrixTransform
    // CManipulationTransform: OpenDWM's, with its components (D2's stand-in, an identity translate, would also have
    // taken float animations, which 10240's refuses: CManipulationTransform::SetProperty 0x18007F070 takes vector3s).
    {60, TYPE_MANIPULATIONTRANSFORM, nullptr, 0},
    {62, TYPE_GEOMETRYGROUP, nullptr, 0},               // CGeometryGroup
    {63, TYPE_RECTANGLEGEOMETRY, INIT(c_initRectangle)},    // CRectangleGeometry
    {75, TYPE_ANIMATION, nullptr, 0},                   // CAnimation
    {76, TYPE_SCALAR, nullptr, 0},                      // CScalar (D7e1)
    {79, TYPE_COMPOSITIONSURFACEBITMAP, nullptr, 0},    // CCompositionSurfaceBitmap
    {81, TYPE_HWNDBITMAP, nullptr, 0},                  // CHwndBitmap
    {82, TYPE_SHAREDSECTION, nullptr, 0},               // CSharedSection
    {83, TYPE_ANIMATIONTRIGGER, nullptr, 0},            // CAnimationTrigger (D7e1)
    {84, TYPE_PRIMITIVEGROUP, nullptr, 0},              // CPrimitiveGroup
    {85, TYPE_PRIMITIVECOLOR, nullptr, 0},              // CPrimitiveColor (D7c)
    {90, TYPE_EXPRESSION, nullptr, 0},                  // CExpression (D7e2)
    {91, TYPE_KEYFRAMEANIMATION, nullptr, 0},           // CKeyframeAnimation (D7e3)
    {95, TYPE_PROPERTYBAG, nullptr, 0},                 // CPropertyBag (D7e1)
    {100, TYPE_PRIMITIVE, nullptr, 0},                  // CPrimitive (D7c)
};

#undef INIT

const Format c_stream10240 =
{
    // NtDCompositionGetConnectionBatch's list: 40-byte UCE_RDP_HEADERs (10240 dwmcore CComposition::ProcessPartitionCommand
    // 0x18004FFA0): {UINT type; UINT size; next @+8; UINT channel @+16; data @+24; UINT cbData @+32}.
    0, 8, 16, 24, 32,
    // Types: 5 a channel opened (CComposition::OpenChannel 0x18004C0FC), 6 closed (CloseChannel 0x18004BFCC), 7 an
    // application channel's batch (MIL items at data, cbData bytes; ProcessDataOnChannel 0x18004FDD8), 8 a DWM channel's
    // batch (the batch object the DWM submitted with NtDCompositionSubmitDWMBatch).
    5, 6, 7, 8,
    // An item is {UINT cbItem (itself included); UINT opcode; ...}, cbItem a multiple of 4 (dwmcore
    // CComposition::ProcessCommandBatch 0x18004D980). PARTITION_SYNCHRONIZE (0x11), written by win32kbase
    // CConnection::Synchronize 0x1C00D61EC on the connection's system channel: {20, 0x11, HANDLE event @+8 (opened in the
    // DWM's process by NtDCompositionSyncWait), UINT flag @+16}. 10240 dwmcore Partition_Synchronize 0x1800E3B0C sets and
    // closes the event, with the current frame's responses when the flag is set, else at once.
    0x11, 20, 8, 16,
    // The commands that carry a handle win32kbase opened in the DWM's process, at +12 of the item (8 bytes, unaligned).
    // Whoever drops one closes the handle (the D1 VM soak leaked them: our DWM's handles grew with every Settings and
    // Start cycle). 0 when the kernel could not open it.
    {
        // SHAREDSECTION (CSharedSectionMarshaler::EmitUpdateCommands 0x1C00211C0): {24, 0xFB, resource, section
        // (CreateDwmHandle 0x1C0021100: MapRead | MapWrite), size}.
        {0xFB, 24, 12},
        // COMPOSITIONSURFACEBITMAP (CCompositionSurfaceBitmapMarshaler::EmitUpdateCommands 0x1C0022080): {24, 0x90,
        // resource, the composition surface (CompositionObject::OpenDwmHandle 0x1C0053F70), flag}.
        {0x90, 24, 12},
        // INTERACTION_SETINPUTSINK (CInteractionMarshaler::EmitInputSink 0x1C001785C): {20, 0xA5, resource, the
        // composition input object (OpenDwmHandle)}.
        {0xA5, 20, 12},
    },
    // CVisual type (31) and 2-arg NtDCompositionSubmitDWMBatch.
    31, false,
    // Composition surfaces (DCompSurfaces.h). The update (264 bytes; win32kbase CCompositionSurface::GetSurfaceUpdate
    // 0x1C0048030, dwmcore CCrossThreadComposition's loop and CCompositionSurfaceInfo::ProcessSurfaceUpdate 0x180070748):
    // the LUID +0, the binding +8, the attributes +16 (168 bytes; the alpha mode first, CCompositionSurfaceBitmap::IsOpaque
    // 0x18000AAC0), the realization +184 (32 bytes), the dirty region +216, the fence +256.
    {
        264, 0, 8, 16, 184, 216, 256,
        c_ibNone,
        // The realization: type +0 (2: a DX handle, CCompositionSurfaceInfo::CBindInfo::CreateNewRealization
        // 0x180073464), index +4, handle +8, the buffer's adapter LUID +16 (CBitmapRealization::GetAdapterLuid
        // 0x180021CCC; CDxHandleBitmapRealization::EnsureD2DBitmap 0x180046E30 opens the handle on that adapter's
        // device): a DX handle's realization is the one whose type, index and adapter (two DWORDs) match
        // (CBindInfo::FindRealizationNoRef 0x180073248).
        2, 4, 16,
        // The binding (960 bytes; NtQueryCompositionSurfaceBinding 0x1C0017230, CBindInfo::Initialize 0x1800737E0): the
        // type +0 (1 a single buffer, 2 a swap chain), the buffer information +184: a single buffer's realization, its
        // handle at +8; a swap chain's buffer count at +28 and 24 bytes a buffer from +32, the buffer's adapter LUID at +8
        // of them (CBindInfo::CreateAndAddSwapChainBuffers 0x1800735CC: buffer i is realization {2, i, its handle, that
        // LUID}).
        960, 0, 184, 8, c_ibNone, 28, 32, 24, 8,
        1, 2,
        0, c_ibNone,
        // The swap chain's handles (264 bytes; NtOpenCompositionSurfaceSwapChainHandleInfo 0x1C00586D0): the fence +0,
        // the count +8, the buffers' handles from +16, at most 31.
        264, 0, 8, 16, 31,
        // The scroll +224: {flag, rectangle, offset} (CCompositionSurfaceBitmap::NotifyUpdate 0x180070C60 copies 28
        // bytes; UpdateRenderingRealization 0x18006FFD0 tests the flag).
        224,
        // The attributes (CBitmapRealization::UpdateAttributes 0x180022020 keeps them at +128 of the realization): the
        // rotation +56 (CDxHandleBitmapRealization::GetRotation 0x18000B830), the mode +64 and the source rectangle +68
        // (CBitmapRealization::GetSourceRect 0x1800DD7A8), the matrix +140 (CDxHandleBitmapRealization::GetTransform
        // 0x180046F30).
        56, 64, 68, 140,
        // d3d11's IDXGIDeviceDWM (NDXGI::CDevice, its vtable 0x18020AEF0: OpenFenceByHandle, ReleaseResources,
        // CloseFence), which dwmcore's device keeps at +520 (CD3DDeviceManager::OpenFence 0x18000E528).
        {0xC0C5FDA1, 0x8899, 0x4194, {0xB1, 0xF6, 0x54, 0x3C, 0x6D, 0x2E, 0xD3, 0x14}},
        // dcomp's wrappers take the binding by value.
        false,
    },
    c_rgOps10240, ARRAYSIZE(c_rgOps10240),
    c_rgTypes10240, ARRAYSIZE(c_rgTypes10240),
};
}

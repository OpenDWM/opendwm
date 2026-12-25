// PORT10: builds 19041-19045's DirectComposition stream and composition surfaces (docs/win10-19041-plan.md §3 P4, §6).
// Included once, by DCompStream.cpp, which lists it with the builds it covers.
//
// Read from 19041's binaries (shared/dll/win10_19041/; docs/dcompmap-19041.md, generated) and checked against
// shared/tapes19041/d1.tape (tools/win10/tape10/dcomptape.py). Sizes are command sizes: from the opcode, without the
// item's size DWORD. Rows marked "Visual Layer" or "19041 anim" are upgraded from ActUnsupported in Step 5.

namespace
{
using namespace DCompStream;

#define COPY(op, cb, ours, cbOurs, ...)             {op, cb, false, ActCopy, ours, cbOurs, {__VA_ARGS__}, 0}
#define COPYV(op, cb, ours, cbOurs, ...)            {op, cb, true,  ActCopy, ours, cbOurs, {__VA_ARGS__}, 0}
#define ROW(op, cb, action)                         {op, cb, false, action, 0, 0, {}, 0}
#define ROWV(op, cb, action)                        {op, cb, true,  action, 0, 0, {}, 0}
#define F2D(op, cb, ours, cbOurs, ...)              {op, cb, false, ActFloatsToDoubles, ours, cbOurs, {__VA_ARGS__}, 0}
#define B2U(op, cb, ours, cbOurs, ...)              {op, cb, false, ActBytesToDwords, ours, cbOurs, {__VA_ARGS__}, 0}
#define SCALAR(op, prop)                            {op, 12, false, ActSetScalarProperty, MilCmdResourceSetScalarProperty, 16, {}, prop}
#define SCALAR_RAD(op, prop)                        {op, 12, false, ActSetScalarProperty, MilCmdResourceSetScalarProperty, 16, {{8, 0, 1}}, prop}
#define SCALAR19041(op, prop)                       {op, 12, false, ActSetScalarProperty, MilCmdResourceSetScalarProperty, 16, {{8, 0, 2}}, prop}
#define NODE_VALUE(op, cb, vtype, prop)             VALUE(op, cb, MilExpressionType::vtype, cb - 8, prop)
#define NODE(op, cb, action, slot)                  {op, cb, false, action, 0, 0, {{8, 0, cb - 8}}, MilNodeSlots::slot}
#define NODEV(op, cb, action, slot)                 {op, cb, true,  action, 0, 0, {}, MilNodeSlots::slot}
#define VALUE(op, cb, vtype, cbVal, prop)           {op, cb, false, ActSetValueProperty, MilCmdResourceSetValueProperty, 80, {{8, vtype, cbVal}}, prop}

const OpRow c_rgOps19041[] =
{
    // Animations (CAnimation, CBaseAnimation): 19041 renumbered from 10240's 0x76..0x83; HANDOFF grew to 56B aligned.
    COPYV(0x001, 8,  MilCmdAnimationAddTimeEvents, 8, {}),
    ROWV( 0x002, 12, ActUnsupported),                           // ANIMATION_APPEND
    COPY( 0x003, 8,  MilCmdAnimationClearTimeEvents, 8, {}),
    COPY( 0x004, 12, MilCmdAnimationSetCallbackId, 12, {8, 8, 4}),
    {     0x005, 56, false, ActHandoff19041, MilCmdAnimationSetHandoff, 48, {}, 0},
    COPY( 0x006, 8,  MilCmdAnimationSetInstance, 8, {}),
    COPY( 0x007, 12, MilCmdAnimationSetTrigger, 12, {8, 8, 4}), // ANIMATION_SETLEGACYTRIGGER
    COPY( 0x008, 12, MilCmdAnimationSetPaused, 12, {8, 8, 4}),
    COPY( 0x009, 20, MilCmdAnimationSetPrimitives, 20, {8, 8, 12}),
    COPY( 0x00A, 24, MilCmdAnimationSetSeek, 24, {8, 8, 16}),
    ROW(  0x00B, 24, ActIgnore),                                // ANIMATION_TELEMETRYSETANIMATIONSCENARIOGUID
    COPY( 0x00C, 24, MilCmdAnimationSetBeginTime, 16, {8, 8, 8}),
    // Animation logging manager (telemetry/diagnostics only).
    ROW(  0x00D, 8,  ActIgnore),                                // ANIMATIONLOGGINGMANAGER_REGISTERWITHCHANNEL
    ROWV( 0x00F, 16, ActIgnore),                                // ANIMATIONLOGGINGMANAGER_SETCOMMENT
    ROWV( 0x010, 12, ActIgnore),                                // ANIMATIONLOGGINGMANAGER_SETCOMPOSITORCOMMENT
    ROW(  0x012, 12, ActIgnore),                                // ANIMATIONLOGGINGMANAGER_SETGLOBALPLAYBACKRATE
    // BASEANIMATION_ADDBINDING / REMOVEBINDING: maps 19041 target property IDs to OpenDWM's.
    {     0x015, 16, false, ActBindAnimation, MilCmdAnimationAddBinding, 16, {}, 0},
    {     0x016, 16, false, ActBindAnimation, MilCmdAnimationRemoveBinding, 16, {}, 0},
    // Base expression (19041 grew SETTARGET 32->48B and SETBINDINGBROKEN 8->12B: Step 5).
    COPYV(0x017, 12, MilCmdBaseExpressionAddInitialValueExpressions, 12, {8, 8, 4}),    // BASEEXPRESSION_ADDINITIALVALUEEXPRESSIONS
    B2U(  0x018, 12, MilCmdBaseExpressionSetBindingBroken, 12, {8, 8, 1}), // BASEEXPRESSION_SETBINDINGBROKEN
    COPY( 0x019, 8,  MilCmdBaseExpressionSetInitialValueExpression, 8),                 // (it is one of those)
    ROW(  0x01A, 48, ActBaseExpressionTarget19041),                 // BASEEXPRESSION_SETTARGET
    ROW(  0x01B, 12, ActIgnore),                                // BASEEXPRESSION_SETTRACINGCOOKIE
    // Channel management: DELETERESOURCE shrunk to 8B {opcode, handle}; SETCONNECTIONID replaces SETCALLBACKID.
    {     0x02D, 12, false, ActCreate, MilCmdChannelCreateResource, 12, {}, 0},
    {     0x02E, 8,  false, ActDelete, MilCmdChannelDeleteResource, 12, {}, 0},
    {     0x02F, 16, false, ActDuplicate, MilCmdChannelDuplicateHandle, 16, {}, 0},
    ROW(  0x030, 8,  ActIgnore),                                // CHANNEL_ENABLEDEBUGCOUNTER
    ROW(  0x031, 8,  ActIgnore),                                // CHANNEL_ROUNDTRIPREQUEST
    ROW(  0x032, 24, ActConnectionId),                          // CHANNEL_SETCONNECTIONID
    ROW(  0x033, 8,  ActIgnore),                                // CHANNEL_SUSPENDANIMATIONS
    ROW(  0x034, 4,  ActIgnore),                                // CHANNEL_SYNCFLUSH
    // Visual Layer brushes & transforms (19041).
    COPY( 0x036, 24, MilCmdColorBrushSetColor, 24, {8, 8, 16}),
    NODE_VALUE(0x037, 24, Vector4, 1),                         // COLORGRADIENTSTOP_SETCOLOR
    SCALAR(0x038, 0),                                          // COLORGRADIENTSTOP_SETOFFSET
    // COMPILEDEFFECTTEMPLATE {template, section, offset, size, event @+24}
    {     0x03B, 32, false, ActCompiledEffect, MilCmdEffectTemplate, 20, {}, 0},
    VALUE(0x03C, 16, MilExpressionType::Vector2, 8,  MilAnimatedProperty::Component2DAnchorPoint),
    VALUE(0x03D, 16, MilExpressionType::Vector2, 8,  MilAnimatedProperty::Component2DCenterPoint),
    VALUE(0x03E, 16, MilExpressionType::Vector2, 8,  MilAnimatedProperty::Component2DOffset),
    SCALAR_RAD(0x03F, MilAnimatedProperty::Component2DRotationAngle),
    VALUE(0x040, 16, MilExpressionType::Vector2, 8,  MilAnimatedProperty::Component2DScale),
    VALUE(0x041, 32, MilExpressionType::Matrix3x2, 24, MilAnimatedProperty::Component2DTransformMatrix),
    // CComponentTransform3D per-property setters (19041 replaced the 184B command with 8 property commands; 0x46 is rad).
    VALUE(0x042, 16, MilExpressionType::Vector2, 8,  MilAnimatedProperty::ComponentAnchorPoint),
    VALUE(0x043, 20, MilExpressionType::Vector3, 12, MilAnimatedProperty::ComponentCenter),
    VALUE(0x044, 20, MilExpressionType::Vector3, 12, MilAnimatedProperty::ComponentOffset),
    VALUE(0x045, 24, MilExpressionType::Vector4, 16, MilAnimatedProperty::ComponentOrientation),
    SCALAR_RAD(0x046, MilAnimatedProperty::ComponentRotationAngle),
    VALUE(0x047, 20, MilExpressionType::Vector3, 12, MilAnimatedProperty::ComponentRotationAxis),
    VALUE(0x048, 20, MilExpressionType::Vector3, 12, MilAnimatedProperty::ComponentScale),
    VALUE(0x049, 72, MilExpressionType::Matrix4x4, 64, MilAnimatedProperty::ComponentMatrix),
    // Lights.
    NODE_VALUE(0x04A, 24, Vector4, 3),                         // COMPOSITIONAMBIENTLIGHT_SETCOLOR
    SCALAR(0x04B, 4),                                          // COMPOSITIONAMBIENTLIGHT_SETINTENSITY
    NODE_VALUE(0x04E, 24, Vector4, 3),                         // COMPOSITIONDISTANTLIGHT_SETCOLOR
    NODE( 0x04F, 12, ActNodeReference, Light::CoordinateSpace),    // COMPOSITIONDISTANTLIGHT_SETCOORDINATESPACE
    NODE_VALUE(0x050, 20, Vector3, 5),                         // COMPOSITIONDISTANTLIGHT_SETDIRECTION
    SCALAR(0x051, 6),                                          // COMPOSITIONDISTANTLIGHT_SETINTENSITY
    NODEV(0x052, 12, ActNodeAppend, Light::Exclusions),        // COMPOSITIONLIGHT_ADDEXCLUSIONS
    NODEV(0x053, 12, ActNodeAppend, Light::Targets),           // COMPOSITIONLIGHT_ADDTARGETS
    NODE( 0x054, 8,  ActNodeClear, Light::Exclusions),         // COMPOSITIONLIGHT_CLEAREXCLUSIONS
    NODE( 0x055, 8,  ActNodeClear, Light::Targets),            // COMPOSITIONLIGHT_CLEARTARGETS
    NODE( 0x056, 12, ActNodeByte, Light::Enabled),             // COMPOSITIONLIGHT_SETENABLED
    SCALAR(0x059, 3),                                          // COMPOSITIONPOINTLIGHT_SETATTENUATION0
    SCALAR(0x05A, 4),                                          // COMPOSITIONPOINTLIGHT_SETATTENUATION1
    SCALAR(0x05B, 5),                                          // COMPOSITIONPOINTLIGHT_SETATTENUATION2
    NODE_VALUE(0x05C, 24, Vector4, 6),                         // COMPOSITIONPOINTLIGHT_SETCOLOR
    NODE( 0x05D, 12, ActNodeReference, Light::CoordinateSpace),    // COMPOSITIONPOINTLIGHT_SETCOORDINATESPACE
    SCALAR(0x05E, 9),                                          // COMPOSITIONPOINTLIGHT_SETINTENSITY
    SCALAR(0x05F, 11),                                         // COMPOSITIONPOINTLIGHT_SETMAXATTENUATIONCUTOFF
    SCALAR(0x060, 10),                                         // COMPOSITIONPOINTLIGHT_SETMINATTENUATIONCUTOFF
    NODE_VALUE(0x061, 20, Vector3, 8),                         // COMPOSITIONPOINTLIGHT_SETOFFSET
    SCALAR(0x068, 3),                                          // COMPOSITIONSPOTLIGHT_SETATTENUATION0
    SCALAR(0x069, 4),                                          // COMPOSITIONSPOTLIGHT_SETATTENUATION1
    SCALAR(0x06A, 5),                                          // COMPOSITIONSPOTLIGHT_SETATTENUATION2
    NODE( 0x06B, 12, ActNodeReference, Light::CoordinateSpace),    // COMPOSITIONSPOTLIGHT_SETCOORDINATESPACE
    NODE_VALUE(0x06C, 20, Vector3, 7),                         // COMPOSITIONSPOTLIGHT_SETDIRECTION
    SCALAR(0x06D, 8),                                          // COMPOSITIONSPOTLIGHT_SETINNERCONEANGLE
    NODE_VALUE(0x06E, 24, Vector4, 10),                        // COMPOSITIONSPOTLIGHT_SETINNERCONECOLOR
    SCALAR(0x06F, 11),                                         // COMPOSITIONSPOTLIGHT_SETINNERCONEINTENSITY
    SCALAR(0x070, 18),                                         // COMPOSITIONSPOTLIGHT_SETMAXATTENUATIONCUTOFF
    SCALAR(0x071, 17),                                         // COMPOSITIONSPOTLIGHT_SETMINATTENUATIONCUTOFF
    NODE_VALUE(0x072, 20, Vector3, 12),                        // COMPOSITIONSPOTLIGHT_SETOFFSET
    SCALAR(0x073, 13),                                         // COMPOSITIONSPOTLIGHT_SETOUTERCONEANGLE
    NODE_VALUE(0x074, 24, Vector4, 15),                        // COMPOSITIONSPOTLIGHT_SETOUTERCONECOLOR
    SCALAR(0x075, 16),                                         // COMPOSITIONSPOTLIGHT_SETOUTERCONEINTENSITY
    // COMPOSITIONSURFACEBITMAP (24B): surface handle @+8 (8B), BYTE flags @+16 -> UINT flags @+16 (rgOwned closes h).
    COPY( 0x076, 24, MilCmdCompositionSurfaceBitmap, 20, {8, 8, 8}, {16, 16, 1}),
    // Conditional expressions (an interaction tracker's).
    COPYV(0x077, 12, MilCmdConditionalExpressionAddConditions, 12, {8, 8, 4}),
    COPY( 0x078, 12, MilCmdConditionalExpressionSetDefault, 12, {8, 8, 4}),
    COPY( 0x079, 12, MilCmdConditionalExpressionSetSelection, 12, {8, 8, 4}),
    NODEV(0x07A, 16, ActNodeArray, Shape::Shapes),             // CONTAINERVECTORSHAPE_SETSHAPES
    // Desktop tree (shell render target, unsupported as on 10240).
    ROW(  0x087, 16, ActUnsupported),                           // DESKTOPTREE_CREATE
    ROW(  0x088, 12, ActUnsupported),                           // DESKTOPTREE_SETROOT
    SCALAR(0x089, 0),                                          // DROPSHADOW_SETBLURRADIUS
    NODE_VALUE(0x08A, 24, Vector4, 1),                         // DROPSHADOW_SETCOLOR
    NODE( 0x08B, 12, ActNodeReference, DropShadow::Mask),      // DROPSHADOW_SETMASK
    NODE_VALUE(0x08C, 20, Vector3, 3),                         // DROPSHADOW_SETOFFSET
    SCALAR(0x08D, 4),                                          // DROPSHADOW_SETOPACITY
    NODE( 0x08E, 12, ActNodeUInts, DropShadow::SourcePolicy),  // DROPSHADOW_SETSOURCEPOLICY
    // EffectBrush (Acrylic drawn as Win7 blur per docs/win10-19041-plan.md §4 Decision #2).
    COPY( 0x08F, 16, MilCmdEffectBrushSetInput, 16, {8, 8, 8}),
    COPY( 0x090, 12, MilCmdEffectBrushSetPropertySet, 12, {8, 8, 4}),
    COPY( 0x091, 16, MilCmdEffectBrushSetTemplate, 12, {8, 8, 4}),  // EFFECTBRUSH_SETTEMPLATE (+12: the graph's inputs)
    NODE_VALUE(0x092, 16, Vector2, 4),                         // ELLIPSEGEOMETRY_SETCENTERPOINT
    NODE_VALUE(0x093, 16, Vector2, 5),                         // ELLIPSEGEOMETRY_SETRADIUS
    // Expressions (19041 format: Step 5).
    COPY( 0x094, 44, MilCmdExpressionSetNodesInfo19041, 44, {8, 8, 36}),        // EXPRESSION_SETNODESINFO
    COPYV(0x095, 16, MilCmdExpressionSetReferenceInfo, 16, {8, 8, 8}),          // EXPRESSION_SETREFERENCEINFO
    COPYV(0x096, 16, MilCmdExpressionSetSources, 16, {8, 8, 8}),                // EXPRESSION_SETSOURCES
    // Filter effects: FILTEREFFECT_UPDATEINPUTS (same 16B+ layout as 10240).
    COPYV(0x097, 16, MilCmdFilterEffectSetInputs, 16, {8, 8, 8}),
    // Geometry clip transform (19041 takes a transform handle @+8 instead of inline 3x2 doubles).
    COPY( 0x0A2, 12, MilCmdGeometrySetTransformResource, 12, {8, 8, 4}),
    SCALAR19041(0x0A3, 2),                                     // GEOMETRY_SETTRIMEND
    SCALAR19041(0x0A4, 3),                                     // GEOMETRY_SETTRIMOFFSET
    SCALAR19041(0x0A5, 1),                                     // GEOMETRY_SETTRIMSTART
    NODEV(0x0A6, 16, ActNodeArray, Gradient::Stops),           // GRADIENTBRUSH_SETCOLORSTOPS
    NODE( 0x0A7, 12, ActNodeUInts, Gradient::ExtendMode),      // GRADIENTBRUSH_SETEXTENDMODE
    NODE( 0x0A8, 12, ActNodeUInts, Gradient::InterpolationSpace),  // GRADIENTBRUSH_SETINTERPOLATIONSPACE
    NODE( 0x0A9, 12, ActNodeUInts, Gradient::MappingMode),     // GRADIENTBRUSH_SETMAPPINGMODE
    NODE( 0x0AA, 12, ActNodeReference, Gradient::Transform),   // GRADIENTBRUSH_SETTRANSFORM
    // HWNDBITMAP (same 16B layout as 10240).
    COPY( 0x0BC, 16, MilCmdHwndBitmap, 16, {8, 8, 8}),
    // Interactions & hover source (input-side; rgOwned closes INTERACTION_SETINPUTSINK handle @+12 of item, after the
    // interaction duplicated it). The drag regions (DragRegions.h) take the sink, its window and the mouse configuration,
    // the interaction trackers (InteractionInput.h) the rest.
    COPY( 0x0C5, 24, MilCmdInteractionCapture, 24, {8, 8, 16}), // INTERACTION_CAPTUREMANIPULATIONINCOMPOSITOR
    COPY( 0x0C6, 12, MilCmdInteractionCapture, 24, {8, 8, 4}),  // INTERACTION_CAPTUREPOINTER: all of the contact
    ROW(  0x0C7, 12, ActIgnore),                                // INTERACTION_DISABLEOUTPUTPREDICTION: ours predicts nothing
    COPY( 0x0C8, 12, MilCmdInteractionSetHoverSource, 12, {8, 8, 4}),   // INTERACTION_SETHOVERSOURCE
    {     0x0C9, 16, false, ActInputSink19041, MilCmdInteractionSetInputSink, 32, {}, 0},          // INTERACTION_SETINPUTSINK
    ROW(  0x0CA, 12, ActIgnore),                                // INTERACTION_SETMANIPULATION: 0xDA pairs them too
    COPY( 0x0CB, 12, MilCmdInteractionSetProcess, 12, {8, 8, 4}), // INTERACTION_CREATIONCOMMAND
    {     0x0CC, 20, true,  ActInteractionConfiguration19041, MilCmdInteractionSetPointerConfiguration, 20, {}, 0}, // INTERACTION_UPDATECONFIGURATION
    // Palm rejection, input transparency, ...: set by dcomp's Partner interfaces only. A public interaction source sends
    // that it is a tracker's (2 at +16), which ours sees from the tracker.
    ROW(  0x0CD, 20, ActIgnore),                                // INTERACTION_UPDATEFLAGS
    B2U(  0x0CE, 12, MilCmdInteractionSetRails, 16, {8, 8, 2}), // INTERACTION_UPDATERAILS
    // Interaction trackers.
    COPY( 0x0CF, 20, MilCmdInteractionTrackerApplyPositionImpulse, 20, {8, 8, 12}),
    COPYV(0x0D0, 12, MilCmdInteractionTrackerApplyPositionShift, 12, {8, 8, 4}),
    COPY( 0x0D1, 24, MilCmdInteractionTrackerApplyScaleImpulse, 24, {8, 8, 16}),
    COPY( 0x0D2, 8,  MilCmdInteractionTrackerDwmRestartCompleted, 8),
    B2U(  0x0D3, 24, MilCmdInteractionTrackerDwmStarted, 24, {8, 8, 1}, {12, 12, 12}),
    COPY( 0x0D4, 12, MilCmdInteractionTrackerSetCallbackMask, 12, {8, 8, 4}),
    COPY( 0x0D5, 12, MilCmdInteractionTrackerSetCenterPointX, 12, {8, 8, 4}),
    COPY( 0x0D6, 12, MilCmdInteractionTrackerSetCenterPointY, 12, {8, 8, 4}),
    COPY( 0x0D7, 20, MilCmdInteractionTrackerSetDecayRates, 20, {8, 8, 12}),
    COPYV(0x0D8, 20, MilCmdInteractionTrackerSetInertiaModifiers, 20, {8, 8, 12}),
    COPYV(0x0DA, 12, MilCmdInteractionTrackerSetSources, 12, {8, 8, 4}),    // INTERACTIONTRACKER_SETMANIPULATIONS
    VALUE(0x0DB, 16, MilExpressionType::Vector2, 8, MilAnimatedProperty::TrackerMaxPosition),
    SCALAR(0x0DC, MilAnimatedProperty::TrackerMaxScale),
    VALUE(0x0DD, 16, MilExpressionType::Vector2, 8, MilAnimatedProperty::TrackerMinPosition),
    SCALAR(0x0DE, MilAnimatedProperty::TrackerMinScale),
    COPY( 0x0DF, 28, MilCmdInteractionTrackerSetRequestedDeltaPosition, 28, {8, 8, 12}, {24, 24, 4}),
    COPY( 0x0E0, 32, MilCmdInteractionTrackerSetRequestedPosition, 28, {8, 8, 16}, {28, 24, 4}),
    B2U(  0x0E1, 24, MilCmdInteractionTrackerSetPositionAnimation, 32, {12, 8, 1}, {8, 12, 4}, {20, 28, 4}),
    COPY( 0x0E2, 28, MilCmdInteractionTrackerSetRequestedScale, 24, {8, 8, 12}, {24, 20, 4}),
    B2U(  0x0E3, 32, MilCmdInteractionTrackerSetScaleAnimation, 32, {12, 8, 1}, {8, 12, 4}, {16, 16, 16}),
    COPY( 0x0E4, 20, MilCmdInteractionTrackerSetBinding, 16, {8, 4, 12}),   // the manager (type 89) is not created
    // Keyframe animations (19041 format: Step 5).
    COPYV(0x0E5, 12, MilCmdKeyframeAnimationAddExpressionResources, 12, {8, 8, 4}),     // KEYFRAMEANIMATION_ADDEXPRESSIONRESOURCES
    COPY( 0x0E6, 68, MilCmdKeyframeAnimationSetKeyframeData19041, 52, {8, 8, 40}, {64, 48, 4}), // KEYFRAMEANIMATION_SETKEYFRAMEDATA
    {     0x0E7, 16, true, ActBytesToDwords, MilCmdKeyframeAnimationSetPathData, 16, {{8, 8, 1}, {12, 12, 4}}, 0},   // KEYFRAMEANIMATION_SETPATHDATA
    COPY( 0x0E8, 12, MilCmdKeyframeAnimationSetPlaybackRate, 12, {8, 8, 4}),            // KEYFRAMEANIMATION_SETPLAYBACKRATE
    COPY( 0x0E9, 12, MilCmdKeyframeAnimationSetProgress, 12, {8, 8, 4}),                // KEYFRAMEANIMATION_SETPROGRESS
    COPY( 0x0EA, 12, MilCmdKeyframeAnimationSetProgressBehavior, 12, {8, 8, 4}),        // KEYFRAMEANIMATION_SETPROGRESSBEHAVIOR
    B2U(  0x0EB, 32, MilCmdKeyframeAnimationSetSeekState, 28, {24, 24, 1}, {8, 8, 16}), // KEYFRAMEANIMATION_SETSEEKSTATE
    B2U(  0x0EC, 32, MilCmdKeyframeAnimationUpdatePlaybackState, 24, {24, 20, 1}, {8, 8, 4}, {16, 12, 8}), // KEYFRAMEANIMATION_UPDATEPLAYBACKSTATE
    // LayerVisual (Step 5).
    NODE( 0x0ED, 12, ActNodeByte, Visual::AutomaticBounds),    // LAYERVISUAL_SETAUTOMATICBOUNDSEXPANSION
    NODE( 0x0EE, 12, ActNodeReference, Visual::Effect),        // LAYERVISUAL_SETEFFECT
    NODE( 0x0EF, 12, ActNodeByte, Visual::Flattening),         // LAYERVISUAL_SETFLATTENINGTOLOCALSPACE
    NODE( 0x0F0, 12, ActNodeReference, Visual::Shadow),        // LAYERVISUAL_SETSHADOW
    // Legacy animation trigger (10240's ANIMATIONTRIGGER_TRIGGER, same 16B layout).
    COPY( 0x0F1, 16, MilCmdAnimationTriggerTrigger, 16, {8, 8, 8}),
    // Legacy render target (unsupported as on 10240).
    ROW(  0x0F2, 48, ActUnsupported),                           // LEGACYRENDERTARGET_CREATE
    ROW(  0x0F3, 12, ActUnsupported),                           // LEGACYRENDERTARGET_SETDESKTOPTREE
    ROW(  0x0F5, 56, ActUnsupported),                           // LEGACYRENDERTARGET_UPDATETRANSFORM
    NODE_VALUE(0x0F7, 16, Vector2, 6),                         // LINEARGRADIENTBRUSH_SETENDPOINT
    NODE_VALUE(0x0F8, 16, Vector2, 5),                         // LINEARGRADIENTBRUSH_SETSTARTPOINT
    NODE_VALUE(0x0F9, 16, Vector2, 5),                         // LINEGEOMETRY_SETENDPOINT
    NODE_VALUE(0x0FA, 16, Vector2, 4),                         // LINEGEOMETRY_SETSTARTPOINT
    // ManipulationTransform (same 56B layout as 10240).
    ROWV( 0x102, 8,  ActIgnore),                                // MANIPULATION_INJECTMANIPULATION: dcomp's Test only
    COPY( 0x103, 28, MilCmdInteractionSourceSetModifiers, 28, {8, 8, 20}),                     // MANIPULATION_SETSOURCEMODIFIERS
    ROW(  0x104, 144, ActIgnore),                               // MANIPULATION_UPDATEEDGYEXPERIENCESOURCE: Partner only
    B2U(  0x105, 28, MilCmdInteractionSourceSetSettings, 32, {12, 8, 3}, {16, 20, 12}),        // MANIPULATION_UPDATESETTINGS
    COPY( 0x106, 56, MilCmdManipulationTransformSetComponents, 56, {8, 8, 48}),
    ROW(  0x107, 12, ActIgnore),                                // MANIPULATIONTRANSFORM_SETTRACINGCOOKIE
    // MaskBrush & NineGridBrush (19041 Visual Layer).
    COPY( 0x108, 12, MilCmdMaskBrushSetMask, 12, {8, 8, 4}),
    COPY( 0x109, 12, MilCmdMaskBrushSetSource, 12, {8, 8, 4}),
    COPY( 0x10C, 16, MilCmdNaturalAnimationSetBounceParameters, 16, {8, 8, 8}),
    B2U(  0x10D, 40, MilCmdNaturalAnimationSetCommonParameters, 32, {32, 20, 1}, {8, 8, 12}, {24, 24, 8}),
    VALUE(0x10E, 20, MilExpressionType::Vector3, 12, MilAnimatedProperty::NaturalFinalValue),
    VALUE(0x10F, 20, MilExpressionType::Vector3, 12, MilAnimatedProperty::NaturalInitialValue),
    VALUE(0x110, 20, MilExpressionType::Vector3, 12, MilAnimatedProperty::NaturalInitialVelocity),
    COPY( 0x111, 16, MilCmdNaturalAnimationSetSpringParameters, 16, {8, 8, 8}),
    COPY( 0x112, 16, MilCmdNineGridBrushSetInset, 16, {8, 8, 8}),
    B2U(  0x113, 12, MilCmdNineGridBrushSetHollow, 12, {8, 8, 1}),
    COPY( 0x114, 12, MilCmdNineGridBrushSetSource, 12, {8, 8, 4}),
    // Notification resource callback id (19041 sends to many types; forwards for visuals/expressions).
    {     0x115, 12, false, ActNotification19041, MilCmdNotificationResourceSetCallbackId, 12, {}, 0},
    // Partition commands & telemetry.
    ROW(  0x117, 16, ActForceRender),                           // PARTITION_FORCERENDER
    ROW(  0x11E, 24, ActSynchronize),                           // PARTITION_SYNCHRONIZE
    ROWV( 0x11F, 4,  ActIgnore),                                // PARTITION_TELEMETRYANIMATIONSCENARIOBEGIN
    ROW(  0x120, 32, ActIgnore),                                // PARTITION_TELEMETRYANIMATIONSCENARIOREFERENCE
    ROW(  0x121, 32, ActIgnore),                                // PARTITION_TELEMETRYANIMATIONSCENARIOUNREFERENCE
    ROW(  0x122, 16, ActIgnore),                                // PARTITION_TELEMETRYINPUTACTIVITY
    ROWV( 0x123, 4,  ActIgnore),                                // PARTITION_TELEMETRYSETAPPLICATIONID
    ROW(  0x124, 64, ActIgnore),                                // PARTITION_TELEMETRYTOUCHINTERACTIONBEGIN
    ROW(  0x125, 16, ActIgnore),                                // PARTITION_TELEMETRYTOUCHINTERACTIONEND
    ROW(  0x126, 96, ActIgnore),                                // PARTITION_TELEMETRYTOUCHINTERACTIONUPDATE
    NODE( 0x129, 20, ActNodeSection, Geometry::PathData),      // PATHGEOMETRY_SETPATH
    // PrimitiveColor & PrimitiveGroup (same layouts as 10240).
    COPY( 0x12B, 24, MilCmdPrimitiveColorSetValue, 24, {8, 8, 16}),
    COPYV(0x12C, 12, MilCmdPrimitiveGroupAddColorResources, 12, {8, 8, 4}),
    COPY( 0x12D, 20, MilCmdPrimitiveGroupAddPrimitives, 20, {8, 8, 12}),
    COPYV(0x12E, 12, MilCmdPrimitiveGroupAddSurfaceResources, 12, {8, 8, 4}),
    COPY( 0x12F, 8,  MilCmdPrimitiveGroupClearColorResources, 8, {}),
    COPY( 0x130, 8,  MilCmdPrimitiveGroupClearSurfaceResources, 8, {}),
    COPY( 0x131, 24, MilCmdPrimitiveGroupSetBoundsRect, 24, {8, 8, 16}),
    COPYV(0x132, 12, MilCmdPrimitiveGroupSetDirtyRect, 12, {8, 8, 4}),
    // Projected shadows.
    NODE( 0x133, 12, ActNodeReference, ShadowCaster::AncestorClip),    // PROJECTEDSHADOWCASTER_SETANCESTORCLIPVISUAL
    NODE( 0x134, 12, ActNodeReference, ShadowCaster::Brush),   // PROJECTEDSHADOWCASTER_SETBRUSH
    NODE( 0x135, 12, ActNodeReference, ShadowCaster::Visual),  // PROJECTEDSHADOWCASTER_SETCASTINGVISUAL
    NODE( 0x136, 12, ActNodeReference, ShadowCaster::Mask),    // PROJECTEDSHADOWCASTER_SETMASK
    NODE( 0x137, 12, ActNodeUInts, ShadowReceiver::DrawOrder), // PROJECTEDSHADOWRECEIVER_SETDRAWORDER
    NODE( 0x138, 12, ActNodeReference, ShadowReceiver::Mask),  // PROJECTEDSHADOWRECEIVER_SETMASK
    NODE( 0x139, 12, ActNodeReference, ShadowReceiver::Visual),    // PROJECTEDSHADOWRECEIVER_SETRECEIVINGVISUAL
    NODEV(0x13A, 12, ActNodeAppend, ShadowScene::Casters),     // PROJECTEDSHADOWSCENE_ADDCASTERS
    NODEV(0x13B, 12, ActNodeAppend, ShadowScene::Receivers),   // PROJECTEDSHADOWSCENE_ADDRECEIVERS
    NODE( 0x13C, 8,  ActNodeClear, ShadowScene::Casters),      // PROJECTEDSHADOWSCENE_CLEARCASTERS
    NODE( 0x13D, 8,  ActNodeClear, ShadowScene::Receivers),    // PROJECTEDSHADOWSCENE_CLEARRECEIVERS
    SCALAR(0x13E, 0),                                          // PROJECTEDSHADOWSCENE_SETBLURRADIUSMULTIPLIER
    NODE( 0x13F, 12, ActNodeReference, ShadowScene::Light),    // PROJECTEDSHADOWSCENE_SETLIGHTSOURCE
    SCALAR(0x140, 3),                                          // PROJECTEDSHADOWSCENE_SETMAXBLURRADIUS
    SCALAR(0x141, 4),                                          // PROJECTEDSHADOWSCENE_SETMAXOPACITY
    SCALAR(0x142, 5),                                          // PROJECTEDSHADOWSCENE_SETMINBLURRADIUS
    SCALAR(0x143, 6),                                          // PROJECTEDSHADOWSCENE_SETMINOPACITY
    SCALAR(0x144, 7),                                          // PROJECTEDSHADOWSCENE_SETOPACITYFALLOFF
    // PropertyChangeResource & PropertySet.
    {     0x145, 12, false, ActNotification19041, MilCmdVisualSetPropertyChangeMask, 12, {}, 1},
    ROWV( 0x146, 24, ActPropertySet19041),                      // PROPERTYSET_SETPROPERTYVALUE
    ROW(  0x147, 12, ActIgnore),                                // whether changes of its values are traced (ETW)
    // PROXYGEOMETRY_SETGEOMETRY: a CompositionGeometricClip's geometry.
    {     0x148, 12, false, ActProxyGeometry19041, MilCmdGeometryGroup, 16, {}, 0},
    NODE( 0x149, 12, ActNodeReference, ProxyGeometry::ViewBox),    // PROXYGEOMETRY_SETVIEWBOX
    NODE_VALUE(0x14A, 16, Vector2, 5),                         // RADIALGRADIENTBRUSH_SETELLIPSECENTER
    NODE_VALUE(0x14B, 16, Vector2, 6),                         // RADIALGRADIENTBRUSH_SETELLIPSERADIUS
    NODE_VALUE(0x14C, 16, Vector2, 7),                         // RADIALGRADIENTBRUSH_SETORIGINOFFSET
    // CRectangleGeometry: edges come as individual floats (0x14D, 0x14E, 0x151, 0x153) or as a position and a size (0x14F,
    // 0x152, vector2s); 0x150 carries radii + flags.
    SCALAR(0x14D, MilAnimatedProperty::RectangleBottom),        // RECTANGLEGEOMETRY_SETBOTTOMINSET
    SCALAR(0x14E, MilAnimatedProperty::RectangleLeft),          // RECTANGLEGEOMETRY_SETLEFTINSET
    VALUE(0x14F, 16, MilExpressionType::Vector2, 8, MilAnimatedProperty::RectangleOffset),  // RECTANGLEGEOMETRY_SETOFFSET
    {     0x150, 44, false, ActRectangle19041, MilCmdRectangleGeometrySetRadii, 40, {}, 0},
    SCALAR(0x151, MilAnimatedProperty::RectangleRight),         // RECTANGLEGEOMETRY_SETRIGHTINSET
    VALUE(0x152, 16, MilExpressionType::Vector2, 8, MilAnimatedProperty::RectangleSize),    // RECTANGLEGEOMETRY_SETSIZE
    SCALAR(0x153, MilAnimatedProperty::RectangleTop),           // RECTANGLEGEOMETRY_SETTOPINSET
    NODE( 0x156, 12, ActNodeReference, Visual::Source),        // REDIRECTVISUAL_SETREDIRECTEDVISUAL
    // CScalar (same 12B layout as 10240).
    COPY( 0x166, 12, MilCmdScalarSetValue, 12, {8, 8, 4}),
    NODEV(0x16E, 16, ActNodeArray, Visual::Shapes),            // SHAPEVISUAL_SETSHAPES
    NODE( 0x16F, 12, ActNodeReference, Visual::ViewBox),       // SHAPEVISUAL_SETVIEWBOX
    NODE( 0x174, 12, ActNodeReference, Shape::Fill),           // SPRITEVECTORSHAPE_SETFILLBRUSH
    NODE( 0x175, 12, ActNodeReference, Shape::Geometry),       // SPRITEVECTORSHAPE_SETGEOMETRY
    NODE( 0x176, 12, ActNodeByte, Shape::NonScalingStroke),    // SPRITEVECTORSHAPE_SETNONSCALINGSTROKE
    NODE( 0x177, 12, ActNodeReference, Shape::Stroke),         // SPRITEVECTORSHAPE_SETSTROKEBRUSH
    NODEV(0x178, 16, ActNodeArray, Shape::Dashes),             // SPRITEVECTORSHAPE_SETSTROKEDASHARRAY
    SCALAR(0x179, 10),                                         // SPRITEVECTORSHAPE_SETSTROKEDASHOFFSET
    SCALAR(0x17A, 11),                                         // SPRITEVECTORSHAPE_SETSTROKEMITERLIMIT
    NODE( 0x17B, 24, ActNodeUInts, Shape::DashCap),            // SPRITEVECTORSHAPE_SETSTROKESTYLE
    SCALAR(0x17C, 12),                                         // SPRITEVECTORSHAPE_SETSTROKETHICKNESS
    // SpriteVisual & SurfaceBrush (19041 Visual Layer).
    COPY( 0x17D, 12, MilCmdSpriteVisualSetBrush, 12, {8, 8, 4}),
    NODE( 0x17E, 12, ActNodeReference, Visual::Shadow),        // SPRITEVISUAL_SETSHADOW
    {     0x17F, 12, false, ActSurfaceAlignment19041, MilCmdSurfaceBrushSetAlignment, 16, {}, 0},
    COPY( 0x180, 12, MilCmdSurfaceBrushSetInterpolation, 12, {8, 8, 4}),
    COPY( 0x181, 12, MilCmdSurfaceBrushSetSnapToPixels, 12, {8, 8, 4}),
    COPY( 0x182, 12, MilCmdSurfaceBrushSetStretch, 12, {8, 8, 4}),
    COPY( 0x183, 28, MilCmdSurfaceBrushSetSurface, 28, {8, 8, 20}),
    COPY( 0x184, 12, MilCmdSurfaceBrushSetTransform, 12, {8, 8, 4}),
    {     0x185, 12, false, ActSurfaceAlignment19041, MilCmdSurfaceBrushSetAlignment, 16, {}, 1},
    // TableTransferEffect table update (same 16B+ layout as 10240).
    COPYV(0x186, 16, MilCmdTableTransferEffectUpdateTable, 16, {8, 8, 8}),
    NODE( 0x187, 12, ActNodeReference, Shape::Transform),      // VECTORSHAPE_SETTRANSFORM
    SCALAR(0x188, 3),                                          // VIEWBOX_SETHORIZONTALALIGNMENT
    NODE_VALUE(0x189, 16, Vector2, 0),                         // VIEWBOX_SETOFFSET
    NODE_VALUE(0x18A, 16, Vector2, 1),                         // VIEWBOX_SETSIZE
    NODE( 0x18B, 12, ActNodeUInts, ViewBox::Stretch),          // VIEWBOX_SETSTRETCH
    SCALAR(0x18C, 4),                                          // VIEWBOX_SETVERTICALALIGNMENT
    NODEV(0x190, 12, ActNodeAppend, Visual::ExcludedSharedLights), // VISUAL_ADDEXCLUDEDSHAREDLIGHTS
    // Visuals (19041 CVisual: offsets/sizes are floats, options are bytes, heat map is 32B, visible is new).
    NODEV(0x191, 12, ActNodeAppend, Visual::SharedLights),     // VISUAL_ADDSHAREDLIGHTS
    NODE( 0x192, 8,  ActNodeClear, Visual::ExcludedSharedLights), // VISUAL_CLEAREXCLUDEDSHAREDLIGHTS
    NODE( 0x193, 8,  ActNodeClear, Visual::SharedLights),      // VISUAL_CLEARSHAREDLIGHTS
    COPY( 0x196, 16, MilCmdVisualInsertChildAt, 16, {8, 8, 8}),
    COPY( 0x199, 8,  MilCmdVisualRemoveAllChildren, 8, {}),
    COPY( 0x19A, 12, MilCmdVisualRemoveChild, 12, {8, 8, 4}),
    COPY( 0x19C, 12, MilCmdVisualSetClip, 12, {8, 8, 4}),
    COPY( 0x19E, 12, MilCmdVisualSetContent, 12, {8, 8, 4}),
    ROW(  0x19F, 24, ActIgnore),                                // VISUAL_SETCONTEXTOVERRIDES: for a notification only
    COPY( 0x1A0, 12, MilCmdVisualSetEffect, 12, {8, 8, 4}),
    {     0x1A2, 32, false, ActHeatMap19041, MilCmdVisualSetHeatMapMode, 28, {}, 0},
    COPY( 0x1A3, 12, MilCmdVisualSetInteraction, 12, {8, 8, 4}),  // VISUAL_SETINTERACTION
    COPY( 0x1A4, 8,  MilCmdVisualSetModesToDefault, 8, {}),
    F2D(  0x1A5, 20, MilCmdVisualSetOffset, 32, {8, 8, 12}),    // 3 floats -> 3 doubles
    COPY( 0x1A6, 12, MilCmdVisualSetOpacity, 12, {8, 8, 4}),
    B2U(  0x1A7, 12, MilCmdVisualSetOptions, 16, {8, 8, 2}),    // 2 bytes -> 2 DWORDs
    COPY( 0x1A9, 12, MilCmdVisualSetRedrawRegionMode, 12, {8, 8, 4}),
    F2D(  0x1AA, 20, MilCmdVisualSetRelativeOffset, 24, {8, 8, 8}), // x, y floats -> 2 doubles (z ignored)
    F2D(  0x1AB, 16, MilCmdVisualSetRelativeSize, 24, {8, 8, 8}),   // 2 floats -> 2 doubles
    {     0x1AC, 48, false, ActRenderOptions19041, MilCmdVisualSetModes, 36, {}, 0},
    F2D(  0x1AD, 16, MilCmdVisualSetSize, 24, {8, 8, 8}),           // 2 floats -> 2 doubles
    COPY( 0x1B0, 12, MilCmdVisualSetTransform, 12, {8, 8, 4}),
    B2U(  0x1B1, 16, MilCmdVisualSetTransformParent, 16, {12, 12, 1}, {8, 8, 4}),
    B2U(  0x1B2, 12, MilCmdVisualSetVisible, 12, {8, 8, 1}),        // BYTE visible -> UINT visible
    COPY( 0x1B3, 12, MilCmdVisualSetWindowBackgroundTreatment, 12, {8, 8, 4}), // VISUAL_SETWINDOWBACKGROUNDTREATMENT
    NODE( 0x1B6, 8,  ActNodeFlag, VisualSurface::Frozen),      // VISUALSURFACE_FREEZE
    NODE_VALUE(0x1B7, 16, Vector2, MilNodeSlots::VisualSurface::RealizationSizeProperty), // VISUALSURFACE_SETREALIZATIONSIZE
    NODE_VALUE(0x1B8, 16, Vector2, 1),                         // VISUALSURFACE_SETSOURCEOFFSET
    NODE_VALUE(0x1B9, 16, Vector2, 2),                         // VISUALSURFACE_SETSOURCESIZE
    NODE( 0x1BA, 12, ActNodeReference, VisualSurface::SourceVisual), // VISUALSURFACE_SETSOURCEVISUAL
    NODE( 0x1BB, 12, ActNodeUInts, VisualSurface::StretchMode), // VISUALSURFACE_SETSTRETCHMODE
    // Filter effects, legacy whole-object updates, shared sections, geometry/region/transform groups (0x1D7..0x200).
    // 19041 CAffineTransform2DEffect (0x1801B337C): interp @+8, border @+12, matrix @+16 (24B), sharpness @+40.
    COPY( 0x1D7, 44, MilCmdAffineTransform2DEffect, 44, {16, 8, 24}, {8, 32, 8}, {40, 40, 4}),
    COPY( 0x1D8, 28, MilCmdArithmeticCompositeEffect, 28, {8, 8, 20}),
    COPY( 0x1DB, 12, MilCmdBlendEffect, 12, {8, 8, 4}),
    COPY( 0x1DC, 24, MilCmdBrightnessEffect, 24, {8, 8, 16}),
    COPY( 0x1DD, 96, MilCmdColorMatrixEffect, 96, {8, 8, 88}),
    COPY( 0x1DF, 12, MilCmdCompositeEffect, 12, {8, 8, 4}),
    COPY( 0x1E0, 24, MilCmdSharedSection, 20, {8, 8, 12}),      // CrossContainerGuestReadWriteSharedSection
    F2D(  0x1E1, 20, MilCmdEffectGroup, 24, {8, 8, 4}, {12, 16, 8}), // opacity float->double, flags+hTransform3D
    COPY( 0x1E2, 24, MilCmdFloodEffect, 24, {8, 8, 16}),
    COPY( 0x1E3, 20, MilCmdGaussianBlurEffect, 20, {8, 8, 12}),
    COPYV(0x1E5, 16, MilCmdGeometryGroup, 16, {8, 8, 8}),
    COPY( 0x1E6, 12, MilCmdHueRotationEffect, 12, {8, 8, 4}),
    B2U(  0x1E9, 56, MilCmdLinearTransferEffect, 60, {52, 52, 2}, {8, 8, 44}), // 2 bytes @+52 -> 2 DWORDs, 44B floats
    F2D(  0x1EB, 32, MilCmdMatrixTransform, 60, {8, 8, 24}),    // 6 floats -> 6 doubles
    COPY( 0x1EC, 72, MilCmdMatrixTransform3D, 72, {8, 8, 64}),
    {     0x1EE, 12, true,  ActRegionRects19041, MilCmdRegionGeometrySetRects, 12, {}, 0},
    F2D(  0x1EF, 20, MilCmdRotateTransform, 32, {8, 8, 12}),    // 3 floats -> 3 doubles
    F2D(  0x1F0, 36, MilCmdRotateTransform3D, 64, {8, 8, 28}),  // 7 floats -> 7 doubles
    COPY( 0x1F1, 12, MilCmdSaturationEffect, 12, {8, 8, 4}),    // CSaturationEffect (folded with CHueRotationEffect)
    F2D(  0x1F2, 24, MilCmdScaleTransform, 56, {8, 8, 16}),     // 4 floats -> 4 doubles
    F2D(  0x1F3, 32, MilCmdScaleTransform3D, 56, {8, 8, 24}),   // 6 floats -> 6 doubles
    // 19041 CShadowEffect (0x1801B32F0): blur @+8 (4B), color @+12 (16B), optimization @+28 (4B).
    COPY( 0x1F4, 32, MilCmdShadowEffect, 32, {12, 8, 16}, {8, 24, 4}, {28, 28, 4}),
    COPY( 0x1F5, 24, MilCmdSharedSection, 20, {8, 8, 12}),      // SHAREDSECTION (handle @+8, size @+16; 24B aligned)
    F2D(  0x1F7, 24, MilCmdSkewTransform, 40, {8, 8, 16}),      // 4 floats -> 4 doubles
    B2U(  0x1F9, 16, MilCmdTableTransferEffect, 28, {8, 8, 5}), // 5 bytes -> 5 DWORDs
    COPYV(0x1FA, 16, MilCmdTransform3DGroup, 12, {8, 8, 4}),
    COPYV(0x1FB, 16, MilCmdTransformGroup, 12, {8, 8, 4}),
    F2D(  0x1FC, 16, MilCmdTranslateTransform, 32, {8, 8, 8}),  // 2 floats -> 2 doubles
    F2D(  0x1FD, 20, MilCmdTranslateTransform3D, 32, {8, 8, 12}), // 3 floats -> 3 doubles
    COPY( 0x1FE, 48, MilCmdTurbulenceEffect, 48, {8, 8, 40}),
    COPY( 0x200, 12, MilCmdVisualReferenceController, 12, {8, 8, 4}),
    // Per-property commands generated by 19041 marshalers (0x209..0x2A2).
    SCALAR(0x209, MilAnimatedProperty::EffectGroupOpacity),
    COPY( 0x20A, 12, MilCmdEffectGroupSetFlags, 12, {8, 8, 4}),
    COPY( 0x20B, 12, MilCmdEffectGroupSetTransform3D, 12, {8, 8, 4}),
    {     0x249, 28, true,  ActRegionRects19041, MilCmdRegionGeometrySetRects, 12, {}, 0},
    {     0x24A, 28, true,  ActRegionRects19041, MilCmdRegionGeometrySetRects, 12, {}, 1},
    SCALAR(0x24B, MilAnimatedProperty::RotateAngle),
    SCALAR(0x24C, MilAnimatedProperty::RotateCenterX),
    SCALAR(0x24D, MilAnimatedProperty::RotateCenterY),
    SCALAR(0x24E, MilAnimatedProperty::Rotate3DAngle),
    SCALAR(0x24F, MilAnimatedProperty::Rotate3DAxisX),
    SCALAR(0x250, MilAnimatedProperty::Rotate3DAxisY),
    SCALAR(0x251, MilAnimatedProperty::Rotate3DAxisZ),
    SCALAR(0x252, MilAnimatedProperty::Rotate3DCenterX),
    SCALAR(0x253, MilAnimatedProperty::Rotate3DCenterY),
    SCALAR(0x254, MilAnimatedProperty::Rotate3DCenterZ),
    SCALAR(0x255, MilAnimatedProperty::ScaleX),
    SCALAR(0x256, MilAnimatedProperty::ScaleY),
    SCALAR(0x257, MilAnimatedProperty::ScaleCenterX),
    SCALAR(0x258, MilAnimatedProperty::ScaleCenterY),
    SCALAR(0x259, MilAnimatedProperty::Scale3DX),
    SCALAR(0x25A, MilAnimatedProperty::Scale3DY),
    SCALAR(0x25B, MilAnimatedProperty::Scale3DZ),
    SCALAR(0x25C, MilAnimatedProperty::Scale3DCenterX),
    SCALAR(0x25D, MilAnimatedProperty::Scale3DCenterY),
    SCALAR(0x25E, MilAnimatedProperty::Scale3DCenterZ),
    SCALAR(0x283, MilAnimatedProperty::SkewAngleX),
    SCALAR(0x284, MilAnimatedProperty::SkewAngleY),
    SCALAR(0x285, MilAnimatedProperty::SkewCenterX),
    SCALAR(0x286, MilAnimatedProperty::SkewCenterY),
    {     0x29A, 16, true, ActTransformGroup19041, MilCmdTransform3DGroup, 12, {}, 0},
    {     0x29B, 16, true, ActTransformGroup19041, MilCmdTransform3DGroupAppend, 12, {}, 0},
    {     0x29C, 16, true, ActTransformGroup19041, MilCmdTransformGroup, 12, {}, 0},
    {     0x29D, 16, true, ActTransformGroup19041, MilCmdTransformGroupAppend, 12, {}, 0},
    SCALAR(0x29E, MilAnimatedProperty::TranslateX),
    SCALAR(0x29F, MilAnimatedProperty::TranslateY),
    SCALAR(0x2A0, MilAnimatedProperty::Translate3DX),
    SCALAR(0x2A1, MilAnimatedProperty::Translate3DY),
    SCALAR(0x2A2, MilAnimatedProperty::Translate3DZ),
};

#undef COPY
#undef COPYV
#undef ROW
#undef ROWV
#undef F2D
#undef B2U
#undef SCALAR
#undef SCALAR_RAD
#undef VALUE
#undef SCALAR19041
#undef NODE_VALUE
#undef NODE
#undef NODEV

#define INIT(cmd) &cmd, sizeof(cmd)

// What sets CLayerVisual, CShapeVisual and CRedirectVisual apart from CVisual (CMilNode.h).
const MILCMD_RESOURCE_SETUINT c_initLayerVisual = {MilCmdResourceSetUInt, 0, MilNodeSlots::Visual::Kind,
                                                   MilNodeSlots::Visual::KindLayer};
const MILCMD_RESOURCE_SETUINT c_initShapeVisual = {MilCmdResourceSetUInt, 0, MilNodeSlots::Visual::Kind,
                                                   MilNodeSlots::Visual::KindShape};
const MILCMD_RESOURCE_SETUINT c_initRedirectVisual = {MilCmdResourceSetUInt, 0, MilNodeSlots::Visual::Kind,
                                                      MilNodeSlots::Visual::KindRedirect};

// Resource types created by 19041's decoder (docs/dcompmap-19041.md). CSpriteVisual (178) and CLayerVisual (91) map to
// TYPE_VISUAL until Step 5 adds their brush/layer fields so every visual tree command succeeds on them.
const TypeRow c_rgTypes19041[] =
{
    {1,   TYPE_AFFINETRANSFORM2DEFFECT, nullptr, 0},    // CAffineTransform2DEffect
    {2,   TYPE_ANIMATION, nullptr, 0},                  // CAnimation
    {5,   TYPE_ARITHMETICCOMPOSITEEFFECT, nullptr, 0},  // CArithmeticCompositeEffect
    {8,   TYPE_BACKDROPBRUSH, nullptr, 0},              // CBackdropBrush
    {12,  TYPE_BLENDEFFECT, nullptr, 0},                // CBlendEffect
    {13,  TYPE_BRIGHTNESSEFFECT, nullptr, 0},           // CBrightnessEffect
    {20,  TYPE_COLORBRUSH, nullptr, 0},                 // CColorBrush
    {21,  TYPE_GRADIENTSTOP, nullptr, 0},             // CColorGradientStop
    {22,  TYPE_COLORMATRIXEFFECT, nullptr, 0},          // CColorMatrixEffect
    {26,  TYPE_EFFECTTEMPLATE, nullptr, 0},             // CCompiledEffectTemplate
    {27,  TYPE_COMPONENTTRANSFORM2D, nullptr, 0},       // CComponentTransform2D
    {28,  TYPE_COMPONENTTRANSFORM3D, nullptr, 0},       // CComponentTransform3D
    {29,  TYPE_COMPOSITEEFFECT, nullptr, 0},            // CCompositeEffect
    {30,  TYPE_COMPOSITIONAMBIENTLIGHT, nullptr, 0},             // CCompositionAmbientLight
    {32,  TYPE_COMPOSITIONDISTANTLIGHT, nullptr, 0},             // CCompositionDistantLight
    {36,  TYPE_COMPOSITIONPOINTLIGHT, nullptr, 0},               // CCompositionPointLight
    {39,  TYPE_COMPOSITIONSPOTLIGHT, nullptr, 0},                // CCompositionSpotLight
    {40,  TYPE_COMPOSITIONSURFACEBITMAP, nullptr, 0},   // CCompositionSurfaceBitmap
    {43,  TYPE_CONDITIONALEXPRESSION, nullptr, 0},      // CConditionalExpression
    {44,  TYPE_CONTAINERSHAPE, nullptr, 0},           // CContainerVectorShape
    {46,  TYPE_SHAREDSECTION, nullptr, 0},              // CCrossContainerGuestReadWriteSharedSection
    {53,  TYPE_DROPSHADOW, nullptr, 0},               // CDropShadow
    {55,  TYPE_EFFECTBRUSH, nullptr, 0},                // CEffectBrush
    {56,  TYPE_EFFECTGROUP, nullptr, 0},                // CEffectGroup
    {57,  TYPE_ELLIPSEGEOMETRY, nullptr, 0},          // CEllipseGeometry
    {58,  TYPE_EXPRESSION, nullptr, 0},                 // CExpression
    {61,  TYPE_FLOODEFFECT, nullptr, 0},                // CFloodEffect
    {62,  TYPE_GAUSSIANBLUREFFECT, nullptr, 0},         // CGaussianBlurEffect
    {68,  TYPE_GEOMETRYGROUP, nullptr, 0},              // CGeometryGroup
    {79,  TYPE_HOVERPOINTERSOURCE, nullptr, 0},         // CHoverPointerSource
    {80,  TYPE_HUEROTATIONEFFECT, nullptr, 0},          // CHueRotationEffect
    {81,  TYPE_HWNDBITMAP, nullptr, 0},                 // CHwndBitmap
    {87,  TYPE_INTERACTION, nullptr, 0},                // CInteraction (its sink, mouse configuration, visual)
    {88,  TYPE_INTERACTIONTRACKER, nullptr, 0},         // CInteractionTracker
    {90,  TYPE_KEYFRAMEANIMATION, nullptr, 0},          // CKeyframeAnimation
    {91,  TYPE_VISUAL, INIT(c_initLayerVisual)},        // CLayerVisual
    {92,  TYPE_ANIMATIONTRIGGER, nullptr, 0},           // CLegacyAnimationTrigger
    {97,  TYPE_COMPOSITIONLINEARGRADIENT, nullptr, 0}, // CLinearGradientBrush
    {99,  TYPE_LINEARTRANSFEREFFECT, nullptr, 0},       // CLinearTransferEffect
    {100, TYPE_LINEGEOMETRY, nullptr, 0},             // CLineGeometry
    {103, TYPE_INTERACTIONSOURCE, nullptr, 0},          // CManipulation
    {104, TYPE_MANIPULATIONTRANSFORM, nullptr, 0},      // CManipulationTransform
    {105, TYPE_MASKBRUSH, nullptr, 0},                  // CMaskBrush
    {107, TYPE_MATRIXTRANSFORM, INIT(c_initMatrix)},    // CMatrixTransform
    {108, TYPE_MATRIXTRANSFORM3D, INIT(c_initMatrix3D)},// CMatrixTransform3D
    {110, TYPE_NATURALANIMATION, nullptr, 0},           // CNaturalAnimation
    {111, TYPE_NINEGRIDBRUSH, nullptr, 0},              // CNineGridBrush
    {124, TYPE_COMPOSITIONPATHGEOMETRY, nullptr, 0},  // CPathGeometry
    {126, TYPE_PRIMITIVECOLOR, nullptr, 0},             // CPrimitiveColor
    {127, TYPE_PRIMITIVEGROUP, nullptr, 0},             // CPrimitiveGroup
    {130, TYPE_SHADOWCASTER, nullptr, 0},               // CProjectedShadowCaster
    {131, TYPE_SHADOWRECEIVER, nullptr, 0},             // CProjectedShadowReceiver
    {132, TYPE_SHADOWSCENE, nullptr, 0},                // CProjectedShadowScene
    {134, TYPE_PROPERTYBAG, nullptr, 0},                // CPropertySet
    {135, TYPE_PROXYGEOMETRY, nullptr, 0},              // CProxyGeometry
    {136, TYPE_COMPOSITIONRADIALGRADIENT, nullptr, 0}, // CRadialGradientBrush
    {138, TYPE_RECTANGLEGEOMETRY, INIT(c_initRectangle)}, // CRectangleGeometry
    {141, TYPE_VISUAL, INIT(c_initRedirectVisual)},     // CRedirectVisual
    {142, TYPE_REGIONGEOMETRY, nullptr, 0},             // CRegionGeometry
    {148, TYPE_ROTATETRANSFORM, nullptr, 0},            // CRotateTransform
    {149, TYPE_ROTATETRANSFORM3D, nullptr, 0},          // CRotateTransform3D
    {150, TYPE_SATURATIONEFFECT, nullptr, 0},           // CSaturationEffect (CFilterEffect in 19041 factory)
    {151, TYPE_SCALAR, nullptr, 0},                     // CScalar
    {152, TYPE_SCALETRANSFORM, INIT(c_initScale)},      // CScaleTransform
    {153, TYPE_SCALETRANSFORM3D, nullptr, 0},           // CScaleTransform3D
    {167, TYPE_SHADOWEFFECT, nullptr, 0},               // CShadowEffect
    {168, TYPE_VISUAL, INIT(c_initShapeVisual)},        // CShapeVisual
    {169, TYPE_SHAREDSECTION, nullptr, 0},              // CSharedSection
    {173, TYPE_SKEWTRANSFORM, nullptr, 0},              // CSkewTransform
    {177, TYPE_SPRITESHAPE, nullptr, 0},              // CSpriteVectorShape
    {178, TYPE_VISUAL, nullptr, 0},                     // CSpriteVisual (brush stored in m_pContent)
    {180, TYPE_SURFACEBRUSH, nullptr, 0},               // CSurfaceBrush
    {182, TYPE_TABLETRANSFEREFFECT, nullptr, 0},        // CTableTransferEffect
    {187, TYPE_TRANSFORM3DGROUP, nullptr, 0},           // CTransform3DGroup
    {188, TYPE_TRANSFORMGROUP, INIT(c_initGroup)},      // CTransformGroup
    {189, TYPE_TRANSLATETRANSFORM, INIT(c_initTranslate)}, // CTranslateTransform
    {190, TYPE_TRANSLATETRANSFORM3D, nullptr, 0},       // CTranslateTransform3D
    {191, TYPE_TURBULENCEEFFECT, nullptr, 0},           // CTurbulenceEffect
    {193, TYPE_VIEWBOX, nullptr, 0},                  // CViewBox
    {195, TYPE_VISUAL, nullptr, 0},                     // CVisual
    {199, TYPE_VISUALREFERENCECONTROLLER, nullptr, 0},  // CVisualReferenceController
    {200, TYPE_VISUALSURFACE, nullptr, 0},            // CVisualSurface
    {202, TYPE_WINDOWBACKDROPBRUSH, nullptr, 0},        // CWindowBackdropBrush (Win7 blur)
};

#undef INIT

const Format c_stream19041 =
{
    // NtDCompositionGetConnectionBatch's list: identical 40-byte UCE_RDP_HEADERs (19041 dwmcore
    // CKernelTransport::DispatchBatches 0x1800A13E0, CComposition::ProcessPartitionCommand 0x1800A1470).
    0, 8, 16, 24, 32,
    5, 6, 7, 8,
    // PARTITION_SYNCHRONIZE (0x11E): item size 28 (cmd 24), event handle @+12 of item (+8 of cmd), BYTE flag @+20
    // (19041 dwmcore CGlobalComposition::Partition_Synchronize 0x180162640).
    0x11E, 28, 12, 20,
    // Owned handles win32kbase opens in the DWM's process (item offsets from item start).
    {
        {0x1F5, 28, 12},    // SHAREDSECTION (CSharedSectionMarshaler::EmitUpdateCommands 0x1C006D1B0)
        {0x1E0, 28, 12},    // CrossContainerGuestReadWriteSharedSection
        {0x076, 28, 12},    // COMPOSITIONSURFACEBITMAP (CCompositionSurfaceBitmapMarshaler::EmitUpdateCommands 0x1C007B5F0)
        {0x0C9, 20, 12},    // INTERACTION_SETINPUTSINK (CInteractionMarshaler::EmitInputSink 0x1C007CE54)
        {0x03B, 36, 28},    // COMPILEDEFFECTTEMPLATE event (CCompiledEffectTemplateMarshaler::EmitUpdate 0x1C006FEE0)
    },
    // CVisual type (195) and 3-arg NtDCompositionSubmitDWMBatch(ch, batch, nullptr).
    195, true,
    // Composition surfaces (DCompSurfaces.h): dxgkrnl on 19041.
    {
        // The update (200 bytes; dxgkrnl CCompositionSurface::GetSurfaceUpdate 0x1C0010EF0, dwmcore
        // CGlobalSurfaceManager::ProcessSurfaceUpdates 0x18009C3E0): LUID +4, binding +16, realization index +24,
        // dirty region +32, scroll +40, attributes +72.
        200, 4, 16, 72, c_ibNone, 32, c_ibNone,
        24,
        // Realization (CSM_REALIZATION_INFO, 32 bytes): type +0 (2: DX handle), index +4, handle +8, adapter LUID +16.
        2, 4, 16,
        // Binding (1040 bytes; NtQueryCompositionSurfaceBinding 0x1C000F220, CBindInfo::Initialize 0x180038804):
        // type +0 (1 single buffer, 2 FlipEx swap chain, 3 composition swap chain with stats handle @+0x378),
        // buffer info +136 (realization type +136, count +140, buffers @+144, 24 bytes each, adapter LUID @+8).
        1040, 0, 136, 8, 0, 4, 8, 24, 8,
        1, 2,
        3, 0x378,
        // Swap chain handles (256 bytes; NtOpenCompositionSurfaceSwapChainHandleInfo 0x1C000F430): count +0, handles +8.
        256, c_ibNone, 0, 8, 31,
        // Scroll +40: {flag, rectangle, offset}, 28 bytes.
        40,
        // Attributes: rotation +64, no mode DWORD, source rect +48, matrix +68.
        64, c_ibNone, 48, 68,
        // No fence to release: the handles carry none.
        {},
        // The system calls take the binding by address.
        true,
    },
    c_rgOps19041, ARRAYSIZE(c_rgOps19041),
    c_rgTypes19041, ARRAYSIZE(c_rgTypes19041),
};
}

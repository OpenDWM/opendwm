#pragma once

// PORT10: the session theme's transition animations (docs/CTransitionScheduler.md). Windows 8 and later themes have
// an "Animations" class: for a storyboard (the part) and a target group (the state), a list of transforms, each a
// translation, scale, opacity or clip with a start time, a duration and a timing function from the "TimingFunction"
// class. 10240's udwm reads them with uxtheme's GetThemeAnimationProperty, GetThemeAnimationTransform and
// GetThemeTimingFunction (CAnimationEngine), which Windows 7's uxtheme lacks: they are bindings (Bindings.inl), so on
// Windows 7 no theme has transitions. The classes come from the session's theme (OpenThemeData), whatever theme source
// the frames use (ThemeSource.h): a Windows 7 .msstyles has no Animations class.
//
// The structures are uxtheme's (TA_TRANSFORM, TA_TRANSFORM_2D, TA_TRANSFORM_OPACITY, TA_CUBIC_BEZIER), declared here
// because udwm builds for Windows 7's SDK level.

#include <windows.h>
#include <uxtheme.h>

namespace TransitionTheme
{
// TA_TRANSFORM_TYPE. 10240's theme also has 258 and 260 (56 bytes each, undocumented), which are read and skipped.
enum TransformType : DWORD
{
    TransformTranslate = 0,     // TATT_TRANSLATE_2D, in pixels
    TransformScale = 1,         // TATT_SCALE_2D
    TransformOpacity = 2,       // TATT_OPACITY
    TransformClip = 3,          // TATT_CLIP
};

// TA_TRANSFORM_FLAG.
enum TransformFlags : DWORD
{
    TransformUserValues = 0x1,  // TATF_TARGETVALUES_USER: the values come from the caller (the DWM's rectangles)
    TransformHasInitial = 0x2,  // TATF_HASINITIALVALUES
    TransformHasOrigin = 0x4,   // TATF_HASORIGINVALUES
};

// TA_PROPERTY_FLAG.
const DWORD c_groupHasStagger = 0x1;    // TAPF_HASSTAGGER

// One transform, its timing function resolved (linear when it has none, or one that is not a cubic Bezier).
struct Transform
{
    DWORD type;                 // TransformType
    DWORD flags;                // TransformFlags
    DWORD startMs;
    DWORD durationMs;
    float bezier[4];            // x1, y1, x2, y2
    float x, y;                 // translate, scale: the target values; opacity: x
    float initialX, initialY;   // opacity: initialX
    float originX, originY;     // scale: the fixed point, as a fraction of the window
};

const UINT c_cMaxTransforms = 8;

// A target group of a storyboard: TAP_FLAGS, TAP_STAGGERDELAY, TAP_STAGGERDELAYCAP and the transforms.
struct Group
{
    DWORD flags;
    DWORD staggerMs;
    DWORD staggerCapMs;
    UINT cTransforms;
    Transform transforms[c_cMaxTransforms];
};

// Whether the running build's uxtheme has the three functions.
bool IsSupported();

// The session theme's classes (OpenThemeData(nullptr, ...)); nullptr when unsupported or absent. Close closes them.
HTHEME OpenAnimations();
HTHEME OpenTimingFunctions();
void Close(HTHEME hTheme);

// Tests: while set, the Open functions return these handles and Close leaves them alone.
void SetThemeForTests(HTHEME hAnimations, HTHEME hTiming);

// Reads the group of storyboard iStoryboard, target iTarget. hTiming may be nullptr (every transform linear). false when
// the theme has no such group, or it has no transforms.
bool GetGroup(HTHEME hAnimations, HTHEME hTiming, int iStoryboard, int iTarget, Group *pGroup);
}

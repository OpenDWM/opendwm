# Lighting

**OpenDWM** (namespace; not in the original; `../../docs/dcomp-plan.md` §11). 19041's composition lights
(`CCompositionAmbientLight` 30, `..DistantLight` 32, `..PointLight` 36, `..SpotLight` 39, `CLightStack` and the lighting
shaders): what a visual draws in the light of the lights that target it or a visual above it. The lights are nodes
(`CMilNode.md`), types 0x4F44-0x4F47.

## Which lights
`GetLights(visual)` walks from the root down, as 19041's `CLightStack::GetDestLightsArray` (0x18000FB84) and
`CHwLightCollectionBuffer::UpdateLightInfo` (0x18000FDF4) do: each visual's shared lights, and the lights whose targets
name it. A light counts once, and not at all when a visual on the way excludes it. A disabled light, and one whose
coordinate space is no visual above, count as none. Ambient lights are added up; of the others the first two count. A black
light (`IsBlackColor` 0x1800C219C) shines on nothing. False: no light is for the visual, which is then drawn as it is; with
black lights only it is black.

## Drawing
`Draw` makes a pass for the ambient light, which has the alpha, and adds one for each of the others
(`FilterEffectShader::SceneLight`, 19041's `PSSceneLight`). Either the image's colours are lit, or, for a scene-lighting
effect (`EffectGraph.md`), the light on a normal map or a plane is the output, with the effect's amounts (ambient, diffuse,
specular, shine) and model (Blinn-Phong or physically based).

`GetToVisual` gives the pixels' places on the visual's plane; `SetLight` takes them to the light's space and computes the
light's colours, attenuation (`TransformAttenuation` 0x1800204B0), cutoff, cones and the eye's place
(`CalcEyePointOrVector` 0x18002054C: a point when the light's coordinate space is seen in perspective, else along z).

`// BUG FIX`: 19041 takes the plane's normal to the device and back with the 3x3 parts of the matrices only
(`CalculateTBNFrameFrom3Vertices` 0x180021658 loses w). In a perspective the normal then leans the more, the further the
window is from the screen's corner, and a lit visual darkens as its window moves. Ours stands on the plane. This is
wucsuite's `perspective` cell, the one cell of page 6 that differs.

## Changes
`NotifyVisuals`: a light's own change redraws its targets. What they do is no change of the light's (`CMilNode.md`).

A spot light that shines straight down reaches only the visuals its cone meets (`SpotReaches`, 19041's
`CCompositionSpotLight::AffectsVisual` 0x180003C30); any other light, and a visual that is no plain rectangle in the light's
plane, count as met. XAML's Reveal light follows the pointer over all of Start, and lights one or two tiles of it. So:

- `GetLights` leaves out a spot light that does not reach the visual, and marks one it does (`CMilVisual::m_fSpotLit`);
- a spot light's change redraws only the visuals it reached when they were last drawn and those it reaches now
  (`NotifyReached`), not the whole tree of its targets.

Trace line 44851.

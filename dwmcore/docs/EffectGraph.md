# CEffectGraph, CMilEffectTemplateDuce

**OpenDWM** (not in the original; `../../docs/dcomp-plan.md` §11). What a 19041 effect brush draws. An application
describes an effect with Windows.UI.Composition's `CreateEffectFactory`; `wuceffects.dll` flattens and serializes the
description into a shared section. 19041's dwmcore compiles pixel shaders of it. Ours draws it node by node with
`FilterEffectPass`es (`CFilterEffectRenderer.md`).

`CMilEffectTemplateDuce` (type 0x4F48, command 0x4F82 `EFFECTTEMPLATE`; 19041's `CCompiledEffectTemplate`, 26) holds a
graph; an effect brush takes it with 0x4F83 `EFFECTBRUSH_SETTEMPLATE`.

## The graph
`Create` reads the bytes as `FlattenedEffectGraph`'s constructor does (`wuceffects.dll` 0x180002D3C): at most 4 inputs, 5
subgraphs, 25 nodes and 375 animatable properties. `E_INVALIDARG` for one that is not whole or names an unknown effect.

- `Node`: a type (`c_rgTypes`, wuceffects' table at 0x180031000), its sources and its property structure.
- `Source`: another node, a named input of the brush, or a subgraph's output.
- `Animatable`: property i of the brush's property set, and how it maps to a node's property (`Mapping`).

## Drawing
`Draw(context, client, space, rc, output)`: the pixels `rc` of the output. Each node asks its sources for the pixels it
reads, and keeps its image for the drawing. An effect that moves or spreads its input stops 2048 pixels outside the brush.
`Client` is the brush's side: it draws the named inputs, gives property values, and lights a scene-lighting effect
(`Lighting.md`).

**Values between effects.** 19041 links the effects of a subgraph into one shader, so what one hands the next may lie
outside 0..1. Such an image is of half floats (R16G16B16A16), and a composite's or an alpha mask's blends build up in one.
A subgraph's output is a texture of the target's format, and is cut to 0..1. This shows in acrylic, whose saturation
overshoots before its tint (wucsuite's `chain.tint.acrylic`).

**Blur.** 19041 shrinks a blur's input (`CCustomBlur::DetermineOutputScale` 0x1800401A4, `BuildEffect` 0x180040220), leaves
out one of the small pixels at each edge and mirrors the rest. `GetBlurInset` is that pixel in ours, which blurs at full
size.

**Lighting effects** light a plane, not the input's height map, as 19041's do.

**White noise** is laid out in the brush's units (guess).

**Graphs that draw nothing.** Each of Start's tiles has reveal brushes: a scene-lighting effect multiplied into a few
others, transparent away from the light. `IsTransparent` works out, node by node, the range a pixel's channels can have
(`CEvaluation::GetRange`), taking an input as anything in 0..1 and light as known only where it is even
(`Client::GetEvenLight`). When no channel can reach half a level the brush draws nothing. An effect it does not work out
counts as drawing. A frame of Start took 343-375 passes before, 38 after.

## Against Windows
Page 3 of wucsuite: 32 of 36 cells. `backdrop.blur` is OpenDWM's glass on purpose (`../../docs/accent-plan.md`).
`blur.soft` and `blur.hard` differ by 2.6 levels on average at the blur's outer ring, probably from Windows' smaller
input (guess), and `chain.tint.acrylic` by 1.6 for the same reason.

Trace lines 44790-44806, 44858-44859, 45082-45084.

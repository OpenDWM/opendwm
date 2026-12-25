# CMilEffectGroupDuce

**OpenDWM** (not in the original; `../../docs/dcomp-plan.md` D2c). **Base:** `CMilSlaveResource` · **Type:** 0x4F03
`TYPE_EFFECTGROUP` · **Command:** 0x4F06 `MILCMD_EFFECTGROUP` (24 bytes).

## Purpose
10240's `CEffectGroup` (type 8): an opacity and a 3D transform that a visual's effect (`VISUAL_SETEFFECT`, 0x4F07)
applies to the visual and its subtree. XAML's opacity and its entrance animations go through them.

## State
- `m_opacity` (double), 1 by default as 10240's (`CResourceFactory::Create` 0x180068F74).
- `m_flags` (UINT, (guess: name)): the command's +0x10, which 10240 keeps at +48; 0 in every D0 tape. Kept, not used.
- `m_pTransform`: a 3D transform (type 0x0E), a 2D one (type 0x26, as a 4x4: 10240's `CTransform` is a
  `CTransform3D`; `CMilTransform3DDuce::Find`, `GetMatrixOf`) or nullptr; the group is its dependent.

## Methods
- `ProcessUpdate`: `{opacity, flags, hTransform3D}` (10240's `CEffectGroup::ProcessUpdate` 0x180023FB0); the
  dispatcher checked the handle's type. Failure line 40601 (`RegisterNotifier`): OpenDWM's.
- `GetOpacity`: the opacity as a float in [0, 1]; above 1 or NaN gives 1, below 0 gives 0 (10240's
  `CVisual::GetEffectAlpha` 0x1800DD3A8).
- `OnChanged`: the default (`TRUE`), so a change reaches the visuals that use the group (`CMilVisual::OnChanged`).

## OpenDWM: animations (`../../docs/dcomp-plan.md` D3)
`SetProperty(0, value)`: the opacity, notified when it changed (10240's `CEffectGroup::SetProperty` 0x180023EF0);
another id: `E_INVALIDARG` (40602).

## Rendering
`CMilVisual::GetRenderOpacity` multiplies the visual's opacity by `GetOpacity`; `CMilVisual::GetTransform3D` applies
`m_pTransform` before the visual's transform, and the walkers push it inside the visual's clip
(`CMilVisual::GetEffectTransform3D`). D2 renders the transform's nearest 2D affine; D4 renders it in 3D.

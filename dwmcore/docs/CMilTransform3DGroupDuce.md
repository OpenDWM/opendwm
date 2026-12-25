# CMilTransform3DGroupDuce

**OpenDWM** (not in the original; `../../docs/dcomp-plan.md` D2c). **Base:** `CMilTransform3DDuce` (type 0x0E) ·
**Type:** 0x4F02 `TYPE_TRANSFORM3DGROUP` · **Command:** 0x4F05 `MILCMD_TRANSFORM3DGROUP` (12 bytes + handles).

## Purpose
The product of a list of 3D transforms, in order: 10240's `CTransform3DGroup` (type 30).

## State
`m_cChildren`, `m_rgpChildren` (heap array; the group is a dependent of each child).

## Methods
- `ProcessUpdate`: `{cbChildren}` + that many bytes of 3D or 2D transform handles (`UnmarshalResourceArray`, type 0x0E
  or 0x26: 10240's `CTransform` is a `CTransform3D`, `CTransform::IsOfType` 0x18007FC00), which
  replace the old ones (10240's `ProcessUpdate` 0x180081358, whose command has a fixed part of 16 bytes: the decoder
  drops its second DWORD, 0). Failure lines 40501 (unmarshal), 40502 (notifiers): OpenDWM's.
- `GetRealization`: the identity, times each child's matrix in order (`CMilTransform3DDuce::GetMatrixOf`; 10240's
  0x1800088A0). Inside a reference
  cycle the group is entered once (`EnterResource`); the inner entry is the identity.
- `Append`, `UnRegisterNotifiers`, `IsOfType` (0x4F02, 0x0E).

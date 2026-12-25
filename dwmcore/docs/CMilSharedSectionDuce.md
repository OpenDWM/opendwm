# CMilSharedSectionDuce

**OpenDWM** (not in the original; `../../docs/dcomp-plan.md` D2d). **Base:** `CMilSlaveResource` · **Type:** 0x4F04
`TYPE_SHAREDSECTION` · **Command:** 0x4F08 `MILCMD_SHAREDSECTION` (20 bytes).

## Purpose
10240's `CSharedSection` (type 82): a section another process writes. XAML's D2D writes its compositor primitives into
such sections; a primitive group (`CMilPrimitiveGroupDuce`) takes its content from one (`PRIMITIVEGROUP_ADDPRIMITIVES`
names the section, an offset and a size). Animations read their primitives, keyframe animations their keyframes and
expressions their programs from them; expressions keep their caches in them, which dwmcore writes (D7e2).

## State
- `m_pbView`, `m_cbView`: the view (the whole `cbSection` from offset 0), or nullptr and 0.
- `m_fWritable`: the view was mapped for writing (`FILE_MAP_WRITE`, as 10240 maps every section); a section of read-only
  access is mapped `FILE_MAP_READ` instead.

## Methods
- `ProcessUpdate`: `{hSection (8 bytes), cbSection}`. Unmaps the old view, then maps `cbSection` bytes of `hSection` when
  both are non-zero. A section that cannot be mapped leaves no view; the command succeeds either way, as 10240's.
  - **The handle stays the sender's.** dwmcore maps the view while the command runs and never closes the handle; the
    view keeps the section alive. On 10240 the sender is KernelFrame, which closes every handle the kernel opened in our
    process after the item is decoded (`DComp10240.inl`, `rgOwned`).
  - 10240's `ProcessUpdate` (0x180084A64) only keeps the handle; its `OnChanged` (0x180084970) maps the view
    (`FILE_MAP_WRITE`) and closes the handle.
- `Resolve(ib, cb)`: `m_pbView + ib` when `ib < m_cbView` and `cb <= m_cbView - ib`, else nullptr (10240's
  `ResolveAllocation` 0x1800DD550).
- `ResolveWritable(ib, cb)`: the same for dwmcore to write (an expression's cache); nullptr for a read-only view too.
- Destructor: unmaps the view. 10240's (0x1800849F0) hands the view to the composition to unmap later, since its D2D
  command lists may still read it; our primitive groups copy what they read, so nothing outlives the view.

## Readers
Primitive groups copy what they read when their command runs; animations (`CMilAnimationDuce`, D3) hold a reference
and read their primitives from the view every frame, as 10240's `CSharedSectionAnimationPrimitiveBuffer` does.

# CTopLevelMesh2DVisual

**Base:** `CMesh2DVisual` (→ `CCanvas` → `CVisual`) · **Implements:** none · **Size:** 0x110 bytes (272) (from `CTopLevelWindow::Initialize`, `CTopLevelWindow.c:4240`: `AllocClear(272)`, then `CTopLevelMesh2DVisual::CTopLevelMesh2DVisual`)
**Source:** `../shared/dll/udwm/export/classes/CTopLevelMesh2DVisual.c` (5 functions). Vtable `CTopLevelMesh2DVisual::vftable` @ `0x7FF72FE2AA0`; scalar deleting dtor @ `0x7FF72FBB480`.

## Purpose
The mesh visual that a top-level window uses for its frame and glass. It is a `CMesh2DVisual` whose mesh images are split in two groups: images with index 0..12 and 23+ make up the window's normal mesh draw (`UpdateMesh`), while images 13..22 (and, for the live-preview path, up to 26) are reserved for a second mesh that `GetInstructionForLivePreview` builds for Aero Peek / live-preview thumbnails. The owning `CTopLevelWindow` creates it in `CTopLevelWindow::Initialize(channel, bool)` and reaches it through its own qword index 31 (`+0xF8`).

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 .. +0x108 | | `CMesh2DVisual` base | see `CMesh2DVisual.md` (image list at +0xE0, clip margins at +0x100). |
| +0x108 | `BYTE` | m_fCloneAsCanvas | Set to 1 by `CTopLevelWindow::CloneVisualTreeForLivePreview` before the clone (CTopLevelWindow.c:6981) and back to 0 after it (CTopLevelWindow.c:7000). While set, `CloneVisualTree` takes the plain-canvas path. Zero from the allocation. |
| +0x110 | | (end) | sizeof 0x110. |

## Vtable
| Slot | Offset | Address | Method |
|------|--------|---------|--------|
| 0 | +0x00 | `0x7FF72FBB480` | scalar deleting destructor (`CTopLevelMesh2DVisual::~CTopLevelMesh2DVisual`) |
| 1 | +0x08 | `0x7FF72FB1190` | `Initialize` (inherited `CMesh2DVisual::Initialize`) |
| 2 | +0x10 | `0x7FF72FA2E70` | `UpdateRenderData` (CVisual) |
| 3 | +0x18 | `0x7FF72FA14E0` | `ValidateVisual` (CVisual) |
| 4 | +0x20 | `0x7FF72FA3070` | `ValidateVisualPostSubgraph` (inherited from CMesh2DVisual) |
| 6 | +0x30 | `0x7FF72FB03B0` | `UpdateLayout` (inherited from CMesh2DVisual) |
| 15 | +0x78 | `0x7FF72FBEA68` | `CloneVisualTree(CVisual**)` (own) |
| 19 | +0x98 | `0x7FF72FA81C4` | `UpdateMesh()` (own; differs from CMesh2DVisual's) |

All other slots are as in `CVisual.md` / `CMesh2DVisual.md`.

## Methods

### `virtual HRESULT CTopLevelMesh2DVisual::UpdateMesh()` — 0x7FF72FA81C4 (vt[19])
Same pipeline as `CMesh2DVisual::UpdateMesh` (clip RECT from `m_pClipMargins`, `ClearInstructions`, a mesh-list resource of type 13, `CMeshImage::SetMarginClip` and `Validate` for every image, `129` begin / append / end, `AddDrawMesh2DInstruction`). Differences:
- **Index exclusion.** Images with index `v` where `13 <= v <= 22` (0xD..0x16) are excluded from the draw list: they are not counted and their handles are not appended. The test is `if (v < 0xD || v > 0x16)`.
- **Texture selection** is unchanged: the first non-NULL `img->m_pSource->m_pTexture` among all images (including the excluded ones) is the draw texture.
- **Count** passed to `BeginCommand` is `4 * (number of non-excluded images that have a texture)`.
- Errors (source lines): `0x34` ClearInstructions, `0x3C` mesh-list Create, `0x4E` `CMeshImage::Validate`, `0x5C` BeginCommand, `0x68` AppendCommandData, `0x6D` EndCommand, `0x6E` AddDrawMesh2DInstruction. On the append-error path and on Validate error the code jumps to the common release; the EndCommand path has the same latent open-channel issue as CMesh2DVisual.

### `HRESULT CTopLevelMesh2DVisual::GetInstructionForLivePreview(bool a2, CDrawMesh2DInstruction** out)` — 0x7FF72FD9030
Builds a second mesh instruction for the live-preview path. Output goes to `*out`.
1. `mesh = CResource::Create(13, channel, &meshList)` (error 0x9C).
2. Find the **highest-index** image with a texture (`img->m_pSource->m_pTexture != NULL`), scanning from `count-1` down to 0. If none: return S_OK and leave `*out` untouched.
3. `last = 22` by default; `last = 26` when `a2` is true **and** `CDesktopManager::s_pDesktopManagerInstance + 0x12` (a byte) is non-zero.
4. `CResource::BeginCommand(meshList, {129, h, 0}, 12, 4*(last-12))`. Payload size is 40 bytes for `last = 22` (images 13..22) or 56 bytes for `last = 26` (images 13..26). Error 0xAE.
5. For every image with index `i` in `13..last` (inclusive, no NULL check): `AppendCommandData(meshList, &img->m_pMeshRes->handle, 4)` (`img+0x70`; error 0xB3). **No check that `+0x70` or the texture exists** for these images; the caller must have validated them.
6. `EndCommand(meshList)` (error 0xB6).
7. `CDrawMesh2DInstruction::Create(meshList, texture, out)` (error 0xB8). Returns the HRESULT. The caller (`CTopLevelWindow::CloneVisualTreeForLivePreview`) adds the instruction to the clone with `CVisual::AddInstruction`.

### `virtual HRESULT CTopLevelMesh2DVisual::CloneVisualTree(CVisual** pp)` — 0x7FF72FBEA68 (vt[15])
- If `m_fCloneAsCanvas` (+0x108) is non-zero: `CCanvas::CloneVisualTree(this, pp)` (error 0x7F). This clones the children and creates a plain `CCanvas`, and does not touch the images' composition resources.
- Otherwise: `CMesh2DVisual::CloneVisualTree(this, pp)` (error 0x83), which also calls `CMeshImage::ReleaseCompositionResources` on every image.

### `CTopLevelMesh2DVisual::CTopLevelMesh2DVisual()` — 0x7FF72FB12E8 (ctor)
`CMesh2DVisual::CMesh2DVisual(this)`; `vptr = CTopLevelMesh2DVisual::vftable`. Nothing else is initialised; `+0x108` relies on the zeroed allocation.

### `virtual CTopLevelMesh2DVisual::~CTopLevelMesh2DVisual()` — 0x7FF72FBB4C0
`vptr = vftable`; `CMesh2DVisual::~CMesh2DVisual(this)`.

## Constants, strings, registry values, messages
- Excluded mesh-image index range: **13..22** (0xD..0x16). Live-preview range end: **22** (default) or **26** (`a2` and the desktop byte at `+0x12`).
- Opcode 129 (0x81) begin mesh-handle list; MIL resource type 13 (mesh list).
- `CDesktopManager` byte at `+0x12`: `m_fDropShadow` (`SPI_GETDROPSHADOW`, see open question 2).
- Error line arguments (`MilInstrumentationCheckHR`) as cited.

## Relationships
- Derived from `CMesh2DVisual`. Created in `CTopLevelWindow::Initialize(channel, bool)` (`CTopLevelWindow.c:4240`, factory at `CTopLevelWindow.c:4240-4244`).
- Referenced by `CTopLevelWindow` through its qword index 31 (`+0xF8`): the reads at `CTopLevelWindow.c:6981`, `:7000`, `:7014-7015` all use `*((_QWORD*)this + 31)`.
- `GetInstructionForLivePreview` is called only from `CTopLevelWindow::CloneVisualTreeForLivePreview(bool a2, bool a3, CTopLevelWindow** out)` (`CTopLevelWindow.c:7014`, function at `0x7FF72FC1948`). Its `a2` argument is `(CTopLevelWindow+0x268 dword & 0x20) == 0`. That function sets `m_fCloneAsCanvas` around the clone.
- `CloneVisualTreeForLivePreview` has callers in `CLivePreview.c:350, 376, 1853, 1872` (live-preview clones) and `CTopLevelWindow.c:6693` (window restore-rect path).
- `CMesh2DVisual` owns the mesh images and handles their lifetime.

## Re-implementation notes
- The index split (13..22 excluded from the normal draw, used by the live-preview mesh) is the key behaviour. Keep both loops consistent with it.
- The flag at +0x108 is set and cleared around one call; a re-implementation can pass it as a parameter, but the clone must behave the same way (plain canvas clone while the flag is set).
- `GetInstructionForLivePreview` reads `img->m_pMeshRes` without checks for indices 13..last; preserve that or validate upstream.
- `GetInstructionForLivePreview` leaves `*out` untouched when no texture is found; callers must initialise it to NULL.

## Open questions
None open.

Resolved:
1. ~~`+0x108` writers~~ confirmed: the asm has exactly two stores, both in `CTopLevelWindow::CloneVisualTreeForLivePreview` (0x7FF72FC19FA `= 1`, 0x7FF72FC1A31 `= 0`), around the virtual `CloneVisualTree` call (vtable +0x78). The only reader is at 0x7FF72FBEA6E in this class. Name: `m_fCloningForLivePreview`. **Latent original bug:** the reset to 0, together with clearing `TLW+0xE0 bit 0x10`, happens only on the success path. If the clone fails, both flags stay set and later ordinary clones of this mesh behave like live-preview clones. A re-implementation should reset them unconditionally.
2. ~~CDesktopManager `+0x12`~~ resolved: `m_fDropShadow` (`SPI_GETDROPSHADOW`). With drop shadows the live-preview mesh uses images up to 26 (the shadow parts 23..26 exist only then); without them it stops at 22.
3. ~~What images 13..22/26 are~~ resolved from `CTopLevelWindow`'s part list (`NCAreaPart` in `src/CTopLevelWindow.h`, laid out by `UpdatePinnedParts`): 13 and 14 are the caption highlight without the frame-shape clip, 15..22 a second frame grid built from the theme's border parts (`DWMWindow` parts 60..63, 64..67 for tool windows, instead of the glass-frame parts 56/33/41/1 of 5..12), and 23..26 the drop shadow. The normal draw shows 0..12 plus the shadow; the live-preview mesh is what Aero Peek draws for the windows it turns into glass sheets (the mesh-only clone B of `CLivePreview`), i.e. the window's outline without its glass. The parts are still laid out and validated in the normal draw, so the peek clone can reuse their mesh resources.
4. ~~`a3` and `+0x268` bit 0x20~~ resolved: `CTopLevelWindow+0x268` is the TLW's own style word, and bit 0x20 is `CTLW_STYLE_MAXIMIZED`, so `GetInstructionForLivePreview`'s `a2` is "not maximized": a maximized window's sheet has no shadow parts. `CloneVisualTreeForLivePreview(bool a2, bool a3, …)` takes `a2 = fMeshOnly` (clone B, the glass sheet built here) and `a3 = fWithGlass` (clone A, the full window, gets a glass instruction with fresh colorization resources when its blur canvas has one); `CLivePreview` passes `(true, false)` for clone B and `(false, true)` for clone A. See `CTopLevelWindow.md`.

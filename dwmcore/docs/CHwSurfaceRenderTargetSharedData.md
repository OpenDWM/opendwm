# CHwSurfaceRenderTargetSharedData

**Base:** none · **Implements:** none · **Size:** not recovered as a whole; the object is **embedded in the device object** at `CD3DDeviceLevel1 + 0x18` (every render target reads it as `device + 24`), and its own members reach at least `this + 0xF78` (device back-pointer, `this[495]`). Constructor `0x7FF4E1049C0`, destructor `0x7FF4E117BA0`.
**Source:** export/classes/CHwSurfaceRenderTargetSharedData.c (19 functions). Summary depth: the members, the initialisation order and the getters are described; the shader-pipeline derivation (`DerivePipelineShader`, 164 lines) and the state-object tables (`InitStateObjects`, 93 lines; `InitCommonShaders`, 188 lines) are open questions.

## Purpose
The **per-device resource cache of the HW surface layer**: everything a render target draws with, shared by all render targets on one `CD3DDeviceLevel1`. It holds:
- the **brush pool** (`CHwBrushPool`, +0x08) and a brush cache (`GetCachedBrush`), which turn a `CMILBrush` into a `CHwBrush` for the current context (`DeriveHWBrush`);
- the **solid-colour texture source pool** (`CHwSolidColorTextureSourcePool`, +0xF38);
- the **destination texture pool** (`CHwDestinationTexturePool`, +0x20), which supplies the temporary textures used by layers and by blur (`GetHwDestinationTexture` with `CHwDestinationTexture::SetContents`);
- the **shader cache** (`CHwShaderCache`, created on demand) and the **precompiled shaders** (vertex and pixel shaders loaded from the built-in blobs by id: `LoadVertexShaderFromPrecompiledEntry`, `LoadPixelShaderFromPrecompiledEntry`, `CD3DDeviceLevel1::CreateVertexShader/CreatePixelShader`);
- the **Gaussian blur shader** (`CHwBlurShader`, `GetHwGaussianBlurShader`) and the **diffuse shader** (`CHwDiffuseShader`, `DeriveHWShader` for 3D meshes);
- the **colour component source** (`CHwColorComponentSource`) and colour-transform sources (`GetHwColorTransform`);
- the **scratch draw bitmap brush** (`GetScratchDrawBitmapBrushNoAddRef`, a `CMILBrushBitmap` reused by `DrawBitmap`/`DrawMesh2D`);
- the **state objects** (blend, rasteriser, depth, input layouts) built by `InitStateObjects`;
- the per-primitive resource usage counters (`ResetPerPrimitiveResourceUsage`, called at each `EnsureState`).

Threading: used only inside the device's `Enter`/`Leave` section.

## Field layout (offsets from the shared-data object; the object is at device+0x18)
| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | `DWORD` | m_realizationCacheIndex | returned by `GetRealizationCacheIndex` (device+0x18), i.e. the device index for realisation caches `(guess name)` |
| +0x08 | `CHwBrushPool` (embedded) | m_brushPool | `CHwBrushPool::Init(this+8, device)` (error line 180) |
| +0x20 | `CHwDestinationTexturePool *` | m_destTexturePool | `CHwDestinationTexturePool::Create(device, &...)` (line 185) |
| +0x28 .. | `CHwBrushPool` / cache pointers | | cache pointers for shader and brush caches (created on demand) `(guess)` |
| +0x0A88 | `ID3D10BlendState *[3]` | m_rgpOpenDwmBlendStates | OpenDWM's, in bytes the original does not use: `BlendModeType` 10-12 (DirectComposition's destination invert and min blend, 10240's `g_rgBlendModes` 21 and 22; the layer's restore without alpha, `CHwSurfaceRenderTarget::EndLayerInternal`); +0xAA0 stays unused |
| +0x0AA8 | `ID3D10BlendState *[10]` | m_rgpBlendStates | `g_pBlendModes` |
| +0x0F38 | `CHwSolidColorTextureSourcePool` (embedded) | m_solidColorPool | `Init` (line 182) |
| +0x0F78 | `CD3DDeviceLevel1 *` | m_pDevice | `this[495]`, set by `InitSharedData` |

The constructor (`0x7FF4E1049C0`) builds the embedded pools (`CHwBrushPool::CHwBrushPool`, `CHwSolidColorTextureSourcePool::CHwSolidColorTextureSourcePool`) and a `CShape` for the clip work; the destructor releases them in reverse (`CHwBrushPool::~`, `CHwDestinationTexturePool::Release`, `CHwSolidColorTextureSourcePool::~`, `CMILResourceIndex::~`).

## Methods

### 0x7FF4E103834 `InitSharedData(CD3DDeviceLevel1 *dev)` (58 lines)
Initialisation order (each failure stack-captures the listed line):
1. `m_pDevice = dev`.
2. `CHwBrushPool::Init(this+8, dev)` (180).
3. `CHwSolidColorTextureSourcePool::Init(this+0xF38, dev)` (182).
4. `CHwDestinationTexturePool::Create(dev, &m_destTexturePool)` (185).
5. `InitColorComponentSource()` (187): `CHwColorComponentSource::Create`.
6. `InitStateObjects()` (189): input layouts, rasteriser/blend/depth states for 2D and 3D.
7. `InitCommonShaders()` (191): loads the precompiled vertex and pixel shaders the common paths use (188 lines in total).

### 0x7FF4E0BB4BC `ResetPerPrimitiveResourceUsage()`
Clears the per-primitive usage counters of the pools (called by `CHwSurfaceRenderTarget::EnsureState` before each primitive).

### 0x7FF4E0BB4CC `GetHwShaderCache(CHwShaderCache **out)` (27 lines)
Creates the shader cache on first use (`CHwShaderCache::Create`) and returns it.

### 0x7FF4E0BB510 `GetCachedBrush(CMILBrush *, CHwBrushContext const &, CHwBrush **out)` (55 lines)
Looks up a previously derived `CHwBrush` for the same `CMILBrush` and context (cache keyed by the brush and the context's transform/colour), else returns NULL.

### 0x7FF4E0BF6D4 `DeriveHWBrush(CMILBrush *, CHwBrushContext const &, CHwBrush **out)` (23 lines)
`GetCachedBrush` first; on a miss `CHwBrushPool::GetHwBrush(brush, context)` creates the brush (recursion through `DeriveHWBrush` for nested brushes).

### 0x7FF4E0C8648 `GetHwDestinationTexture(CHwSurfaceRenderTarget *rt, RECT const &rect, RECT const *points, UINT, UINT, UINT, UINT, bool, CHwDestinationTexture **out)` (51 lines)
Returns a destination texture covering `rect` from the pool (`CHwDestinationTexturePool::GetHwDestinationTexture`); when the rectangle contents must be copied from the target, `CHwDestinationTexture::SetContents` copies them (`PopulateDestinationTexture`).

### 0x7FF4E0C9868 `GetHwGaussianBlurShader(CHwBlurShader **out)` (28 lines)
Creates the Gaussian blur shader on first use (`CHwBlurShader::Create`) and returns it.

### 0x7FF4E0D4184 `GetColorComponentSource(CHwColorComponentSource **out)` (13 lines)
Returns the shared colour component source (created by `InitColorComponentSource`).

### 0x7FF4E0D419C `GetScratchDrawBitmapBrushNoAddRef(CMILBrushBitmap **out)` (19 lines)
Returns the scratch bitmap brush used by `DrawBitmap` and `DrawMesh2D` (created on first use with `CMILBrushBitmap::Create`), without AddRef.

### 0x7FF4E0EB5F0 `DeriveHWShader(CBrushRealizer *, CHwBrushContext const &, CHwShader **out)` (58 lines)
For a 3D mesh brush: `DeriveHWBrush` then wraps it in a `CHwDiffuseShader` (`CHwDiffuseShader::Create`).

### 0x7FF4E0FA9F0 `LoadVertexShaderFromPrecompiledEntry(ULONG id, ID3D10VertexShader **out)` and 0x7FF4E0FAA70 `LoadPixelShaderFromPrecompiledEntry(ULONG id, ID3D10PixelShader **out)` (36 lines each)
Find the built-in shader blob by `id` and create it on the device (`CD3DDeviceLevel1::CreateVertexShader` / `CreatePixelShader`). The ids are the shader numbers used by `CHwPipelineShader` / `CHwShaderPipeline` (see the device-layer docs).

### 0x7FF4E0FADE8 `DerivePipelineShader(HwPipelineItem const *, UINT, VertexType::Enum, CHwPipelineShader **out)` (164 lines)
Builds a shader pipeline for a sequence of pipeline items: picks the precompiled vertex and pixel shader pair for the item types (through the two loaders above) and creates a `CHwPipelineShader`. Not analysed in full.

### 0x7FF4E1038E0 `InitCommonShaders()` (188 lines) and 0x7FF4E104280 `InitStateObjects()` (93 lines)
Load the common shader pairs and create the input-layout and rasteriser/blend/depth state objects used by `CHwRenderStateManager`. See open questions.

### 0x7FF4E15787C `GetHwColorTransform(MilColorTransform const &, CHwColorTransformColorSource **out)` (28 lines)
Creates a colour-transform colour source (`CHwColorTransformColorSource::Create`, `SetContext`) for a colour transform.

### 0x7FF4E104B28 `InitColorComponentSource()` (14 lines)
`CHwColorComponentSource::Create` once.

### 0x7FF4E117BA0 `~CHwSurfaceRenderTargetSharedData()` (106 lines)
Destroys the pools, the resource index (`CMILResourceIndex::~`) and the caches, releasing the device resources.

## Constants
| Value | Meaning |
|---|---|
| 0x18 (24) | offset of the object in the device (`device + 24`) |
| 0xF78 (3960) | device back-pointer inside the object (`this[495]`) |
| 0xF38 (3896) | offset of the solid-colour texture source pool |
| 180, 182, 185, 187, 189, 191 | `InitSharedData` stack-capture lines |
| 1 | per-primitive reset of usage counters |

## Relationships
- Embedded in: `CD3DDeviceLevel1` (device layer, other group; the device object's +0x18). Used by every `CHwSurfaceRenderTarget` (`*(rt+1376)+24`).
- Owns: `CHwBrushPool`, `CHwSolidColorTextureSourcePool`, `CHwDestinationTexturePool`, `CHwShaderCache`, `CHwBlurShader`, `CHwDiffuseShader`, `CHwColorComponentSource`, scratch `CMILBrushBitmap`, shader objects.
- Used by: `CHwSurfaceRenderTarget` (FillPathWithBrush, DrawMesh2D, DrawMesh3D, DrawBitmap, BlurShapes, BeginLayerInternal, EndLayerInternal, ColorKey), `CHwDisplayRenderTarget::GetBitmapSharedHandleInternal` (via the device), `CHwBitmapColorSource` (device pools).

## Open questions
1. `InitStateObjects` (0x7FF4E104280, 93 lines) and `InitCommonShaders` (0x7FF4E1038E0, 188 lines): the state object descriptions (blend, rasteriser, depth) and the shader id list are needed for the re-implementation; read both.
2. `DerivePipelineShader` (0x7FF4E0FADE8, 164 lines): the mapping from pipeline items to shader ids.
3. The exact member names between +0x28 and +0xF38 (cache pointers, counters): read the constructor (0x7FF4E1049C0) and the destructor (0x7FF4E117BA0).
4. `GetCachedBrush` cache key: read 0x7FF4E0BB510.

## Re-implementation (layer 7a)
`src/CHwSurfaceRenderTargetSharedData.h/.cpp` · tests: Device_WarpInit.

The field comments and `static_assert`s in `src/CHwSurfaceRenderTargetSharedData.h` are verified against the binary (the differential tests run the original's functions on our objects); where the sections above disagree with them, the code is right.

- **Partly done in layer 7a**: the layout to 0xF80, the constructor and destructor, `InitSharedData`, `InitStateObjects` (the tables `g_pSamplerModes`, `g_pBlendModes`, `g_pRasterizerModes`, `g_rgVertexTypeInputLayouts` are generated by `tools/gen_state_tables.py` into `src/StateTables.inc`; BUG FIX: the original's SourceAdd blend state, `BlendModeType::CopyAdd` (ONE, ONE), has blending off, which draws SourceAdd as a copy: ours turns it on when it creates the state. No Windows 7 sender sets a compositing mode; D4's blur added with it, nothing does since D7d), `InitCommonShaders` and the `Load*Shader` functions. The pipeline caches, the brush pools and `DerivePipelineShader` are layer 7b (`STUB (layer 7b)` in the source).

## Re-implementation (layer 7b)
`src/CHwSurfaceRenderTargetSharedData.h/.cpp` · tests: Diff_DerivePipelineShader, Pipeline_*, Blur_* (brushes, blur, destination textures).

- Done: `GetHwShaderCache`, `DerivePipelineShader` (the last matching row wins; rows exist for 2, 3 and 4 items; 1 item or no row is `E_FAIL` at line 628, more than 4 at 563), `GetHwColorTransform`, `GetColorComponentSource`, `GetCachedBrush` (a linear-gradient brush's cached HW brush under the device index, dropped from the brush when it refuses the new brush and context), `DeriveHWBrush`, `DeriveHWShader` (resets the solid-colour pool's usage at +0xF60, takes the realizer's brush and effects; the HW brush's reference goes to the diffuse shader and leaks if the shader cannot be made), `GetHwDestinationTexture` (passes 1 for its unused argument), `GetHwGaussianBlurShader`, `GetScratchDrawBitmapBrushNoAddRef` and the full destructor (+0xA78 and +0xF68 are released there but never set).
- The device offsets in the pseudocode are this class's plus 0x18 (the device's `CMILPoolResource` comes first): device +0x48 is vertex shader 0, +0x1D0 pixel shader 3, +0x1E0 pixel shader 5, +0xB30 sampler 4, +0xB70/+0xB80 input layouts 0 and 2.

The field comments and `static_assert`s in the header are verified against the binary; where the sections above disagree with them, the code is right.

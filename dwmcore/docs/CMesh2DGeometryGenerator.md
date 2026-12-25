# CMesh2DGeometryGenerator

**Base:** none (vptr at +0x00) · **Implements:** an HW geometry-generator interface (vt[0] GetPerVertexDataType, vt[1] SendGeometry, vt[2] SendGeometryModifiers, vt[3] scalar deleting destructor) · **Size:** 0x20 bytes (guess from the four stored fields)
**Source:** export/classes/CMesh2DGeometryGenerator.c (5 functions)

## Purpose
Feeds a CMilGeometry2DDuce (a 2D mesh: indexed triangles with per-vertex data) to the hardware pipeline. Created when a
mesh visual is drawn through the device path (`CDrawingContext::DrawMesh2D`, 0x7FF4E0D3C94); the pipeline builder asks
it for the vertex format, then streams the vertices and indices to a sink and the transform to the same sink, and
finally adds the blend-colour modifier of the surface.

## Field layout
| Offset | Type | Name | Notes |
|--------|------|------|-------|
| +0x00 | void* | vptr | `CMesh2DGeometryGenerator::vftable` @ 0x7FF4E17E2B8 |
| +0x08 | CD3DDeviceLevel1* | m_device | the device (its +0x18 is the render target shared data used by SendGeometryModifiers) |
| +0x10 | CMilGeometry2DDuce* | m_mesh | the mesh; GetMeshData reads its vertices and indices |
| +0x18 | const MILMatrix3x2* | m_transform | the mesh transform, passed to the sink after the geometry |

## Vtable
| Slot | Offset | Address | Method |
|------|--------|---------|--------|
| 0 | +0x00 | 0x7FF4E0D4004 | `GetPerVertexDataType(uint &type)` |
| 1 | +0x08 | 0x7FF4E0D4A94 | `SendGeometry(IGeometrySink *)` |
| 2 | +0x10 | 0x7FF4E0D4BD4 | `SendGeometryModifiers(CHwPipelineBuilder *)` |
| 3 | +0x18 | 0x7FF4E15FC18 | scalar deleting destructor |

## Methods
### 0x7FF4E0D4A74 CMesh2DGeometryGenerator(CD3DDeviceLevel1 *dev, CMilGeometry2DDuce *mesh, const MILMatrix3x2 *xf)
Stores the three pointers (no AddRef in the ctor).

### 0x7FF4E0D4004 GetPerVertexDataType(uint &type)
`type = 267` (0x10B): the per-vertex data type id of the mesh vertex format (MilVertexXYZDUV2 family).

### 0x7FF4E0D4A94 SendGeometry(IGeometrySink *sink)
1. `mesh->GetMeshData(&verts, &vertCount, &indices, &indexCount)` (CMilGeometry2DDuce::GetMeshData); failure line 88 (0x58).
2. `sink->vt[0](vertCount, verts, stride=32, vertexFormat=779 (0x30B), indexCount, indices)`: the vertex stride is 32 bytes (MilVertexXYZDUV2) and the format id 779; failure line 102 (0x66).
3. `sink->vt[1](m_transform)`: hands over the transform (the vtable slot +8 of the sink).
Returns HRESULT.

### 0x7FF4E0D4BD4 SendGeometryModifiers(CHwPipelineBuilder *b)
Gets the surface's colour component source from the device's shared render-target data (`CHwSurfaceRenderTargetSharedData::GetColorComponentSource` at device+0x18), applies `b->Mul_BlendColors(source)` (failure line 131 = 0x83), releases the source.

### 0x7FF4E15FC4C ~CMesh2DGeometryGenerator()
Trivial; the deleting dtor frees the object.

## Constants
- Vertex stride 32, format id 779 (0x30B), per-vertex type 267 (0x10B).
- Failure lines: 88, 102 (SendGeometry), 131 (SendGeometryModifiers).

## Relationships
- Created by CDrawingContext::DrawMesh2D (0x7FF4E0D3C94; group 4) for mesh visuals; consumed by the HW pipeline builder (group 6, CHwPipelineBuilder and CHwTVertexBuffer) through the IGeometrySink.
- Reads CMilGeometry2DDuce (group 3).

## Open questions
1. The vertex format id 779 and type 267 must be matched with the pipeline's vertex declaration (group 6). The sink's vt[0]/vt[1] slot names are inferred. Address 0x7FF4E0D4A94.

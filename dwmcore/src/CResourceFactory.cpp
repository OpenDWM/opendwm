// docs/CResourceFactory.md

#include "CResourceFactory.h"
#include "CMilSlaveResource.h"
#include "Instrumentation.h"
#include "CMilScene3DDuce.h"
#include "CMilMatrixCameraDuce.h"
#include "CMilModel3DGroupDuce.h"
#include "CMilAmbientLightDuce.h"
#include "CMilGeometryModel3DDuce.h"
#include "CMilMeshGeometry3DDuce.h"
#include "CMilMeshGeometry2DDuce.h"
#include "CMilGeometry2DGroupDuce.h"
#include "CMilMatrixTransform3DDuce.h"
#include "CMilTranslateTransform3DDuce.h"
#include "CMilScaleTransform3DDuce.h"
#include "CMilRotateTransformDuce.h"
#include "CMilSkewTransformDuce.h"
#include "CMilComponentTransform3DDuce.h"
#include "CMilGeometryGroupDuce.h"
#include "CMilPrimitiveColorDuce.h"
#include "CMilPrimitiveDuce.h"
#include "CMilRotateTransform3DDuce.h"
#include "CMilTransform3DGroupDuce.h"
#include "CMilEffectGroupDuce.h"
#include "CMilEffectTemplateDuce.h"
#include "CMilFilterEffectDuce.h"
#include "CMilPrimitiveGroupDuce.h"
#include "CMilCompositionSurfaceBitmapDuce.h"
#include "CMilHwndBitmapDuce.h"
#include "CMilSharedSectionDuce.h"
#include "CMilAnimationDuce.h"
#include "CMilAnimationTriggerDuce.h"
#include "CMilPropertyBagDuce.h"
#include "CMilScalarDuce.h"
#include "CMilExpressionDuce.h"
#include "CMilKeyframeAnimationDuce.h"
#include "CMilNaturalAnimationDuce.h"
#include "CMilConditionalExpressionDuce.h"
#include "CMilInteractionTrackerDuce.h"
#include "CMilManipulationTransformDuce.h"
#include "CMilVisualReferenceControllerDuce.h"
#include "CMilComponentTransform2DDuce.h"
#include "CMilCompositionGradientDuce.h"
#include "CMilNode.h"
#include "CMilNodeGeometryDuce.h"
#include "CMilVisualSurfaceDuce.h"
#include "CMilProxyGeometryDuce.h"
#include "CMilRegionGeometryDuce.h"
#include "CMilInteractionDuce.h"
#include "CMilHoverPointerSourceDuce.h"
#include "CMilInteractionSourceDuce.h"
#include "CMilCompositionBrushDuce.h"
#include "CMilSlaveGlyphCache.h"
#include "CMilVisual.h"
#include "CWindowNode.h"
#include "CGlyphRunResource.h"
#include "CMilSlaveRenderData.h"
#include "CSlaveHWndRenderTarget.h"
#include "CWindowRenderTarget.h"
#include "TMilSlaveValue.h"
#include "CSlaveOffScreenRenderTarget.h"
#include "CMilCachedVisualImageDuce.h"
#include "CMilTransformGroupDuce.h"
#include "CMilTranslateTransformDuce.h"
#include "CMilScaleTransformDuce.h"
#include "CMilMatrixTransformDuce.h"
#include "CMilRectangleGeometryDuce.h"
#include "CMilCombinedGeometryDuce.h"
#include "CMilPathGeometryDuce.h"
#include "CMilSolidColorBrushDuce.h"
#include "CMilLinearGradientBrushDuce.h"
#include "CMilImageBrushDuce.h"
#include "CMilVisualGroupDuce.h"
#include "CMilSlaveBitmap.h"
#include "CFlipChain.h"
#include "CMilGdiSpriteBitmap.h"
#include "CDxFlipModelSurface.h"
#include "ProjectedShadow.h"

// 0x7FF4E0DC37C CResourceFactory::Create
// The class of each creatable type (CResourceFactory.md). Most are allocated zeroed (AllocClear); render data, the
// value resources, visual groups and bitmaps are not (Alloc). *ppResource gets the creation reference.
HRESULT CResourceFactory::Create(CComposition *pComposition, CMilSlaveHandleTable *pTable, MIL_RESOURCE_TYPE type,
                                 CMilSlaveResource **ppResource)
{
    CMilSlaveResource *pResource = nullptr;
    CComposition *c = pComposition;

    switch (type)
    {
    case TYPE_SCENE3D:                  pResource = HeapNewClear<CMilScene3DDuce>(c); break;
    case TYPE_MATRIXCAMERA:             pResource = HeapNewClear<CMilMatrixCameraDuce>(c); break;
    case TYPE_MODEL3DGROUP:             pResource = HeapNewClear<CMilModel3DGroupDuce>(c); break;
    case TYPE_AMBIENTLIGHT:             pResource = HeapNewClear<CMilAmbientLightDuce>(c); break;
    case TYPE_GEOMETRYMODEL3D:          pResource = HeapNewClear<CMilGeometryModel3DDuce>(c); break;
    case TYPE_MESHGEOMETRY3D:           pResource = HeapNewClear<CMilMeshGeometry3DDuce>(c); break;
    case TYPE_MESHGEOMETRY2D:           pResource = HeapNewClear<CMilMeshGeometry2DDuce>(c); break;
    case TYPE_GEOMETRY2DGROUP:          pResource = HeapNewClear<CMilGeometry2DGroupDuce>(c, pTable); break;
    case TYPE_MATRIXTRANSFORM3D:        pResource = HeapNewClear<CMilMatrixTransform3DDuce>(c); break;
    case TYPE_GLYPHCACHE:               pResource = HeapNewClear<CMilSlaveGlyphCache>(c); break;
    case TYPE_VISUAL:                   pResource = HeapNewClear<CMilVisual>(c); break;
    case TYPE_WINDOWNODE:               pResource = HeapNewClear<CWindowNode>(c); break;
    case TYPE_GLYPHRUN:                 pResource = HeapNewClear<CGlyphRunResource>(c); break;
    case TYPE_RENDERDATA:               pResource = HeapNew<CMilSlaveRenderData>(c); break;
    case TYPE_HWNDRENDERTARGET:
    case TYPE_DESKTOPRENDERTARGET:      pResource = HeapNewClear<CSlaveHWndRenderTarget>(c); break;
    case TYPE_WINDOWRENDERTARGET:
    case TYPE_WINDOWRENDERTARGET_1B:    pResource = HeapNewClear<CWindowRenderTarget>(c); break;
    case TYPE_DOUBLERESOURCE:           pResource = HeapNew<CMilSlaveDouble>(c); break;
    case TYPE_COLORRESOURCE:            pResource = HeapNew<CMilSlaveColor>(c); break;
    case TYPE_POINTRESOURCE:            pResource = HeapNew<CMilSlavePoint>(c); break;
    case TYPE_RECTRESOURCE:             pResource = HeapNew<CMilSlaveRect>(c); break;
    case TYPE_SIZERESOURCE:             pResource = HeapNew<CMilSlaveSize>(c); break;
    case TYPE_MATRIXRESOURCE:           pResource = HeapNew<CMilSlaveMatrix>(c); break;
    case TYPE_COLORTRANSFORMRESOURCE:   pResource = HeapNew<CMilSlaveColorTransform>(c); break;
    case TYPE_OFFSCREENRENDERTARGET:    pResource = HeapNewClear<CSlaveOffScreenRenderTarget>(c); break;
    case TYPE_CACHEDVISUALIMAGE:        pResource = HeapNewClear<CMilCachedVisualImageDuce>(c); break;
    case TYPE_TRANSFORMGROUP:           pResource = HeapNewClear<CMilTransformGroupDuce>(c, pTable); break;
    case TYPE_TRANSLATETRANSFORM:       pResource = HeapNewClear<CMilTranslateTransformDuce>(c); break;
    case TYPE_SCALETRANSFORM:           pResource = HeapNewClear<CMilScaleTransformDuce>(c); break;
    case TYPE_MATRIXTRANSFORM:          pResource = HeapNewClear<CMilMatrixTransformDuce>(c); break;
    case TYPE_RECTANGLEGEOMETRY:        pResource = HeapNewClear<CMilRectangleGeometryDuce>(c); break;
    case TYPE_COMBINEDGEOMETRY:         pResource = HeapNewClear<CMilCombinedGeometryDuce>(c, pTable); break;
    case TYPE_PATHGEOMETRY:             pResource = HeapNewClear<CMilPathGeometryDuce>(c); break;
    case TYPE_SOLIDCOLORBRUSH:          pResource = HeapNewClear<CMilSolidColorBrushDuce>(c); break;
    case TYPE_LINEARGRADIENTBRUSH:      pResource = HeapNewClear<CMilLinearGradientBrushDuce>(c); break;
    case TYPE_IMAGEBRUSH:               pResource = HeapNewClear<CMilImageBrushDuce>(c); break;
    case TYPE_VISUALGROUP:              pResource = HeapNew<CMilVisualGroupDuce>(c); break;
    case TYPE_BITMAPSOURCE:             pResource = HeapNew<CMilSlaveBitmap>(c); break;
    case TYPE_FLIPCHAIN:                pResource = HeapNewClear<CFlipChain>(c); break;
    case TYPE_GDISPRITEBITMAP:          pResource = HeapNewClear<CMilGdiSpriteBitmap>(c); break;
    case TYPE_DXFLIPMODELSURFACE:       pResource = HeapNewClear<CDxFlipModelSurface>(c); break;
    // PORT10: OpenDWM's own types (milcore.h), with 10240's defaults.
    case TYPE_TRANSLATETRANSFORM3D:     pResource = HeapNewClear<CMilTranslateTransform3DDuce>(c); break;
    case TYPE_ROTATETRANSFORM3D:        pResource = HeapNewClear<CMilRotateTransform3DDuce>(c); break;
    case TYPE_SCALETRANSFORM3D:         pResource = HeapNewClear<CMilScaleTransform3DDuce>(c); break;
    case TYPE_ROTATETRANSFORM:          pResource = HeapNewClear<CMilRotateTransformDuce>(c); break;
    case TYPE_SKEWTRANSFORM:            pResource = HeapNewClear<CMilSkewTransformDuce>(c); break;
    case TYPE_COMPONENTTRANSFORM3D:     pResource = HeapNewClear<CMilComponentTransform3DDuce>(c); break;
    case TYPE_GEOMETRYGROUP:            pResource = HeapNewClear<CMilGeometryGroupDuce>(c, pTable); break;
    case TYPE_PROXYGEOMETRY:            pResource = HeapNewClear<CMilProxyGeometryDuce>(c, pTable); break;
    case TYPE_PRIMITIVECOLOR:           pResource = HeapNewClear<CMilPrimitiveColorDuce>(c); break;
    case TYPE_PRIMITIVE:                pResource = HeapNewClear<CMilPrimitiveDuce>(c); break;
    case TYPE_TRANSFORM3DGROUP:         pResource = HeapNewClear<CMilTransform3DGroupDuce>(c); break;
    case TYPE_EFFECTGROUP:              pResource = HeapNewClear<CMilEffectGroupDuce>(c); break;
    case TYPE_SHAREDSECTION:            pResource = HeapNewClear<CMilSharedSectionDuce>(c); break;
    case TYPE_PRIMITIVEGROUP:           pResource = HeapNewClear<CMilPrimitiveGroupDuce>(c); break;
    case TYPE_COMPOSITIONSURFACEBITMAP: pResource = HeapNewClear<CMilCompositionSurfaceBitmapDuce>(c); break;
    case TYPE_HWNDBITMAP:               pResource = HeapNewClear<CMilHwndBitmapDuce>(c); break;
    case TYPE_ANIMATION:                pResource = HeapNewClear<CMilAnimationDuce>(c); break;
    case TYPE_SCALAR:                   pResource = HeapNewClear<CMilScalarDuce>(c); break;
    case TYPE_ANIMATIONTRIGGER:         pResource = HeapNewClear<CMilAnimationTriggerDuce>(c); break;
    case TYPE_PROPERTYBAG:              pResource = HeapNewClear<CMilPropertyBagDuce>(c); break;
    case TYPE_EXPRESSION:               pResource = HeapNewClear<CMilExpressionDuce>(c); break;
    case TYPE_KEYFRAMEANIMATION:        pResource = HeapNewClear<CMilKeyframeAnimationDuce>(c); break;
    case TYPE_MANIPULATIONTRANSFORM:    pResource = HeapNewClear<CMilManipulationTransformDuce>(c); break;
    case TYPE_VISUALREFERENCECONTROLLER: pResource = HeapNewClear<CMilVisualReferenceControllerDuce>(c); break;
    case TYPE_COMPONENTTRANSFORM2D:     pResource = HeapNewClear<CMilComponentTransform2DDuce>(c); break;
    case TYPE_COLORBRUSH:               pResource = HeapNewClear<CMilColorBrushDuce>(c); break;
    case TYPE_SURFACEBRUSH:             pResource = HeapNewClear<CMilSurfaceBrushDuce>(c); break;
    case TYPE_NINEGRIDBRUSH:            pResource = HeapNewClear<CMilNineGridBrushDuce>(c); break;
    case TYPE_MASKBRUSH:                pResource = HeapNewClear<CMilMaskBrushDuce>(c); break;
    case TYPE_BACKDROPBRUSH:            pResource = HeapNewClear<CMilBackdropBrushDuce>(c); break;
    case TYPE_WINDOWBACKDROPBRUSH:      pResource = HeapNewClear<CMilWindowBackdropBrushDuce>(c); break;
    case TYPE_EFFECTBRUSH:              pResource = HeapNewClear<CMilEffectBrushDuce>(c); break;
    case TYPE_EFFECTTEMPLATE:           pResource = HeapNewClear<CMilEffectTemplateDuce>(c); break;
    case TYPE_NATURALANIMATION:         pResource = HeapNewClear<CMilNaturalAnimationDuce>(c); break;
    case TYPE_CONDITIONALEXPRESSION:    pResource = HeapNewClear<CMilConditionalExpressionDuce>(c); break;
    case TYPE_INTERACTIONTRACKER:       pResource = HeapNewClear<CMilInteractionTrackerDuce>(c); break;
    case TYPE_INTERACTION:              pResource = HeapNewClear<CMilInteractionDuce>(c); break;
    case TYPE_INTERACTIONSOURCE:        pResource = HeapNewClear<CMilInteractionSourceDuce>(c); break;
    case TYPE_HOVERPOINTERSOURCE:       pResource = HeapNewClear<CMilHoverPointerSourceDuce>(c); break;
    case TYPE_REGIONGEOMETRY:           pResource = HeapNewClear<CMilRegionGeometryDuce>(c); break;
    case TYPE_GRADIENTSTOP:
    case TYPE_SPRITESHAPE:
    case TYPE_CONTAINERSHAPE:
    case TYPE_VIEWBOX:
    case TYPE_DROPSHADOW:
    case TYPE_SHADOWCASTER:
    case TYPE_SHADOWRECEIVER:
    case TYPE_COMPOSITIONAMBIENTLIGHT:
    case TYPE_COMPOSITIONDISTANTLIGHT:
    case TYPE_COMPOSITIONPOINTLIGHT:
    case TYPE_COMPOSITIONSPOTLIGHT:     pResource = HeapNewClear<CMilNodeDuce>(MilNodeSchema::Find(type)); break;
    case TYPE_SHADOWSCENE:
        pResource = HeapNewClear<CMilProjectedShadowSceneDuce>(c, MilNodeSchema::Find(type));
        break;
    case TYPE_VISUALSURFACE:            pResource = HeapNewClear<CMilVisualSurfaceDuce>(c); break;
    case TYPE_COMPOSITIONLINEARGRADIENT:
    case TYPE_COMPOSITIONRADIALGRADIENT:
        pResource = HeapNewClear<CMilCompositionGradientDuce>(c, MilNodeSchema::Find(type));
        break;
    case TYPE_ELLIPSEGEOMETRY:
    case TYPE_LINEGEOMETRY:
    case TYPE_COMPOSITIONPATHGEOMETRY:
        pResource = HeapNewClear<CMilNodeGeometryDuce>(c, MilNodeSchema::Find(type));
        break;
    case TYPE_GAUSSIANBLUREFFECT:
    case TYPE_COLORMATRIXEFFECT:
    case TYPE_HUEROTATIONEFFECT:
    case TYPE_SATURATIONEFFECT:
    case TYPE_BRIGHTNESSEFFECT:
    case TYPE_SHADOWEFFECT:
    case TYPE_TURBULENCEEFFECT:
    case TYPE_FLOODEFFECT:
    case TYPE_ARITHMETICCOMPOSITEEFFECT:
    case TYPE_LINEARTRANSFEREFFECT:
    case TYPE_TABLETRANSFEREFFECT:
    case TYPE_COMPOSITEEFFECT:
    case TYPE_BLENDEFFECT:
    case TYPE_AFFINETRANSFORM2DEFFECT:  pResource = HeapNewClear<CMilFilterEffectDuce>(c, type); break;
    default:
        return TraceHR(UCEERR_MALFORMEDPACKET, 198);
    }

    if (!pResource)
        return TraceHR(E_OUTOFMEMORY, 201);
    pResource->AddRef();
    *ppResource = pResource;
    return S_OK;
}

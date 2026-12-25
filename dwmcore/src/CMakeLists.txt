# dwmcore_core: every re-implemented class and helper. Built once and linked into both dwmcore.dll and the host
# test executable (tests/).
add_library(dwmcore_core OBJECT
    # Layer 0: build skeleton
    Globals.cpp
    exports.cpp

    # Layer 1: entry support, heap and instrumentation
    WPF.cpp
    Instrumentation.cpp
    Registry.cpp
    CDwmCoreWinSqm.cpp
    Etw.cpp

    # Layer 1: locks and OS
    CCriticalSection.cpp
    CMTALock.cpp
    OSInfo.cpp
    CPerformanceCounter.cpp
    DWMAPI.cpp
    CCommonRegistryData.cpp

    # Layer 1: MIL base objects
    CMILRefCountBase.cpp
    CMILCOMBase.cpp
    CMILObject.cpp
    CMILPoolResource.cpp
    CMILCacheableResource.cpp
    CMILCacheableResourceDummy.cpp
    CMILResourceCache.cpp
    CMILResourceCacheIndexManager.cpp
    CMILResourceIndex.cpp

    # Layer 1: containers
    CPtrArrayBase.cpp
    CLazyMemBlock.cpp
    CBufferDispenser.cpp
    CBitRecord.cpp
    CBaseMatrixStack.cpp
    CBaseClipStack.cpp

    # Layer 1: math
    D2DMatrix.cpp
    D2DVector3.cpp
    TMilRect.cpp
    CBaseMatrix.cpp
    CMILMatrix.cpp
    MILMatrix3x2.cpp
    CBounds.cpp
    GpPointR.cpp
    CFloatFPU.cpp
    CFloat16.cpp
    CMilPointAndSize3F.cpp
    MilMath.cpp

    # Layer 1: pixel formats
    PixelFormat.cpp

    # Layer 1: startup (with the later layers' entry points stubbed)
    Startup.cpp
    CDisplayManager.cpp
    CD3DModuleLoader.cpp
    CD3DDeviceManager.cpp

    # Layer 2: geometry and scan conversion
    RobustIntersections.cpp
    CScanner.cpp
    CTessellator.cpp
    CFigureData.cpp
    PathFigureData.cpp
    PathGeometryData.cpp
    CFigureBase.cpp
    CFigureTask.cpp
    CCompactFigure.cpp
    CRectangleFigure.cpp
    CParallelogramFigure.cpp
    CPopulationSinkAdapter.cpp
    CStripClipper.cpp
    CShapeBase.cpp
    CShape.cpp
    CRectangle.cpp
    CCompoundShapeNoRef.cpp
    CFillTessellator.cpp
    COutline.cpp
    CBoolean.cpp
    TriangleWaffler.cpp
    CArrayBasedCoverageSet.cpp
    CDirtyRegionAnnotation.cpp
    CDirtyRegion2.cpp
    COcclusionContext.cpp
    CGraphWalker.cpp
    CModelWalker.cpp
    CBrushResourceRealizer.cpp
    CBrushIntermediateCache.cpp
    CBrushIntermediateRealizer.cpp
    CTileBrushUtils.cpp
    CCapturedGlassColorizationParameters.cpp
    CPreComputeContext.cpp
    CContentBounder.cpp
    CSwRenderTargetGetBounds.cpp
    CMediaControl.cpp

    # Layer 3: imaging (CPU)
    PixelConvert.cpp
    ColorConvert.cpp
    MilImaging.cpp
    CBitmapLockState.cpp
    CBitmapLock.cpp
    CBitmap.cpp
    CSystemMemoryBitmap.cpp
    CSourceBitmap.cpp
    CDemandBitmap.cpp
    CMILBitmapSourceFromWic.cpp
    CColorReduce.cpp
    CColorReduceMC.cpp
    CHalftone.cpp
    CPalette.cpp
    CScanPipeline.cpp
    CFormatConverter.cpp
    CColorKey.cpp
    CBitmapColorKey.cpp
    CMILFactory.cpp
    CGradientColorData.cpp
    CGradientTextureGenerator.cpp
    CGammaHandler.cpp
    CGlyphRunStorage.cpp
    CGlyphPainterMemory.cpp
    CGlyphRunMaker.cpp
    CMilSlaveGlyphCache.cpp
    CMILBrush.cpp
    CMILBrushSolid.cpp
    CMILBrushGradient.cpp
    CMILBrushLinearGradient.cpp
    CMILBrushBitmap.cpp
    CMILMesh3D.cpp
    CMILLight.cpp

    # Layer 4: transport, channels and handle tables
    HANDLE_TABLE.cpp
    CMilDataStreamWriter.cpp
    CMilDataStreamReader.cpp
    CMilCommandBatch.cpp
    CTransportCmdPacker.cpp
    CMilMasterHandleTable.cpp
    CMilClientChannelTable.cpp
    CMilChannel.cpp
    CMilConnection.cpp
    CMilCrossThreadTransport.cpp
    CMILTransportGroup.cpp
    CMILGroupNotificationTransport.cpp
    CConnectionHelpers.cpp
    CTransportHelpers.cpp
    CMilConnectionManager.cpp
    CMilServerConnectionManager.cpp
    CConnectionContext.cpp
    CMilServerChannel.cpp
    CMilServerChannelTable.cpp
    CMilSlaveHandleTable.cpp
    CMilCyclicResourceListEntry.cpp

    # Layer 5: the resource graph and the command dispatcher
    CMilSlaveResource.cpp
    CMilTransformDuce.cpp
    CMilTranslateTransformDuce.cpp
    CMilScaleTransformDuce.cpp
    CMilMatrixTransformDuce.cpp
    CMilTransformGroupDuce.cpp
    CMilGeometryDuce.cpp
    CMilRectangleGeometryDuce.cpp
    CMilCombinedGeometryDuce.cpp
    CMilPathGeometryDuce.cpp
    CMilBrushDuce.cpp
    CMilSolidColorBrushDuce.cpp
    CMilGradientBrushDuce.cpp
    CMilLinearGradientBrushDuce.cpp
    CMilTileBrushDuce.cpp
    CMilImageBrushDuce.cpp
    CMilImageSource.cpp
    CMilSlaveBitmap.cpp
    CMilCachedVisualImageDuce.cpp
    CDeviceDependentResource.cpp
    CMilScheduleManager.cpp
    CMilVisual.cpp
    Matrix3D.cpp
    CMilSlaveRenderData.cpp
    CMilVisualGroupDuce.cpp
    CGlyphRunRealization.cpp
    CGlyphRunResource.cpp
    CMilGeometry2DDuce.cpp
    CMilMeshGeometry2DDuce.cpp
    CMilGeometry2DGroupDuce.cpp
    CMilScene3DDuce.cpp
    CMilCameraDuce.cpp
    CMilMatrixCameraDuce.cpp
    CMilModel3DGroupDuce.cpp
    CMilAmbientLightDuce.cpp
    CMilGeometryModel3DDuce.cpp
    CMilMeshGeometry3DDuce.cpp
    CMilMatrixTransform3DDuce.cpp
    # PORT10: OpenDWM's own resources (docs/dcomp-plan.md D2c)
    CMilTranslateTransform3DDuce.cpp
    CMilRotateTransform3DDuce.cpp
    CMilScaleTransform3DDuce.cpp
    CMilRotateTransformDuce.cpp
    CMilSkewTransformDuce.cpp
    CMilComponentTransform3DDuce.cpp
    CMilGeometryGroupDuce.cpp
    CMilPrimitiveColorDuce.cpp
    CMilHoverPointerSourceDuce.cpp
    CMilInteractionDuce.cpp
    CMilInteractionSourceDuce.cpp
    CMilPrimitiveDuce.cpp
    ClipTransform.cpp
    CMilTransform3DDuce.cpp
    CMilTransform3DGroupDuce.cpp
    CMilEffectGroupDuce.cpp
    CMilFilterEffectDuce.cpp
    CMilPrimitiveGroupDuce.cpp
    CMilCompositionSurfaceBitmapDuce.cpp
    CMilHwndBitmapDuce.cpp
    CMilSharedSectionDuce.cpp
    CMilBaseAnimationDuce.cpp
    CMilAnimationDuce.cpp
    CMilScalarDuce.cpp
    CMilAnimationTriggerDuce.cpp
    CMilExpressionValue.cpp
    CMilPropertyBagDuce.cpp
    MilProperties.cpp
    CMilNotifier.cpp
    CMilNode.cpp                        # PORT10: 19041's newer classes (docs/CMilNode.md)
    MilNodeSchemas.cpp
    CMilNodeGeometryDuce.cpp
    CMilCompositionGradientDuce.cpp
    CMilVisualSurfaceDuce.cpp
    ContentImage.cpp
    VectorShape.cpp
    ShapeTree.cpp
    DropShadow.cpp
    LayerEffects.cpp
    ProjectedShadow.cpp
    Lighting.cpp
    EffectGraph.cpp
    CMilEffectTemplateDuce.cpp
    CMilExpressionValueStack.cpp
    CMilBaseExpressionDuce.cpp
    CMilExpressionDuce.cpp
    CMilKeyframeSequence.cpp
    KeyframeInterpolation.cpp
    CMilKeyframeAnimationDuce.cpp
    NaturalMotion.cpp
    CMilNaturalAnimationDuce.cpp
    CMilConditionalExpressionDuce.cpp
    TrackerMotion.cpp
    CMilInteractionTrackerDuce.cpp
    CMilExpressionManager.cpp
    CMilManipulationTransformDuce.cpp
    CMilVisualReferenceControllerDuce.cpp
    CMilComponentTransform2DDuce.cpp
    CMilProxyGeometryDuce.cpp
    CMilRegionGeometryDuce.cpp
    CMilCompositionBrushDuce.cpp
    SharedVisuals.cpp                   # PORT10: OpenDWM's DWM content in applications' trees (D5a)
    CRenderTarget.cpp
    CSlaveHWndRenderTarget.cpp
    CCaptureBitmap.cpp
    CComposeTop.cpp
    CDrawingContext.cpp
    CFilterEffectRenderer.cpp           # PORT10: OpenDWM's filter effects (D7d, docs/FilterEffects.md)
    CWindowRenderTarget.cpp
    CSlaveOffScreenRenderTarget.cpp
    CRenderTargetManager.cpp
    CResourceFactory.cpp
    CComposition.cpp
    CSameThreadComposition.cpp
    CCrossThreadComposition.cpp

    # Layer 6: partitions, scheduling and timing
    Partition.cpp
    CPartitionManager.cpp
    CPartitionThread.cpp
    CPartitionScheduler.cpp
    CPartitionVerticalBlankScheduler.cpp
    CFrameInfo.cpp
    FRAME_TIME_INFO.cpp
    CRateInfo.cpp
    CTuningParameters.cpp
    CScheduleStatistics.cpp
    CDiagnosticFeedback.cpp
    CCompositionTimeLimits.cpp
    CMmcssTask.cpp
    CPresentHistory.cpp
    ResponseItem.cpp
    AsyncFlushResponse.cpp
    CaptureBitsResponse.cpp
    CaptureMetaRTBitsResponse.cpp
    CompositionEngine.cpp

    # Layer 7a: D3D device layer, video-memory resources, render state and vertex accumulation
    CD3DModuleLoaderInternal.cpp
    CDXGIEnumeration.cpp
    CDXGIAdapterLimited.cpp
    CD3DRegistryDatabase.cpp
    CDirect3DCaps.cpp
    HwCaps.cpp
    GraphicsAccelerationTier.cpp
    D3DHelpers.cpp
    CD3DDeviceTable.cpp
    CD3DDeviceLevel1.cpp
    CD3DUseContextGuard.cpp
    CD3DResource.cpp
    CD3DResourceManager.cpp
    CD3DSurface.cpp
    CD3DTextureSurface.cpp
    CD3DTexture.cpp
    CD3DLockableTexture.cpp
    CD3DVidMemOnlyTexture.cpp
    CD3DVertexBuffer.cpp
    CHwVidMemTextureManager.cpp
    CHwRenderStateManager.cpp
    CD3DRenderState.cpp
    CHwSurfaceRenderTargetSharedData.cpp
    CHwD3DBufferSpaceLocator.cpp
    CHwD3DVertexBuffer.cpp
    CHwD3DIndexBuffer.cpp
    CHwTVertexMappings.cpp
    CHwTVertexBuffer.cpp

    # Layer 7b: pipeline, shaders, colour sources, brushes, glyphs
    ShaderFunctions.cpp
    CHwPipeline.cpp
    CHwShaderPipeline.cpp
    CHwPipelineBuilder.cpp
    CHwShaderPipelineBuilder.cpp
    CHwPipelineShader.cpp
    CHwShaderCache.cpp
    CHwShaderCacheNode.cpp
    CHwBrushContext.cpp
    CHwConstantColorSource.cpp
    CHwColorComponentSource.cpp
    CHwColorTransformColorSource.cpp
    CHwTexturedColorSource.cpp
    CHwSolidColorTextureSource.cpp
    CHwSolidColorTextureSourcePool.cpp
    CHwBitmapColorSource.cpp
    CHwBitmapCache.cpp
    CHwDeviceBitmapColorSource.cpp
    CHwLinearGradientColorSource.cpp
    CHwSolidBrush.cpp
    CHwBitmapBrush.cpp
    CHwTexturedColorSourceBrush.cpp
    CHwCacheablePoolBrush.cpp
    CHwLinearGradientBrush.cpp
    CHwBrushPoolManager.cpp
    CHwLinearGradientBrushPoolManager.cpp
    CHwBrushPool.cpp
    CHw3DGeometryRenderer.cpp
    CHwShader.cpp
    CHwFFShader.cpp
    CHwDiffuseShader.cpp
    CHw1DConvolutionFilterSampleCalculator.cpp
    CBlurEffect.cpp
    CHwBlurShader.cpp
    CHwFilterEffectShaders.cpp          # PORT10: OpenDWM's filter effects (D7d)
    FilterEffectPass.cpp
    PrimitiveMesh.cpp                   # PORT10: OpenDWM's primitive meshes (D7c-edges)
    CHwDestinationTexture.cpp
    CHwDestinationTexturePool.cpp
    CBaseGlyphRunPainter.cpp
    CD3DGlyphRunPainter.cpp
    CD3DGlyphRun.cpp
    CD3DGlyphTank.cpp
    CD3DGlyphBank.cpp

    # Layer 8: displays and swap chains
    CDisplay.cpp
    CDisplayRegKey.cpp
    CDisplaySet.cpp
    CSwapChainBase.cpp
    CStandardSwapChain.cpp
    CDWMSwapChain.cpp
    # OpenDWM's remote output: a remote session's display through rdsdwmdr (docs/CDWMOffScreenSwapChain.md)
    CDWMOffScreenSwapChain.cpp
    RemoteOutput.cpp

    # Layer 8: render targets
    CBaseRenderTarget.cpp
    CBaseSurfaceRenderTarget.cpp
    CHwSurfaceRenderTarget.cpp
    CHwTextureRenderTarget.cpp
    CHwDisplayRenderTarget.cpp
    CDummyRenderTarget.cpp
    CMetaRenderTarget.cpp
    CMetaBitmapRenderTarget.cpp
    CDesktopRenderTarget.cpp
    CDesktopHWNDRenderTarget.cpp
    CDesktopFullScreenRenderTarget.cpp

    # Pulled forward from layer 9 for the render targets' draw paths
    CContextState.cpp
    CEffectList.cpp
    CBrushRealizer.cpp
    CImmediateBrushRealizer.cpp
    CMesh2DGeometryGenerator.cpp

    # Layer 10: redirected windows
    CBitmapOfDeviceBitmaps.cpp
    CWindowManager.cpp
    CSurfaceManager.cpp
    CWindowNode.cpp
    CMilGdiSpriteBitmap.cpp
    CFlipChain.cpp
    CDxFlipModelSurface.cpp
    CMilSurfaceManager.cpp
    CMilRedirectedGDISurface.cpp
    CLogicalSurfaceHandleMap.cpp
    CDxAccumulationContext.cpp
    SharedBufferDataFlipChain.cpp
    # PORT10: the platform layer (docs/win10-plan.md): the OS build and runtime bindings, the import shim, 10240's
    # kernel frame, DirectComposition stream and decoder (docs/dcomp-plan.md) and token adapter, the takeover log, the
    # applications' messages (CoreMessaging), Desktop Duplication, each build's remote display driver
    platform/Platform.cpp
    platform/Imports.cpp
    platform/KernelFrame.cpp
    platform/DCompStream.cpp
    platform/DCompDecoder.cpp
    platform/DCompDump.cpp
    platform/DCompSurfaces.cpp
    platform/DCompTargets.cpp
    platform/Tokens10240.cpp
    platform/Log.cpp
    platform/AppMessages.cpp
    platform/MitInput.cpp
    platform/DragRegions.cpp
    platform/InteractionInput.cpp
    platform/Duplication.cpp
    platform/RemoteDisplay.cpp
    platform/Adapters.cpp
    platform/IndirectPresent.cpp
)

target_include_directories(dwmcore_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

# PORT10: OpenDWM's filter-effect shaders (docs/FilterEffects.md), compiled with the Windows SDK's fxc into headers of
# bytecode (g_rgb<entry>[]) that CHwFilterEffectShaders includes.
set(_dwmcore_program_files_x86 "ProgramFiles(x86)")
set(_dwmcore_kits_bin "$ENV{${_dwmcore_program_files_x86}}/Windows Kits/10/bin")
file(GLOB _dwmcore_kits_bins LIST_DIRECTORIES true "${_dwmcore_kits_bin}/10.*/x64")
list(SORT _dwmcore_kits_bins ORDER DESCENDING)
find_program(DWMCORE_FXC fxc
    HINTS "${_dwmcore_kits_bin}/${CMAKE_VS_WINDOWS_TARGET_PLATFORM_VERSION}/x64" ${_dwmcore_kits_bins}
    REQUIRED)
set(DWMCORE_SHADER_SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/shaders/FilterEffects.hlsl")
set(DWMCORE_SHADER_DIR "${CMAKE_CURRENT_BINARY_DIR}/shaders")
set(DWMCORE_SHADER_HEADERS)
foreach(_dwmcore_shader VSQuad:vs_4_0 PSSample:ps_4_0 PSColorMatrix:ps_4_0 PSBrightness:ps_4_0 PSTableTransfer:ps_4_0
                        PSBlur:ps_4_0 PSFlood:ps_4_0 PSTurbulence:ps_4_0 PSArithmetic:ps_4_0 PSBlend:ps_4_0 PSGradient:ps_4_0
                        PSBorder:ps_4_0 PSContrast:ps_4_0 PSGammaTransfer:ps_4_0 PSWhiteNoise:ps_4_0 PSLighting:ps_4_0
                        PSSceneLight:ps_4_0)
    string(REPLACE ":" ";" _dwmcore_shader "${_dwmcore_shader}")
    list(GET _dwmcore_shader 0 _dwmcore_entry)
    list(GET _dwmcore_shader 1 _dwmcore_profile)
    set(_dwmcore_header "${DWMCORE_SHADER_DIR}/${_dwmcore_entry}.h")
    add_custom_command(
        OUTPUT "${_dwmcore_header}"
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${DWMCORE_SHADER_DIR}"
        COMMAND "${DWMCORE_FXC}" /nologo /O3 /T ${_dwmcore_profile} /E ${_dwmcore_entry} /Vn g_rgb${_dwmcore_entry}
                /Fh "${_dwmcore_header}" "${DWMCORE_SHADER_SOURCE}"
        DEPENDS "${DWMCORE_SHADER_SOURCE}"
        COMMENT "Compiling ${_dwmcore_entry}"
        VERBATIM)
    list(APPEND DWMCORE_SHADER_HEADERS "${_dwmcore_header}")
endforeach()
target_sources(dwmcore_core PRIVATE ${DWMCORE_SHADER_HEADERS})
target_include_directories(dwmcore_core PRIVATE "${DWMCORE_SHADER_DIR}")

target_compile_definitions(dwmcore_core PUBLIC
    UNICODE _UNICODE
    WIN32_LEAN_AND_MEAN NOMINMAX
    _WIN32_WINNT=0x0601 WINVER=0x0601 NTDDI_VERSION=0x06010000
    # Keep printf-family calls as plain imports instead of UCRT inline wrappers.
    _NO_CRT_STDIO_INLINE
)

# /Zc:threadSafeInit-: thread-safe statics need _Init_thread_* helpers that msvcrt.dll lacks.
# /Zc:sizedDealloc-: msvcrt.dll has no sized operator delete (C++14).
target_compile_options(dwmcore_core PUBLIC
    $<$<COMPILE_LANGUAGE:CXX>:/W4 /permissive- /Zc:wchar_t /GR- /Zc:threadSafeInit- /Zc:sizedDealloc->)

enable_language(ASM_MASM)

add_library(dwmcore SHARED
    dllmain.cpp
    guard_dispatch.asm
    dwmcore.def
    dwmcore.rc
)

target_link_libraries(dwmcore PRIVATE dwmcore_core)

# OpenDWM's version block (dwmcore.rc): ../../tools/version.py writes OpenDwmVersion.h from ../../shared/version.ini at
# every build (empty values without the file), and rewrites it only when the version changes.
get_filename_component(DWMCORE_VERSION_TOOL "${CMAKE_CURRENT_SOURCE_DIR}/../../tools/version.py" ABSOLUTE)
get_filename_component(DWMCORE_VERSION_INI "${CMAKE_CURRENT_SOURCE_DIR}/../../shared/version.ini" ABSOLUTE)
set(DWMCORE_VERSION_HEADER "${CMAKE_CURRENT_BINARY_DIR}/version/OpenDwmVersion.h")
add_custom_target(dwmcore_version
    COMMAND "${Python3_EXECUTABLE}" -I "${DWMCORE_VERSION_TOOL}" header "${DWMCORE_VERSION_INI}"
            "${DWMCORE_VERSION_HEADER}"
    BYPRODUCTS "${DWMCORE_VERSION_HEADER}"
    VERBATIM)
add_dependencies(dwmcore dwmcore_version)

# The resources come from src/res (tools/extract_rsrc.py); rc.exe finds the blobs through the include path. Rebuild the
# .rc when they change.
target_include_directories(dwmcore PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/res ${CMAKE_CURRENT_BINARY_DIR}/version)
file(GLOB DWMCORE_RES_FILES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/res/*")
set_source_files_properties(dwmcore.rc PROPERTIES OBJECT_DEPENDS "${DWMCORE_RES_FILES};${DWMCORE_VERSION_HEADER}")

# Only the WDK's msvcrt.lib as CRT: drop the toolset's vcruntime/ucrt/msvcrt defaults.
# _DllMainStartup is the original's entry point: it creates the process heap before the CRT starts.
# The original has no RT_MANIFEST resource, and its preferred base is 0x7FF4E0B0000 (the IDA addresses).
target_link_options(dwmcore PRIVATE /NODEFAULTLIB /ENTRY:_DllMainStartup /MANIFEST:NO /BASE:0x7FF4E0B0000)
# ole32 is delay-loaded like the original (CoGetObjectContext, CMTALock); delayimp.lib provides __delayLoadHelper2.
# setupapi is OpenDWM's, for the adapter of a remote session's display or an indirect display only
# (RemoteOutput::OpenRenderAdapter): a console without indirect displays never loads it.
target_link_options(dwmcore PRIVATE /DELAYLOAD:ole32.dll /DELAYLOAD:setupapi.dll)
target_link_libraries(dwmcore PRIVATE delayimp)
target_link_libraries(dwmcore PRIVATE
    "${DWMCORE_WDK_LIB_DIR}/msvcrt.lib"
    user32private gdi32private
    kernel32 ntdll user32 gdi32 advapi32 ole32 windowscodecs d3d10_1 dxgi setupapi
)

# Diagnostics on the Windows 7 VM: every failed check goes to C:\\dwmcore_test\\trace.txt.
option(DWMCORE_TRACE "Log every failed check to a file" OFF)
if(DWMCORE_TRACE)
    target_compile_definitions(dwmcore_core PUBLIC DWMCORE_TRACE)
endif()

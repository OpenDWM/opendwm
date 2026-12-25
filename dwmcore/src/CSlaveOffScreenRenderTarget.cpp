// docs/CSlaveOffScreenRenderTarget.md

#include "CSlaveOffScreenRenderTarget.h"
#include "CComposition.h"
#include "CDrawingContext.h"
#include "CMetaBitmapRenderTarget.h"
#include "CMilMatrixTransformDuce.h"
#include "CMilSlaveHandleTable.h"
#include "CMilVisual.h"
#include "CMilVisualGroupDuce.h"
#include "CSlaveHWndRenderTarget.h"
#include "IMILRenderTarget.h"
#include "IMilServerChannel.h"
#include "Instrumentation.h"
#include "PixelFormat.h"
#include "EtwEvents.h"
#include <wincodec.h>

extern "C" HRESULT WINAPI WICCreateImagingFactory_Proxy(UINT SDKVersion, IWICImagingFactory **ppFactory);

// 0x7FF4E144FFC CSlaveOffScreenRenderTarget::CSlaveOffScreenRenderTarget
CSlaveOffScreenRenderTarget::CSlaveOffScreenRenderTarget(CComposition *pComposition)
    : CRenderTarget(pComposition), m_renderParameters(nullptr, 0)
{
    m_updateParams.rScaleX = m_updateParams.rScaleY = 1.0;
    m_updateParams.rDX = m_updateParams.rDY = 1.0;
    m_pTarget = nullptr;
    m_width = 0;
    m_height = 0;
    m_rOffsetX = 0.0f;
    m_rOffsetY = 0.0f;
    m_fInvalid = false;
    m_format = DXGI_FORMAT_UNKNOWN;
    m_fHasAlpha = true;
    m_colorSpace = 0;
    m_updateParams.x = 0;
    m_updateParams.y = 0;
    memset(&m_slicer, 0, sizeof(m_slicer));
}

// 0x7FF4E1450EC CSlaveOffScreenRenderTarget::~CSlaveOffScreenRenderTarget
// (The precompute context at +0x38 is created nowhere in this class; layer 9 deletes it here if another class sets it.)
CSlaveOffScreenRenderTarget::~CSlaveOffScreenRenderTarget()
{
    UnRegisterNotifier(m_pTransform);
    UnRegisterNotifier(m_pColorTransform);
    UnRegisterNotifier(m_pFilterList);
    if (m_pTarget)
    {
        m_pTarget->Release();
        m_pTarget = nullptr;
    }
}

// 0x7FF4E146770 CSlaveOffScreenRenderTarget::IsOfType
bool CSlaveOffScreenRenderTarget::IsOfType(MIL_RESOURCE_TYPE type) const
{
    return type == TYPE_OFFSCREENRENDERTARGET || type == TYPE_RENDERTARGET;
}

// The colour space of a format this target accepts.
static HRESULT ColorSpaceFromFormat(DXGI_FORMAT format, DWORD *pColorSpace)
{
    if (format == DXGI_FORMAT_R32G32B32A32_FLOAT || format == DXGI_FORMAT_R16G16B16A16_FLOAT)
    {
        *pColorSpace = 2;
    }
    else if (format == DXGI_FORMAT_R16G16B16A16_UNORM || format == DXGI_FORMAT_R10G10B10A2_UNORM ||
             format == DXGI_FORMAT_R8G8B8A8_UNORM || format == DXGI_FORMAT_R8_UNORM ||
             format == DXGI_FORMAT_B8G8R8A8_UNORM || format == DXGI_FORMAT_B8G8R8X8_UNORM)
    {
        *pColorSpace = 1;
    }
    else
    {
        return WINCODEC_ERR_INTERNALERROR;
    }
    return S_OK;
}

// 0x7FF4E145190 CSlaveOffScreenRenderTarget::Render
// Draws the root visual into the bitmap with this target's colour transform, transform and offset in place of the root's.
HRESULT CSlaveOffScreenRenderTarget::Render(bool *pfPresentNeeded)
{
    HRESULT hr = S_OK;
    bool fVisualChanged = false;
    bool fPushedParameters = false;
    bool fPushedCapture = false;
    bool fGroupAdded = false;
    CMilSlaveResource *pSavedColorTransform = nullptr;
    CMilTransformDuce *pSavedTransform = nullptr;
    CMilTransform3DDuce *pSavedTransform3D = nullptr;
    float rSavedZ = 0.0f;
    float rSavedX = 0.0f;
    float rSavedY = 0.0f;
    DWORD dwSavedLow = 0;
    DWORD dwSavedMode = 0;
    D3DCOLORVALUE clearColor = { 0.0f, 0.0f, 0.0f, 1.0f };
    VisualContextualizedOpacityData groupData;
    MilVisualRenderParameter captureParameter;
    CDrawingContext *pContext = nullptr;
    UINT line = 0;

    memset(&groupData, 0, sizeof(groupData));
    groupData.reserved00[0] |= 4;
    groupData.parameter.type = MilVisualRenderParameterType::ContextualizedOpacity;

    if (!m_fInvalid)
    {
        *pfPresentNeeded = false;
        return S_OK;
    }

    hr = GetDrawingContext(&pContext, true);
    if (FAILED(hr))
    {
        line = 189;
        goto Failed;
    }

    if (m_pFilterList)
    {
        hr = m_pFilterList->AddRenderParameters(&groupData);
        if (FAILED(hr))
        {
            line = 197;
            goto Failed;
        }
        fGroupAdded = true;
    }

    for (UINT i = 0; i < m_renderParameters.GetCount(); i++)
    {
        MilVisualRenderParameter *pParameter = &m_renderParameters[i];
        hr = m_pComposition->GetRenderParameterStack(pParameter->type)->Push(pParameter);
        if (FAILED(hr))
        {
            line = 208;
            goto Failed;
        }
    }
    fPushedParameters = true;

    memset(&captureParameter, 0, sizeof(captureParameter));
    captureParameter.type = 1;
    captureParameter.uValue10 = 1;
    {
        MilVisualRenderParameter *pCapture = &captureParameter;
        hr = m_pComposition->GetRenderParameterStack(1)->Push(pCapture);
    }
    if (FAILED(hr))
    {
        line = 219;
        goto Failed;
    }
    fPushedCapture = true;

    if (!m_pTarget)
    {
        hr = CreateInternal(m_pComposition->GetDesktopTargetNoAddRef());
        if (FAILED(hr))
        {
            line = 227;
            goto Failed;
        }
    }

    if (m_pRoot)
    {
        fVisualChanged = true;
        pContext->MarkOffscreenRender();

        CMilVisual *pRoot = m_pRoot;
        pSavedColorTransform = pRoot->m_pColorTransform;
        pSavedTransform = pRoot->m_pTransform;
        pRoot->m_pColorTransform = m_pColorTransform;
        pRoot->m_pTransform = static_cast<CMilTransformDuce *>(m_pTransform);
        // PORT10: the target's transform and offset replace OpenDWM's 3D transform and z offset too.
        pSavedTransform3D = pRoot->m_pTransform3D;
        pRoot->m_pTransform3D = nullptr;
        rSavedZ = pRoot->m_layout.offsetZ;
        pRoot->m_layout.offsetZ = 0.0f;
        rSavedX = pRoot->m_offsetX;
        rSavedY = pRoot->m_offsetY;
        pRoot->m_offsetX = m_rOffsetX;
        pRoot->m_offsetY = m_rOffsetY;
        DWORD dwOptions = pRoot->m_renderOptions;
        dwSavedLow = dwOptions & 0x7F;
        dwSavedMode = (dwOptions >> 9) & 7;
        pRoot->m_renderOptions = ((dwOptions | 0x10) & 0xFFFFF1FF) | 0x200;

        CMilRectF rcBounds;
        rcBounds.left = 0.0f;
        rcBounds.top = 0.0f;
        rcBounds.right = static_cast<float>(static_cast<int>(m_width)) + 0.0f;
        rcBounds.bottom = static_cast<float>(static_cast<int>(m_height)) + 0.0f;

        hr = pContext->BeginFrame(m_pTarget, FALSE, nullptr);
        if (FAILED(hr))
        {
            line = 274;
            goto Failed;
        }
        hr = pContext->DrawVisualTree(pRoot, &clearColor, &rcBounds, 0.0f, false);
        if (FAILED(hr))
        {
            line = 282;
            goto Failed;
        }
        pContext->EndFrame(false);
        *pfPresentNeeded = true;
    }
    goto Cleanup;

Failed:
    DoStackCapture(hr, line);

Cleanup:
    if (m_pRoot && fVisualChanged)
    {
        CMilVisual *pRoot = m_pRoot;
        pRoot->m_pColorTransform = pSavedColorTransform;
        pRoot->m_pTransform = pSavedTransform;
        pRoot->m_pTransform3D = pSavedTransform3D;
        pRoot->m_layout.offsetZ = rSavedZ;
        pRoot->m_offsetX = rSavedX;
        pRoot->m_offsetY = rSavedY;
        pRoot->m_renderOptions ^= (dwSavedLow ^ static_cast<BYTE>(pRoot->m_renderOptions)) & 0x7F;
        pRoot->m_renderOptions ^= (pRoot->m_renderOptions ^ (dwSavedMode << 9)) & 0xE00;
    }
    if (fPushedCapture)
        m_pComposition->GetRenderParameterStack(1)->Pop();
    if (fPushedParameters)
    {
        // (As in the original, the cleanup's results replace hr.)
        for (UINT i = 0; i < m_renderParameters.GetCount(); i++)
        {
            bool fPopped = m_pComposition->GetRenderParameterStack(m_renderParameters[i].type)->Pop();
            hr = fPopped ? S_OK : E_FAIL;
            if (!fPopped)
            {
                DoStackCapture(hr, 321);
                break;
            }
        }
    }
    if (m_pFilterList && fGroupAdded)
    {
        hr = m_pFilterList->RemoveRenderParameters(&groupData);
        if (SUCCEEDED(hr))
            return hr;
        DoStackCapture(hr, 330);
    }
    if (FAILED(hr))
        ReleaseDrawingContext();
    return hr;
}

// 0x7FF4E1455F4 CSlaveOffScreenRenderTarget::CreateInternal
// The bitmap, one surface per display of the desktop target.
HRESULT CSlaveOffScreenRenderTarget::CreateInternal(CSlaveHWndRenderTarget *pDesktop)
{
    IRenderTargetInternal *pInternal = nullptr;
    CMetaBitmapRenderTarget *pBitmap = nullptr;
    HRESULT hrResult;
    HRESULT hr = pDesktop->GetRenderInterface(false, &pInternal);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 373);
    }
    else
    {
        CMetaRenderTarget *pMeta = pInternal->GetMetaRenderTarget();
        IntermediateRTUsage usage = { 6, 0 };
        hr = CMetaBitmapRenderTarget::Create(m_width, m_height, pMeta->m_cEntries, pMeta->m_pEntries, pMeta->m_pDisplaySet,
                                             usage, 0, m_format, m_fHasAlpha, static_cast<ColorSpace>(m_colorSpace),
                                             reinterpret_cast<MAGN_ADAPTERTEXTURES *>(m_params), m_pComposition, pMeta,
                                             &pBitmap);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 399);
        }
        else
        {
            hr = static_cast<CMetaRenderTarget *>(pBitmap)->QueryInterface(IID_IMILRenderTarget, reinterpret_cast<void **>(&m_pTarget));
            if (FAILED(hr))
                DoStackCapture(hr, 402);
        }
    }

    hrResult = hr;
    if (FAILED(hr))
    {
        TranslateDXGIorD3DErrorInContext(hr, static_cast<DXGIFunctionContext::Enum>(7), &hrResult);
        if (pBitmap)
            pBitmap->UnInit();
    }
    if (pInternal)
        pInternal->Release();
    if (pBitmap)
        static_cast<CMetaRenderTarget *>(pBitmap)->Release();
    return hrResult;
}

// 0x7FF4E145790 CSlaveOffScreenRenderTarget::ProcessUpdate
// New textures; the bitmap is rebuilt in place when it exists.
HRESULT CSlaveOffScreenRenderTarget::ProcessUpdate(CMilSlaveHandleTable *pTable, const MILCMD_METABITMAPRENDERTARGET *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    IRenderTargetInternal *pInternal = nullptr;
    IRenderTargetInternal *pTargetInternal = nullptr;
    CMetaBitmapRenderTarget *pBitmap = nullptr;
    CSlaveHWndRenderTarget *pDesktop = m_pComposition->GetDesktopTargetNoAddRef();
    HRESULT hr;
    HRESULT hrResult;

    m_format = static_cast<DXGI_FORMAT>(pCmd->textures.format);
    m_fHasAlpha = HasAlphaChannel(m_format);
    hr = ColorSpaceFromFormat(m_format, &m_colorSpace);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 460);
        goto Translate;
    }

    m_width = pCmd->textures.uWidth;
    m_height = pCmd->textures.uHeight;
    memcpy(m_params, &pCmd->textures, sizeof(m_params));
    ResetSlicer();  // PORT10: new textures stop the slicer and start its count again (10240 0x1800ED66C)

    if (!m_pTarget)
    {
        hr = CreateInternal(pDesktop);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 468);
            goto Translate;
        }
        // (The original returns here with the desktop's interface not taken.)
        return hr;
    }

    hr = pDesktop->GetRenderInterface(false, &pInternal);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 472);
        goto Translate;
    }
    {
        CMetaRenderTarget *pMeta = pInternal->GetMetaRenderTarget();
        hr = m_pTarget->QueryInterface(IID_IRenderTargetInternal, reinterpret_cast<void **>(&pTargetInternal));
        if (FAILED(hr))
        {
            DoStackCapture(hr, 484);
            goto Translate;
        }
        pBitmap = static_cast<CMetaBitmapRenderTarget *>(pTargetInternal->GetMetaRenderTarget());
        if (pMeta->m_cEntries > pBitmap->m_cEntries)
        {
            hr = MILERR_DISPLAYSTATEINVALID;
            DoStackCapture(hr, 490);
            goto Translate;
        }
        hr = pBitmap->UnInit();
        if (FAILED(hr))
        {
            DoStackCapture(hr, 493);
            goto Translate;
        }
        IntermediateRTUsage usage = { 6, 0 };
        hr = pBitmap->Init(m_width, m_height, usage, 0, m_format, m_fHasAlpha, static_cast<ColorSpace>(m_colorSpace),
                           pMeta->m_cEntries, pMeta->m_pEntries, reinterpret_cast<MAGN_ADAPTERTEXTURES *>(m_params), pMeta,
                           m_pComposition);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 506);
            goto Translate;
        }
    }
    goto Cleanup;

Translate:
    hrResult = hr;
    TranslateDXGIorD3DErrorInContext(hr, static_cast<DXGIFunctionContext::Enum>(7), &hrResult);
    if (pBitmap)
        pBitmap->UnInit();
    hr = hrResult;

Cleanup:
    if (pInternal)
        pInternal->Release();
    if (pTargetInternal)
        pTargetInternal->Release();
    return hr;
}

// 0x7FF4E145A60 CSlaveOffScreenRenderTarget::ProcessCreate
HRESULT CSlaveOffScreenRenderTarget::ProcessCreate(CMilSlaveHandleTable *pTable,
                                                   const MILCMD_METABITMAPRENDERTARGET_CREATE *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    m_hwnd = pCmd->hwnd;
    m_format = static_cast<DXGI_FORMAT>(pCmd->textures.format);
    m_fHasAlpha = HasAlphaChannel(m_format);
    HRESULT hr = ColorSpaceFromFormat(m_format, &m_colorSpace);
    if (FAILED(hr))
    {
        DoStackCapture(hr, 560);
        return hr;
    }
    m_width = pCmd->textures.uWidth;
    m_height = pCmd->textures.uHeight;
    memcpy(m_params, &pCmd->textures, sizeof(m_params));
    ResetSlicer();  // PORT10: as ProcessUpdate

    CSlaveHWndRenderTarget *pDesktop = m_pComposition->GetDesktopTargetNoAddRef();
    if (pDesktop)
    {
        hr = CreateInternal(pDesktop);
        if (FAILED(hr))
            DoStackCapture(hr, 570);
    }
    return hr;
}

// 0x7FF4E145B50 CSlaveOffScreenRenderTarget::ProcessInvalidate
HRESULT CSlaveOffScreenRenderTarget::ProcessInvalidate(CMilSlaveHandleTable *pTable,
                                                       const MILCMD_TARGET_INVALIDATE *pCmd, const void *pvData,
                                                       UINT cbData)
{
    UNREFERENCED_PARAMETER(pTable);
    UNREFERENCED_PARAMETER(pCmd);
    UNREFERENCED_PARAMETER(pvData);
    UNREFERENCED_PARAMETER(cbData);
    m_fInvalid = true;
    return S_OK;
}

// 0x7FF4E145B60 CSlaveOffScreenRenderTarget::ProcessSetTransform
HRESULT CSlaveOffScreenRenderTarget::ProcessSetTransform(CMilSlaveHandleTable *pTable,
                                                         const MILCMD_METABITMAPRENDERTARGET_SETTRANSFORM *pCmd)
{
    CMilSlaveResource *pResource = nullptr;
    if (pCmd->hTransform)
    {
        pResource = pTable->GetResource(pCmd->hTransform, TYPE_TRANSFORM);
        if (!pResource)
            return TraceHR(UCEERR_MALFORMEDPACKET, 605);
    }
    if (pResource != m_pTransform)
    {
        HRESULT hr = RegisterNotifier(pResource);
        if (FAILED(hr))
            return TraceHR(hr, 612);
        UnRegisterNotifier(m_pTransform);
        m_pTransform = pResource;
    }
    return S_OK;
}

// 0x7FF4E145BF8 CSlaveOffScreenRenderTarget::ProcessUpdateParams
// A new position and scale; the scale goes to the transform resource, when there is one.
HRESULT CSlaveOffScreenRenderTarget::ProcessUpdateParams(CMilSlaveHandleTable *pTable,
                                                         const MAGN_UPDATE_TEXTURES_PARAM *pParams)
{
    HRESULT hr = S_OK;
    if (memcmp(&m_updateParams, pParams, sizeof(m_updateParams)))
    {
        memcpy(&m_updateParams, pParams, sizeof(m_updateParams));
        m_rOffsetX = static_cast<float>(pParams->x);
        m_rOffsetY = static_cast<float>(pParams->y);
        if (m_pTransform)
        {
            MILCMD_MATRIXTRANSFORM cmd;
            memset(&cmd, 0, sizeof(cmd));
            cmd.type = MilCmdMatrixTransform;
            cmd.matrix.S_11 = pParams->rScaleX;
            cmd.matrix.S_22 = pParams->rScaleY;
            cmd.matrix.DX = pParams->rDX;
            cmd.matrix.DY = pParams->rDY;
            hr = static_cast<CMilMatrixTransformDuce *>(m_pTransform)->ProcessUpdate(pTable, &cmd);
            if (FAILED(hr))
                DoStackCapture(hr, 653);
        }
    }
    return hr;
}

// 0x7FF4E145CF8 CSlaveOffScreenRenderTarget::ProcessSetColorTransform
HRESULT CSlaveOffScreenRenderTarget::ProcessSetColorTransform(CMilSlaveHandleTable *pTable,
                                                              const MILCMD_METABITMAPRENDERTARGET_SETCOLORTRANSFORM *pCmd)
{
    CMilSlaveResource *pResource = nullptr;
    if (pCmd->hColorTransform)
    {
        pResource = pTable->GetResource(pCmd->hColorTransform, TYPE_COLORTRANSFORMRESOURCE);
        if (!pResource)
            return TraceHR(UCEERR_MALFORMEDPACKET, 679);
    }
    if (pResource != m_pColorTransform)
    {
        HRESULT hr = RegisterNotifier(pResource);
        if (FAILED(hr))
            return TraceHR(hr, 686);
        UnRegisterNotifier(m_pColorTransform);
        m_pColorTransform = pResource;
    }
    return S_OK;
}

// 0x7FF4E146604 CSlaveOffScreenRenderTarget::FindRenderParameter
MilVisualRenderParameter *CSlaveOffScreenRenderTarget::FindRenderParameter(UINT type) const
{
    for (UINT i = 0; i < m_renderParameters.GetCount(); i++)
    {
        if (m_renderParameters[i].type == type)
            return &m_renderParameters[i];
    }
    return nullptr;
}

// 0x7FF4E145D90 CSlaveOffScreenRenderTarget::AddRndrParam
HRESULT CSlaveOffScreenRenderTarget::AddRndrParam(const MilVisualRenderParameter *pParameter)
{
    MilVisualRenderParameter *pExisting = FindRenderParameter(pParameter->type);
    if (pExisting)
    {
        memcpy(pExisting, pParameter, sizeof(*pExisting));
        return S_OK;
    }
    HRESULT hr = m_renderParameters.Add(*pParameter);
    if (FAILED(hr))
        DoStackCapture(hr, 722);
    return hr;
}

// 0x7FF4E146638 CSlaveOffScreenRenderTarget::ProcessSetFilterList
HRESULT CSlaveOffScreenRenderTarget::ProcessSetFilterList(CMilSlaveHandleTable *pTable,
                                                          const MILCMD_METABITMAPRENDERTARGET_SETFILTERLIST *pCmd)
{
    HRESULT hr = S_OK;
    CMilVisualGroupDuce *pResource = nullptr;
    if (pCmd->hFilterList)
        pResource = static_cast<CMilVisualGroupDuce *>(pTable->GetResource(pCmd->hFilterList, TYPE_VISUALGROUP));
    if (pResource != m_pFilterList)
    {
        hr = RegisterNotifier(pResource);
        if (FAILED(hr))
        {
            DoStackCapture(hr, 1030);
        }
        else
        {
            UnRegisterNotifier(m_pFilterList);
            m_pFilterList = pResource;
        }
    }
    return hr;
}

// 0x7FF4E145F40 CSlaveOffScreenRenderTarget::CompleteCaptureResponse
// The surfaces' pixels (bitmaps side by side) as one PNG, after a header and the adapters' offsets.
HRESULT CSlaveOffScreenRenderTarget::CompleteCaptureResponse(IMilServerChannel *pChannel, UINT64 hSection,
                                                             HRESULT *phrCapture)
{
    UNREFERENCED_PARAMETER(hSection);
    HRESULT hr = S_OK;
    IRenderTargetInternal *pInternal = nullptr;
    IWICImagingFactory *pFactory = nullptr;
    IWICStream *pStream = nullptr;
    IWICBitmapEncoder *pEncoder = nullptr;
    IWICBitmapFrameEncode *pFrame = nullptr;
    IPropertyBag2 *pProperties = nullptr;
    void *pvPixels = nullptr;
    DWORD *pdwReply = nullptr;
    UINT cbReply = 0;
    UINT stride = 0;
    UINT cbTexture = 0;
    MIL_MESSAGE message;
    WICPixelFormatGUID pixelFormat = GUID_WICPixelFormat32bppBGRA;   // the binary's GUID_WICPixelFormat32bppARGB is this value
    MAGN_ADAPTERTEXTURES *pTextures = reinterpret_cast<MAGN_ADAPTERTEXTURES *>(m_params);
    UINT line = 0;

    memset(&message, 0, sizeof(message));
    message.type = static_cast<MilMessageClass::Enum>(17);
    *phrCapture = S_OK;

    if (!m_pTarget)
    {
        hr = MILERR_DISPLAYSTATEINVALID;
        line = 837;
        goto Failed;
    }

    if (pChannel->GetMarshalType() > 2)
    {
        hr = m_pTarget->QueryInterface(IID_IRenderTargetInternal, reinterpret_cast<void **>(&pInternal));
        if (FAILED(hr))
        {
            line = 843;
            goto Failed;
        }
        hr = HrCalcDWordAlignedScanlineStride(m_width, m_format, &stride);
        if (FAILED(hr))
        {
            line = 847;
            goto Failed;
        }
        hr = HrGetRequiredBufferSize(m_format, stride, m_width, m_height, &cbTexture);
        if (FAILED(hr))
        {
            line = 853;
            goto Failed;
        }
        UINT64 cbPixels64 = static_cast<UINT64>(cbTexture) * pTextures->cTextures;
        if (cbPixels64 > 0xFFFFFFFF)
        {
            hr = HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW);
            line = 856;
            goto Failed;
        }
        UINT cbPixels = static_cast<UINT>(cbPixels64);
        hr = WPF::HrAlloc(0, cbPixels, &pvPixels);
        if (FAILED(hr))
        {
            line = 859;
            goto Failed;
        }
        UINT cbTotal = cbPixels + 464;
        if (cbTotal < cbPixels)
        {
            hr = HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW);
            line = 862;
            goto Failed;
        }
        hr = WPF::HrAlloc(0, cbTotal, &pdwReply);
        if (FAILED(hr))
        {
            line = 865;
            goto Failed;
        }

        hr = pInternal->GetMetaRenderTarget()->CaptureBits(
            pTextures->cTextures, reinterpret_cast<MAGN_ADAPTERTEXTURE_OFFSET *>(pdwReply + 4), 208, cbTexture, stride,
            m_format, m_fHasAlpha, static_cast<ColorSpace>(m_colorSpace), static_cast<BYTE *>(pvPixels));
        if (FAILED(hr))
        {
            line = 878;
            goto Failed;
        }

        hr = WICCreateImagingFactory_Proxy(WINCODEC_SDK_VERSION1, &pFactory);
        if (FAILED(hr))
        {
            line = 883;
            goto Failed;
        }
        hr = pFactory->CreateStream(&pStream);
        if (FAILED(hr))
        {
            line = 884;
            goto Failed;
        }
        hr = pStream->InitializeFromMemory(reinterpret_cast<BYTE *>(pdwReply + 52), cbTotal - 208);
        if (FAILED(hr))
        {
            line = 885;
            goto Failed;
        }
        hr = pFactory->CreateEncoder(GUID_ContainerFormatPng, nullptr, &pEncoder);
        if (FAILED(hr))
        {
            line = 886;
            goto Failed;
        }
        hr = pEncoder->Initialize(pStream, WICBitmapEncoderNoCache);
        if (FAILED(hr))
        {
            line = 887;
            goto Failed;
        }
        hr = pEncoder->CreateNewFrame(&pFrame, &pProperties);
        if (FAILED(hr))
        {
            line = 888;
            goto Failed;
        }
        hr = pFrame->Initialize(pProperties);
        if (FAILED(hr))
        {
            line = 889;
            goto Failed;
        }
        hr = pFrame->SetSize(pTextures->cTextures * m_width, m_height);
        if (FAILED(hr))
        {
            line = 890;
            goto Failed;
        }
        hr = pFrame->SetPixelFormat(&pixelFormat);
        if (FAILED(hr))
        {
            line = 891;
            goto Failed;
        }
        hr = pFrame->WritePixels(m_height, stride * pTextures->cTextures, cbPixels, static_cast<BYTE *>(pvPixels));
        if (FAILED(hr))
        {
            line = 895;
            goto Failed;
        }
        hr = pFrame->Commit();
        if (FAILED(hr))
        {
            line = 896;
            goto Failed;
        }
        hr = pEncoder->Commit();
        if (FAILED(hr))
        {
            line = 897;
            goto Failed;
        }
        LARGE_INTEGER zero;
        ULARGE_INTEGER position;
        zero.QuadPart = 0;
        hr = pStream->Seek(zero, STREAM_SEEK_CUR, &position);
        if (FAILED(hr))
        {
            line = 900;
            goto Failed;
        }
        cbReply = position.LowPart + 208;
        if (cbReply < position.LowPart)
        {
            hr = HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW);
            line = 901;
            goto Failed;
        }
        pdwReply[0] = pTextures->cTextures;
        pdwReply[1] = m_format;
        pdwReply[2] = m_width;
        pdwReply[3] = m_height;
    }

    message.reply.hr = hr;
    message.reply.cbData = cbReply;
    message.reply.pvData = pdwReply;
    hr = pChannel->PostMessageToChannel(&message);
    if (FAILED(hr))
    {
        line = 923;
        goto Failed;
    }
    goto Cleanup;

Failed:
    DoStackCapture(hr, line);
    *phrCapture = hr;
    message.reply.hr = hr;
    message.reply.pvData = nullptr;
    message.reply.cbData = 0;
    {
        HRESULT hrPost = pChannel->PostMessageToChannel(&message);
        if (FAILED(hrPost))
            DoStackCapture(hrPost, 938);
    }
    hr = S_OK;

Cleanup:
    ETW_EVENT(Template_xxq, EVTDESC_ETWGUID_METABITMAPRENDERTARGET_CAPTUREBITS_Stop, m_hwnd, hSection, *phrCapture);
    if (pProperties)
        pProperties->Release();
    if (pFrame)
        pFrame->Release();
    if (pEncoder)
        pEncoder->Release();
    if (pStream)
        pStream->Release();
    if (pFactory)
        pFactory->Release();
    if (pInternal)
        pInternal->Release();
    GpFree(pvPixels);
    GpFree(pdwReply);
    m_fInvalid = false;
    return hr;
}

// 0x7FF4E145E54 CSlaveOffScreenRenderTarget::CaptureResponseFailure
HRESULT CSlaveOffScreenRenderTarget::CaptureResponseFailure(IMilServerChannel *pChannel, UINT64 hSection, HRESULT hrFailure)
{
    MIL_MESSAGE message;
    m_fInvalid = false;
    memset(&message, 0, sizeof(message));
    message.type = static_cast<MilMessageClass::Enum>(17);
    message.reply.hr = hrFailure;
    HRESULT hr = pChannel->PostMessageToChannel(&message);
    if (FAILED(hr))
        DoStackCapture(hr, 780);
    else
        ETW_EVENT(Template_xxq, EVTDESC_ETWGUID_METABITMAPRENDERTARGET_CAPTUREBITS_Stop, m_hwnd, hSection, hrFailure);
    return hr;
}

// ---- PORT10: OpenDWM's slicer (docs/magnifier-plan.md §8) ------------------------------------------------------------
// 10240's CMagnifierRenderTarget keeps it; Windows 7 has none. Only 10240's kernel asks for one (OpenDWM's message
// 0x4F000017 from dwm.exe's translator, then udwm's MilCmdMetaBitmapRenderTargetSetSlicer).

// 10240's 0x1800ED54C CMagnifierRenderTarget::ProcessSetSlicer: the rectangle, the slice count and the frames between;
// it runs from the next presented frame. The slices taken so far are kept (only new textures start the count again).
HRESULT CSlaveOffScreenRenderTarget::ProcessSetSlicer(CMilSlaveHandleTable *pTable,
                                                      const MILCMD_METABITMAPRENDERTARGET_SETSLICER *pCmd)
{
    UNREFERENCED_PARAMETER(pTable);
    m_slicer.rcSource = pCmd->rcSource;
    m_slicer.cSlices = pCmd->cSlices;
    m_slicer.cFramesBetween = pCmd->cFramesBetween;
    m_slicer.fRunning = true;
    return S_OK;
}

// 10240's 0x1800EE340 CMagnifierRenderTarget::StopSlicer: stops it; its result, and the slices it took.
HRESULT CSlaveOffScreenRenderTarget::StopSlicer(UINT *pcSlices)
{
    m_slicer.fRunning = false;
    m_slicer.cFramesWaited = 0;
    *pcSlices = m_slicer.iSlice;
    return m_slicer.hr;
}

// New textures (10240's 0x1800ED66C CMagnifierRenderTarget::ProcessUpdate): stopped, and no slice taken yet.
void CSlaveOffScreenRenderTarget::ResetSlicer()
{
    m_slicer.fRunning = false;
    m_slicer.cFramesWaited = 0;
    m_slicer.iSlice = 0;
    m_slicer.hr = S_OK;
}

// 10240's 0x1800ED120 CMagnifierRenderTarget::NotifyInvalidDisplaySet: a display change fails a running slicer.
HRESULT CSlaveOffScreenRenderTarget::NotifyInvalidDisplaySet()
{
    if (m_slicer.fRunning)
        m_slicer.hr = MILERR_DISPLAYSTATEINVALID;
    return S_OK;
}

// 10240's 0x1800EE130 CMagnifierRenderTarget::Slice: cells of cx by cy, row by row: x = cx * (i mod n),
// y = cy * (i div n), with n = cxTexture / cx. (10240's kernel lets no rectangle wider than the texture through; here
// such a slicer fails instead of dividing by zero.)
bool CSlaveOffScreenRenderTarget::GetSliceCell(UINT iSlice, UINT cx, UINT cy, UINT cxTexture, POINT *pptCell)
{
    if (!cx || !cy || cx > cxTexture)
        return false;
    UINT cPerRow = cxTexture / cx;
    pptCell->x = static_cast<LONG>(cx * (iSlice % cPerRow));
    pptCell->y = static_cast<LONG>(cy * (iSlice / cPerRow));
    return true;
}

// 10240's 0x1800ED280 CMagnifierRenderTarget::Present and 0x1800EE130 Slice. CRenderTargetManager::Present calls it
// after the displays have presented a frame: once the frames between have passed, the next slice goes into its cell.
// After the last slice, or a failure, the slicer stops. The frame's present never fails for it: the result is the
// slicer's, for StopSlicer.
HRESULT CSlaveOffScreenRenderTarget::Present()
{
    if (!m_slicer.fRunning)
        return S_OK;
    if (SUCCEEDED(m_slicer.hr) && m_slicer.iSlice < m_slicer.cSlices)
    {
        if (m_slicer.cFramesWaited < m_slicer.cFramesBetween)
        {
            m_slicer.cFramesWaited++;
        }
        else
        {
            const RECT &rc = m_slicer.rcSource;
            POINT ptCell;
            HRESULT hr = E_INVALIDARG;
            if (rc.right > rc.left && rc.bottom > rc.top &&
                GetSliceCell(m_slicer.iSlice, static_cast<UINT>(rc.right - rc.left), static_cast<UINT>(rc.bottom - rc.top),
                             m_width, &ptCell))
                hr = Slice(ptCell);
            if (SUCCEEDED(hr))
            {
                m_slicer.iSlice++;
                m_slicer.cFramesWaited = 0;
            }
            else
            {
                DoStackCapture(hr, 1280);
                m_slicer.hr = hr;
            }
        }
    }
    if (FAILED(m_slicer.hr) || m_slicer.iSlice >= m_slicer.cSlices)
        m_slicer.fRunning = false;
    return S_OK;
}

// 10240's 0x1800EE260 CMagnifierRenderTarget::SliceRect: the rectangle of the desktop target, as just presented, into
// each display's texture at the cell (CMetaBitmapRenderTarget::SliceFrom). Without a desktop target the displays are
// gone: MILERR_DISPLAYSTATEINVALID, as 10240's.
HRESULT CSlaveOffScreenRenderTarget::Slice(POINT ptCell)
{
    CSlaveHWndRenderTarget *pDesktop = m_pComposition->GetDesktopTargetNoAddRef();
    if (!pDesktop)
        return MILERR_DISPLAYSTATEINVALID;
    HRESULT hr = S_OK;
    if (!m_pTarget)
    {
        hr = CreateInternal(pDesktop);
        if (FAILED(hr))
            return TraceHR(hr, 1300);
    }
    IRenderTargetInternal *pDesktopInternal = nullptr;
    IRenderTargetInternal *pTargetInternal = nullptr;
    hr = pDesktop->GetRenderInterface(false, &pDesktopInternal);
    if (SUCCEEDED(hr))
        hr = m_pTarget->QueryInterface(IID_IRenderTargetInternal, reinterpret_cast<void **>(&pTargetInternal));
    if (SUCCEEDED(hr))
    {
        CMetaBitmapRenderTarget *pBitmap = static_cast<CMetaBitmapRenderTarget *>(pTargetInternal->GetMetaRenderTarget());
        hr = pBitmap->SliceFrom(pDesktopInternal->GetMetaRenderTarget(), m_slicer.rcSource, ptCell);
    }
    if (FAILED(hr))
        DoStackCapture(hr, 1310);
    if (pTargetInternal)
        pTargetInternal->Release();
    if (pDesktopInternal)
        pDesktopInternal->Release();
    return hr;
}

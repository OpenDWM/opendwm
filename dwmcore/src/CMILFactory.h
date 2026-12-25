#pragma once

// docs/CMILFactory.md: the factory MILCreateFactory hands out (IMILCoreFactory): holds the WIC imaging factory and a
// reference on the D3D device manager, and answers the graphics acceleration caps of the current display set.

#include "CMILCOMBase.h"
#include "CCriticalSection.h"

struct IWICImagingFactory;
struct IMILRenderTargetHWND;
namespace MilWindowLayerType { enum Enum; }

// 36 bytes (CDisplaySet::sc_NoAccelerationCaps is all zero). Names (WPF); the two at +0x18 and +0x1C are set to 1 by
// CDisplay::ReadGraphicsAccelerationCaps whether or not the adapter was found.
struct MilGraphicsAccelerationCaps
{
    int TierValue;                  // +0x00
    int fHasWDDMSupport;            // +0x04
    UINT PixelShaderVersion;        // +0x08
    UINT VertexShaderVersion;       // +0x0C
    UINT MaxTextureWidth;           // +0x10
    UINT MaxTextureHeight;          // +0x14
    int fWindowCompatibleMode;      // +0x18
    int fReserved1C;                // +0x1C
    UINT BitsPerPixel;              // +0x20 from CDisplay::ReadMode
};
static_assert(sizeof(MilGraphicsAccelerationCaps) == 0x24, "MilGraphicsAccelerationCaps layout");

// {1D52198E-A19C-467A-8F96-C145EA15EC1D} (0x7FF4E182140)
extern const IID IID_IMILCoreFactory;

struct IMILCoreFactory : public IUnknown
{
    virtual void STDMETHODCALLTYPE QueryCurrentGraphicsAccelerationCaps(bool fReturnCommonMinimum, ULONG *pTier,
                                                                        MilGraphicsAccelerationCaps *pCaps) = 0;
};

class CMILFactory : public IMILCoreFactory, public CMILCOMBase
{
public:
    static HRESULT Create(CMILFactory **ppFactory);

    // Vtable 0x7FF4E176458 (IMILCoreFactory, primary), 0x7FF4E17FA90 (CMILCOMBase).
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void **ppv) override;
    ULONG STDMETHODCALLTYPE AddRef() override;
    ULONG STDMETHODCALLTYPE Release() override;
    void STDMETHODCALLTYPE QueryCurrentGraphicsAccelerationCaps(bool fReturnCommonMinimum, ULONG *pTier,
                                                                MilGraphicsAccelerationCaps *pCaps) override;
    HRESULT HrFindInterface(REFIID riid, void **ppv) override;

    HRESULT CreateDesktopRenderTarget(const GUID &guidKey, HWND hwnd, MilWindowLayerType::Enum windowLayerType, DWORD dwFlags,
                                      IMILRenderTargetHWND **ppRenderTarget);

    DECLARE_PROCESS_HEAP_DELETE

    CMILFactory();                  // (protected in the original; Create is the factory)
    ~CMILFactory() override;

protected:
    HRESULT Init();

public:
    CCriticalSection m_lock;                // +0x18 (flag at +0x40)
    IWICImagingFactory *m_pWICFactory;      // +0x48
};
static_assert(offsetof(CMILFactory, m_lock) == 0x18, "CMILFactory layout");
static_assert(offsetof(CMILFactory, m_pWICFactory) == 0x48, "CMILFactory layout");
static_assert(sizeof(CMILFactory) == 0x50, "CMILFactory layout");

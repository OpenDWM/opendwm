#pragma once

// PORT10: Desktop Duplication (DXGI's IDXGIOutput1::DuplicateOutput; docs/win10-plan.md §6, 2026-11-25). From Windows 8
// on, the kernel does not read the screen for a duplication: it hands its clients the frames the DWM presents to it.
// 10240's, read from its binaries:
//   - dxgi's CDXGIOutputDuplication::Initialize (0x1800341A8) creates the kernel's duplication
//     (D3DKMTCreateOutputDupl), then calls DCompositionEnableDDASupport, which makes win32kbase put a
//     PARTITION_FORCERENDER on the DWM's DirectComposition system channel (CSystemChannel::ForceRender 0x1C00D6B38):
//     the DWM renders a full frame.
//   - 10240's dwmcore asks each display's output whether a client duplicates it (IDXGIOutputDWM::HasDDAClient, dxgi
//     0x180008620: D3DKMTQueryAdapterInfo KMTQAITYPE_OUTPUTDUPLCONTEXTSCOUNT) and, while one does, renders the desktop
//     into a swap chain of IDXGIFactoryDWM2::CreateSwapChainDDA as well (CHwndRenderTargetDDA, CDWMSwapChainDDA).
//   - That chain's presents carry D3DKMT_PRESENTFLAGS.PresentDDA (dxgi CDXGISwapChain::PresentImplCore), which d3d11's
//     present callback (NDXGI::CDevice::PresentCB 0x180062470) sends to D3DKMTOutputDuplPresent rather than
//     D3DKMTPresent: the frame, with its dirty rectangles, reaches the clients' AcquireNextFrame. A D3D10.1 device,
//     ours, presents through d3d11's callbacks too (d3d10_1core opens its adapter through d3d11.dll).
//
// Ours copies rather than renders twice: each frame's changed rectangles of the display's back buffer go to the chain,
// with those rectangles as the present's dirty rectangles. The client sees what the display shows, as 10240's clients
// do. The DWM's half of the kernel's request, the full frame, is the decoder's (PARTITION_FORCERENDER, DComp10240.inl).
//
// The interfaces are dxgi's private ones; their IIDs and slots were verified on 10240 and 19041-19045 dxgi, and
// Create enables duplication on build 8102 (Windows 8 Developer Preview) and up. Windows 7's kernel has none.

#include <windows.h>
#include <dxgi.h>
#include <d3d10_1.h>
#include "WPF.h"

class CD3DDeviceLevel1;
class CD3DSurface;
struct IDXGIOutputDWM;
struct IDXGISwapChainDWM1;

// The duplication of one display's output, owned by the display's target (CHwDisplayRenderTarget).
class DesktopDuplication
{
public:
    DECLARE_PROCESS_HEAP_DELETE

    // nullptr on a build without a duplication, or for an output without dxgi's DWM interface.
    static DesktopDuplication *Create(IDXGIOutput *pOutput);
    ~DesktopDuplication();

    // The display's frame, in its back buffer before the display presents it, with the rectangles that changed since
    // the last one: to the kernel while a client duplicates the output. Under the device's lock.
    void Present(CD3DDeviceLevel1 *pDevice, CD3DSurface *pBackBuffer, const RECT *prgDirty, UINT cDirty);

private:
    DesktopDuplication(IDXGIOutput *pOutput, IDXGIOutputDWM *pOutputDWM);
    HRESULT CreateChain(CD3DDeviceLevel1 *pDevice, const D3D10_TEXTURE2D_DESC &desc);
    void ReleaseChain();

    IDXGIOutput *m_pOutput;             // a reference
    IDXGIOutputDWM *m_pOutputDWM;       // the same output's
    IDXGISwapChainDWM1 *m_pChain;       // while a client duplicates the output
    ID3D10Texture2D *m_pBuffer;         // the chain's buffer
    bool m_fChainFailed;                // no chain could be made for the client: none is tried until it leaves
};

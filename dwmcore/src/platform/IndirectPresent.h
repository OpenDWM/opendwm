#pragma once

// PORT10: presenting to an indirect display on 19041-19045 (../../docs/rdp-plan.md §8.4, §8.8 2026-12-22). An indirect
// display's driver (IddCx: the WDDM remote display RdpIdd, USB, wireless and virtual monitors) gets each frame with its
// changed rectangles (IDDCX_METADATA +0x8, their count), and RdpIdd sends the client only those, after the whole of a
// swapchain's first frame (RdpIdd 2.31 CRdpSurface::UpdateMoveAndDirtyLists 0x180026A14, CRdpIdMonitor's frame loop).
// Windows 7's IDXGISwapChainDWM::Present has no rectangles, so 19041's dxgi reports none and the client keeps the first
// frame. 19041's DWM chain (dxgi CDXGISwapChainDWMLegacy, a tear-off that answers Windows 7's IDXGISwapChainDWM
// {f69f223b-45d3-4aa0-98c8-c40c2b231029} and IDXGISwapChainDWM1 with one vtable) has PresentDWM at +0x80, which carries
// them (dxgi CDXGISwapChain::PresentDWM 0x180015D20). Windows 7 and 10240 have no indirect displays.

#include <windows.h>
#include <unknwn.h>
#include <stddef.h>

namespace Platform
{
// 19041 dxgi's IDXGISwapChainDWM1 as far as dwmcore calls it: Windows 7's IDXGISwapChainDWM slots (+0x00-+0x78), then
// PresentDWM(SyncInterval, Flags, cDirty, prgDirty, cScroll, prgScroll, pResource, uLast). uLast goes to the present's
// arguments at +0xC, which every other entry point leaves 0 (SPresentArgsCore's constructor, 0x18001BCD0).
struct IDXGISwapChainDWM1;
struct IDXGISwapChainDWM1Vtbl
{
    HRESULT(STDMETHODCALLTYPE *QueryInterface)(IDXGISwapChainDWM1 *This, REFIID riid, void **ppv);
    ULONG(STDMETHODCALLTYPE *AddRef)(IDXGISwapChainDWM1 *This);
    ULONG(STDMETHODCALLTYPE *Release)(IDXGISwapChainDWM1 *This);
    void *rgpfn18[13];      // +0x18-+0x78 IDXGIObject, IDXGIDeviceSubObject and Windows 7's IDXGISwapChainDWM
    HRESULT(STDMETHODCALLTYPE *PresentDWM)(IDXGISwapChainDWM1 *This, UINT uSyncInterval, UINT uFlags, UINT cDirty,
                                           const RECT *prgDirty, UINT cScroll, const void *prgScroll,
                                           IUnknown *pResource, UINT uLast);       // +0x80
};
struct IDXGISwapChainDWM1
{
    const IDXGISwapChainDWM1Vtbl *lpVtbl;
};
static_assert(offsetof(IDXGISwapChainDWM1Vtbl, PresentDWM) == 0x80, "IDXGISwapChainDWM1 layout");
// {fc4f7700-8c88-43fb-aa4f-44c4a584dc19}: the interface 19041's dwmcore makes its output chains with
// (CD3DDevice::CreateLegacySwapChain 0x180025394); 19041's dxgi has it, 10240's and Windows 7's do not.
extern const IID IID_IDXGISwapChainDWM1;

// pChain's IDXGISwapChainDWM1 (a reference the caller releases) when the chain is an indirect display's on 19041-19045;
// nullptr elsewhere, and when the chain does not answer it.
IDXGISwapChainDWM1 *QueryIndirectPresenter(IUnknown *pChain, bool fIndirectDisplay);

// Presents through it with the frame's changed rectangles, in the buffer's coordinates (none when nothing changed).
HRESULT PresentIndirect(IDXGISwapChainDWM1 *pPresenter, UINT uSyncInterval, UINT uFlags, const RECT *prgDirty,
                        UINT cDirty);
}

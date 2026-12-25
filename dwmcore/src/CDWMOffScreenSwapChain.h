#pragma once

// docs/CDWMOffScreenSwapChain.md: the swap chain of a remote session's display (OpenDWM's, after 10240's
// CDWMOffScreenSwapChain). The desktop is rendered into textures of its own; each present copies the rectangles that
// changed into a section that rdsdwmdr shares, and rdsdwmdr copies them into the remote display
// (IDWMRemotingIndirect::UpdateSurface). rdsdwmdr's sync thread stands in for the output's vertical blank.

#include "CSwapChainBase.h"
#include "RemotingIndirect.h"

class CD3DDeviceLevel1;

class CDWMOffScreenSwapChain : public CSwapChainBase
{
public:
    DECLARE_PROCESS_HEAP_DELETE

    // A chain of desc's size, format and buffer count (one, or two for a flip, of which the second is the front
    // buffer) for the remote display pszDevice (a CDisplay::IsRemoteOutput display's name, \\.\DISPLAYn).
    static HRESULT Create(CD3DResourceManager *pManager, CD3DDeviceLevel1 *pDevice, const DXGI_SWAP_CHAIN_DESC &desc,
                          PCWSTR pszDevice, CDWMOffScreenSwapChain **ppSwapChain);

    HRESULT GetBuffer(UINT uBuffer, UINT *pUsage, ID3D10Texture2D **ppTexture) override;
    HRESULT PresentInternal(UINT uSyncInterval, UINT uFlags) override;
    void ReleaseD3DResourcesInternal() override;
    HRESULT GetFrameStatisticsInternal(DXGI_FRAME_STATISTICS *pStats) override;
    HRESULT GetLastPresentCountInternal(UINT *pCount) override;
    void SetDirtyRects(const RECT *prgDirty, UINT cDirty) override;
    HRESULT WaitForVBlank() override;

protected:
    CDWMOffScreenSwapChain(DXGI_SWAP_CHAIN_DESC &desc, ID3D10Device1 *pD3DDevice);
    ~CDWMOffScreenSwapChain() override;

private:
    HRESULT InitBuffers(PCWSTR pszDevice);
    HRESULT CopyToSection(const RECT *prgRects, UINT cRects);
    void ReleaseAll();

    IDWMRemotingIndirect *Indirect() const { return static_cast<IDWMRemotingIndirect *>(m_pSwapChainObject); }

    ID3D10Device1 *m_pD3DDevice;            // a reference
    ID3D10Texture2D *m_rgpTextures[2];      // buffer 0 is drawn into; with two, the second is the front buffer
    ID3D10Texture2D *m_pStaging;            // the changed rectangles on their way to the section
    HANDLE m_hSection;                      // 4 * width * height bytes, top-down rows; rdsdwmdr has a duplicate
    BYTE *m_pbSection;                      // its view
    DynArray<RECT> m_rgDirty;               // SetDirtyRects's, until the present
    bool m_fWholeFrame;                     // the next present sends the whole buffer (the first one does)
};

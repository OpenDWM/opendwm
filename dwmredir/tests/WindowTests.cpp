// The window manager on our side, with fake imports and a fake client: OpenDWM's own messages and attributes (the
// Windows 10 port's), each test with its own expectations. Events (Events.h) go through the real gateway, and every MIL command,
// handle operation, commit, system call and client notification goes into one ordered trace (Fakes.h) that the tests read.
// The fake client calls the channel getters where udwm does (../udwm/docs/CWindowList.md).

#include <windows.h>
#include <initializer_list>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "CMilWindowContext.h"
#include "CMilWindowManager.h"
#include "CRedirectionInfo.h"
#include "CWin32Redirection.h"
#include "Exports.h"
#include "Fakes.h"
#include "Globals.h"
#include "Instrumentation.h"
#include "LpcTypes.h"
#include "Detour.h"
#include "RedirectionCommands.h"
#include "Events.h"
#include "Test.h"

using Fakes::Scoped;
using namespace Events;

namespace
{
    MIL_CHANNEL__ *const c_pClientChannel = reinterpret_cast<MIL_CHANNEL__ *>(0x11110000);
    MIL_CHANNEL__ *const c_pOwnChannel = reinterpret_cast<MIL_CHANNEL__ *>(0x22220000);
    HMIL_CONNECTION__ *const c_hConnection = reinterpret_cast<HMIL_CONNECTION__ *>(0x33330000);
    const DWORD c_dwThisProcess = 0x1234;
    const SHORT c_typeKernelDatagram = -32765;
    const SHORT c_typeUserRequest = 1;
    const SHORT c_typeUserDatagram = 3;

    const SIZE_T c_cbManager = 0x220;

    UINT s_cRegions;
    // What IsWindow and IsWindowInDestroy say of every window: mixed from the window and the call (the default), alive, or
    // being destroyed, still a window (DCompTargets.inc). Each call is counted either way, so the other fakes' answers
    // do not move with the state.
    enum class WindowState { Mixed, Alive, Destroying };
    WindowState s_windowState;
    UINT s_hNext;
    UINT_PTR s_uRegionNext;
    DWORD s_dwCompositionSeed;

    void Hex(char *psz, size_t cch, const void *pv, UINT cb)
    {
        const BYTE *pb = static_cast<const BYTE *>(pv);
        for (UINT i = 0; i < cb && (i + 1) * 2 < cch; ++i)
            sprintf_s(psz + i * 2, 3, "%02X", pb[i]);
        if (!cb)
            psz[0] = 0;
    }

    // ---- dwmcore ----------------------------------------------------------------------------------------------------------------

    HRESULT FakeSendCommand(void *pv, UINT cb, MIL_CHANNEL__ *p)
    {
        char sz[256];
        Hex(sz, sizeof(sz), pv, cb);
        Fakes::Add("SendCommand %p %s", p, sz);
        return S_OK;
    }

    HRESULT FakeGetMarshalType(MIL_CHANNEL__ *, MilMarshalType::Enum *pType)
    {
        *pType = MilMarshalType::SameThread;
        return S_OK;
    }

    HRESULT FakeCommit(MIL_CHANNEL__ *p)
    {
        Fakes::Add("Commit %p", p);
        return S_OK;
    }

    HRESULT FakeSetBroadcast(MIL_CHANNEL__ *p, bool f)
    {
        Fakes::Add("SetReceiveBroadcastMessages %p %d", p, f);
        return S_OK;
    }

    HRESULT FakeCreateChannel(HMIL_CONNECTION__ *, MIL_CHANNEL__ *pParent, MIL_CHANNEL__ **pp)
    {
        Fakes::Add("CreateChannel %p", pParent);
        *pp = c_pOwnChannel;
        return S_OK;
    }

    HRESULT FakeDestroyChannel(MIL_CHANNEL__ *p)
    {
        Fakes::Add("DestroyChannel %p", p);
        return S_OK;
    }

    HRESULT FakeCreateOrAddRef(MIL_CHANNEL__ *p, MIL_RESOURCE_TYPE type, HMIL_RESOURCE *ph)
    {
        Fakes::Add("CreateOrAddRef %p %d 0x%X", p, type, *ph);
        if (!*ph)
            *ph = s_hNext++;
        return S_OK;
    }

    HRESULT FakeReleaseResource(MIL_CHANNEL__ *p, HMIL_RESOURCE h, int *pfDeleted)
    {
        Fakes::Add("Release %p 0x%X", p, h);
        if (pfDeleted)
            *pfDeleted = 1;
        return S_OK;
    }

    HRESULT FakeBeginCommand(MIL_CHANNEL__ *p, void *pv, UINT cb, UINT cbExtra)
    {
        char sz[256];
        Hex(sz, sizeof(sz), pv, cb);
        Fakes::Add("BeginCommand %p %s extra=%u", p, sz, cbExtra);
        return S_OK;
    }

    HRESULT FakeAppend(MIL_CHANNEL__ *p, void *pv, UINT cb)
    {
        char sz[4096];
        Hex(sz, sizeof(sz), pv, cb);
        Fakes::Add("Append %p %s", p, sz);
        return S_OK;
    }

    HRESULT FakeEndCommand(MIL_CHANNEL__ *p)
    {
        Fakes::Add("EndCommand %p", p);
        return S_OK;
    }

    ULONG FakeTransportAddRef(HMIL_CONNECTION__ *)
    {
        return 2;
    }

    ULONG FakeTransportRelease(HMIL_CONNECTION__ *)
    {
        return 1;
    }

    // ---- user32, gdi32, the rest ----------------------------------------------------------------------------------------------------

    // Each bit and value depends on the handle and the seed, so that windows differ.
    BOOL WINAPI FakeGetWindowCompositionInfo(HWND hwnd, void *pv)
    {
        Fakes::Add("GetWindowCompositionInfo %p", hwnd);
        const DWORD dwHash = (static_cast<DWORD>(reinterpret_cast<UINT_PTR>(hwnd)) * 2654435761u) ^ s_dwCompositionSeed;
        WINDOW_COMPOSITION_INFO *pInfo = static_cast<WINDOW_COMPOSITION_INFO *>(pv);
        memset(pInfo, 0, sizeof(*pInfo));
        pInfo->dwFlags = (dwHash >> 8) & 0x3FF & (dwHash >> 18);
        pInfo->ncRenderingPolicy = (dwHash >> 4) % 3;
        pInfo->flip3dPolicy = static_cast<FLIP3DRENDERPOLICY>((dwHash >> 6) % 3);
        return TRUE;
    }

    BOOL WINAPI FakeGetWindowCompositionAttribute(HWND hwnd, void *pv)
    {
        struct Data
        {
            DWORD dwAttribute;
            DWORD *pdwValue;
            DWORD cb;
        } *pData = static_cast<Data *>(pv);
        Fakes::Add("GetWindowCompositionAttribute %p %u %u", hwnd, pData->dwAttribute, pData->cb);
        *pData->pdwValue = (static_cast<DWORD>(reinterpret_cast<UINT_PTR>(hwnd)) ^ s_dwCompositionSeed) & 1;
        return TRUE;
    }

    BOOL WINAPI FakePostMessageW(HWND hwnd, UINT message, WPARAM w, LPARAM l)
    {
        Fakes::Add("PostMessage %p 0x%X %Iu %Id", hwnd, message, w, l);
        return TRUE;
    }

    BOOL WINAPI FakeDeleteObject(HGDIOBJ h)
    {
        Fakes::Add("DeleteObject %p", h);
        return TRUE;
    }

    HRGN WINAPI FakeCreateRectRgn(int a, int b, int c, int d)
    {
        Fakes::Add("CreateRectRgn %d %d %d %d", a, b, c, d);
        return reinterpret_cast<HRGN>(s_uRegionNext++);
    }

    int WINAPI FakeCombineRgn(HRGN a, HRGN b, HRGN c, int mode)
    {
        Fakes::Add("CombineRgn %p %p %p %d", a, b, c, mode);
        return SIMPLEREGION;
    }

    HRGN WINAPI FakeExtCreateRegion(const XFORM *px, DWORD cb, const RGNDATA *pData)
    {
        Fakes::Add("ExtCreateRegion %d %u %u", px != nullptr, cb, pData->rdh.nCount);
        return reinterpret_cast<HRGN>(s_uRegionNext++);
    }

    // ---- regions, rectangles and the window manager, from the handle and the seed ---------------------------------------------------

    UINT Mix(UINT_PTR u, UINT uSalt)
    {
        return ((static_cast<DWORD>(u) + uSalt) * 2654435761u ^ s_dwCompositionSeed) >> 13;
    }

    int WINAPI FakeGetWindowRgnEx(HWND hwnd, HRGN hrgn, UINT uFlags)
    {
        Fakes::Add("GetWindowRgnEx %p %p %u", hwnd, hrgn, uFlags);
        static const int c_rg[] = {ERROR, ERROR, ERROR, NULLREGION, SIMPLEREGION, SIMPLEREGION, COMPLEXREGION, SIMPLEREGION};
        return c_rg[Mix(reinterpret_cast<UINT_PTR>(hwnd), s_cRegions++) % ARRAYSIZE(c_rg)];
    }

    DWORD WINAPI FakeGetRegionData(HRGN hrgn, DWORD cb, RGNDATA *pData)
    {
        Fakes::Add("GetRegionData %p %u", hrgn, cb);
        const UINT uHash = Mix(reinterpret_cast<UINT_PTR>(hrgn), 3);
        const UINT cRects = uHash % 4;
        const DWORD cbNeeded = sizeof(RGNDATAHEADER) + cRects * sizeof(RECT);
        if (!pData)
            return cbNeeded;
        memset(pData, 0, cb);
        pData->rdh.dwSize = sizeof(RGNDATAHEADER);
        pData->rdh.iType = RDH_RECTANGLES;
        pData->rdh.nCount = cRects;
        RECT *prc = reinterpret_cast<RECT *>(pData->Buffer);
        for (UINT i = 0; i < cRects; ++i)
        {
            // One rectangle at the origin is often the whole window, as the sizes are those of the generator.
            prc[i].left = i * 30;
            prc[i].top = i * 20;
            prc[i].right = prc[i].left + 100 * (1 + (uHash >> 2) % 4);
            prc[i].bottom = prc[i].top + 100 * (1 + (uHash >> 4) % 4);
        }
        return cbNeeded;
    }

    int WINAPI FakeGetRgnBox(HRGN hrgn, RECT *prc)
    {
        Fakes::Add("GetRgnBox %p", hrgn);
        SetRectEmpty(prc);
        return Mix(reinterpret_cast<UINT_PTR>(hrgn), 5) % 4 ? SIMPLEREGION : NULLREGION;
    }

    int WINAPI FakeOffsetRgn(HRGN hrgn, int x, int y)
    {
        Fakes::Add("OffsetRgn %p %d %d", hrgn, x, y);
        return SIMPLEREGION;
    }

    int WINAPI FakeGetRandomRgn(HDC hdc, HRGN hrgn, INT i)
    {
        Fakes::Add("GetRandomRgn %p %p %d", hdc, hrgn, i);
        const UINT u = Mix(reinterpret_cast<UINT_PTR>(hrgn), 7) % 6;
        return u == 0 ? 0 : u == 1 ? -1 : 1;
    }

    HRGN WINAPI FakeCreateRectRgnIndirect(const RECT *prc)
    {
        Fakes::Add("CreateRectRgnIndirect %d %d %d %d", prc->left, prc->top, prc->right, prc->bottom);
        return reinterpret_cast<HRGN>(s_uRegionNext++);
    }

    BOOL WINAPI FakeGetWindowRect(HWND hwnd, RECT *prc)
    {
        Fakes::Add("GetWindowRect %p", hwnd);
        const UINT u = Mix(reinterpret_cast<UINT_PTR>(hwnd), 11);
        prc->left = 100 * (u % 4);
        prc->top = 100 * ((u >> 2) % 4);
        prc->right = prc->left + 100 * (1 + (u >> 4) % 4);
        prc->bottom = prc->top + 100 * (1 + (u >> 6) % 4);
        return TRUE;
    }

    BOOL WINAPI FakeGetClientRect(HWND hwnd, RECT *prc)
    {
        Fakes::Add("GetClientRect %p", hwnd);
        const UINT u = Mix(reinterpret_cast<UINT_PTR>(hwnd), 13);
        prc->left = 0;
        prc->top = 0;
        prc->right = 100 * (1 + u % 4);
        prc->bottom = 100 * (1 + (u >> 2) % 4);
        return TRUE;
    }

    int WINAPI FakeMapWindowPoints(HWND hwnd, HWND hwndTo, POINT *ppt, UINT c)
    {
        Fakes::Add("MapWindowPoints %p %p %u", hwnd, hwndTo, c);
        const UINT u = Mix(reinterpret_cast<UINT_PTR>(hwnd), 17);
        for (UINT i = 0; i < c; ++i)
        {
            ppt[i].x += 8 * (u % 4);
            ppt[i].y += 8 * ((u >> 2) % 4);
        }
        return 0;
    }

    HDC WINAPI FakeGetDC(HWND hwnd)
    {
        Fakes::Add("GetDC %p", hwnd);
        return Mix(reinterpret_cast<UINT_PTR>(hwnd), s_cRegions++) % 16 ? reinterpret_cast<HDC>(0xDC00) : nullptr;
    }

    int WINAPI FakeReleaseDC(HWND hwnd, HDC hdc)
    {
        Fakes::Add("ReleaseDC %p %p", hwnd, hdc);
        return 1;
    }

    BOOL WINAPI FakeIsWindow(HWND hwnd)
    {
        Fakes::Add("IsWindow %p", hwnd);
        const BOOL fMixed = Mix(reinterpret_cast<UINT_PTR>(hwnd), s_cRegions++) % 12 != 0;
        return s_windowState == WindowState::Mixed ? fMixed : TRUE;
    }

    BOOL WINAPI FakeIsWindowInDestroy(HWND hwnd)
    {
        Fakes::Add("IsWindowInDestroy %p", hwnd);
        const BOOL fMixed = Mix(reinterpret_cast<UINT_PTR>(hwnd), s_cRegions++) % 12 == 0;
        return s_windowState == WindowState::Mixed ? fMixed : s_windowState == WindowState::Destroying;
    }

    HWND WINAPI FakeGhostWindowFromHungWindow(HWND hwnd)
    {
        Fakes::Add("GhostWindowFromHungWindow %p", hwnd);
        return Mix(reinterpret_cast<UINT_PTR>(hwnd), 19) % 3 ? nullptr : reinterpret_cast<HWND>(0x7700);
    }

    BOOL WINAPI FakeInvalidateRect(HWND hwnd, const RECT *prc, BOOL fErase)
    {
        Fakes::Add("InvalidateRect %p %d %d", hwnd, prc != nullptr, fErase);
        return TRUE;
    }

    BOOL WINAPI FakeDwmHLSurfGetDirtyRgn(UINT_PTR hSurface, unsigned __int64 token, HRGN *phrgnDirty, HRGN *phrgnVisible, int *pf)
    {
        Fakes::Add("DwmHLSurfGetDirtyRgn %Ix %I64x %d %d %d", hSurface, token, phrgnDirty != nullptr, phrgnVisible != nullptr, pf != nullptr);
        const UINT u = Mix(hSurface, s_cRegions++);
        if (phrgnDirty && u % 4)
            *phrgnDirty = reinterpret_cast<HRGN>(s_uRegionNext++);
        if (phrgnVisible && (u >> 2) % 4)
            *phrgnVisible = reinterpret_cast<HRGN>(s_uRegionNext++);
        *pf = 1;
        return TRUE;
    }

    // The DX region of a window with a logical surface (layer 8, DxCreateClip): none, an empty answer, or a new region.
    BOOL WINAPI FakeDwmGetDxRgn(HWND hwnd, UINT uFlags, HRGN *phrgn)
    {
        Fakes::Add("DwmGetDxRgn %p %u", hwnd, uFlags);
        const UINT u = Mix(reinterpret_cast<UINT_PTR>(hwnd), s_cRegions++) % 6;
        if (u == 0)
            return FALSE;
        *phrgn = u == 1 ? nullptr : reinterpret_cast<HRGN>(s_uRegionNext++);
        return TRUE;
    }

    // ForceVistaBlt's call (layer 8). It takes two arguments; the original leaves r8 as it was.
    BOOL WINAPI FakeDwmHLsurfSetPresentFlags(UINT_PTR hSurface, UINT flags)
    {
        Fakes::Add("DwmHLsurfSetPresentFlags %Ix %u", hSurface, flags);
        return TRUE;
    }

    HRESULT FakeDuplicateHandle(MIL_CHANNEL__ *pFrom, HMIL_RESOURCE h, MIL_CHANNEL__ *pTo, HMIL_RESOURCE *ph)
    {
        Fakes::Add("Duplicate %p 0x%X %p", pFrom, h, pTo);
        *ph = s_hNext++;
        return S_OK;
    }

    // HrgnToRgnData's DoStackCapture asks for DisableInstrumentationBreaking.
    LONG WINAPI FakeRegOpenKeyExW(HKEY, LPCWSTR, DWORD, REGSAM, PHKEY)
    {
        return ERROR_FILE_NOT_FOUND;
    }

    DWORD WINAPI FakeGetGuiResources(HANDLE, DWORD dwFlags)
    {
        Fakes::Add("GetGuiResources %u", dwFlags);
        return 100;
    }

    void FakeGetComposedEventId(UINT *pId)
    {
        Fakes::Add("GetComposedEventId");
        *pId = 0xE7;
    }

    HRESULT FakeSyncFlush(MIL_CHANNEL__ *p)
    {
        Fakes::Add("SyncFlush %p", p);
        return S_OK;
    }

    LONG WINAPI FakeRegGetValueW(HKEY, LPCWSTR, LPCWSTR, DWORD, LPDWORD, PVOID, LPDWORD)
    {
        return ERROR_FILE_NOT_FOUND;
    }

    DWORD WINAPI FakeGetCurrentProcessId()
    {
        return c_dwThisProcess;
    }

    void FakeCheckHR(ULONG flags, const LONG *const rgList, UINT cList, LONG hr, UINT line)
    {
        char sz[64];
        Hex(sz, sizeof(sz), rgList, cList * sizeof(LONG));
        Fakes::Add("Check flags=%u hr=0x%08X line=0x%X list=%s", flags, hr, line, sz);
    }

    void FakeAssertW(const WCHAR *pszExpression, const WCHAR *pszMessage, const WCHAR *pszFunction, const WCHAR *, ULONG line)
    {
        Fakes::Add("Assert [%ls] [%ls] [%ls] 0x%X", pszExpression ? pszExpression : L"", pszMessage ? pszMessage : L"", pszFunction ? pszFunction : L"", line);
    }

    // ---- the client --------------------------------------------------------------------------------------------------------------------------

    void *const c_pvClientData = reinterpret_cast<void *>(0xDA7A);

    // The first argument is the notification's slot in IDwmRedirectionClient, for the reader.
    HRESULT Notify(int, const char *pszName, IDwmWindow *p, IDwmWindow *q = nullptr)
    {
        Fakes::Add("client.%s %p %p", pszName, p ? p->GetWindowHandle() : nullptr, q ? q->GetWindowHandle() : nullptr);
        return S_OK;
    }

    // What udwm's CWindowList does with the client data matters: it decides whether a context says DestroySprite at its death.
    class FakeClient : public IDwmRedirectionClient
    {
#define SLOT1(slot, name) HRESULT name(IDwmWindow *p) override { return Notify(slot, #name, p); }
        HRESULT CreateWindow(IDwmWindow *p) override
        {
            return Notify(0, "CreateWindow", p);
        }
        SLOT1(1, DestroyWindow)
        HRESULT CreateSprite(IDwmWindow *p) override
        {
            HRESULT hr = Notify(2, "CreateSprite", p);
            p->SetClientData(c_pvClientData);
            UINT h = 0;
            HRESULT hrNode = p->GetClientNode(c_pClientChannel, &h);
            Fakes::Add("GetClientNode 0x%08X 0x%X", hrNode, h);
            h = 0;
            hrNode = p->GetClipGeometry(c_pClientChannel, &h);
            Fakes::Add("GetClipGeometry 0x%08X 0x%X", hrNode, h);
            return hr;
        }
        HRESULT DestroySprite(IDwmWindow *p) override
        {
            HRESULT hr = Notify(3, "DestroySprite", p);
            p->SetClientData(nullptr);
            return hr;
        }
        SLOT1(4, ShowHide) SLOT1(5, MoveSize)
        HRESULT ZOrder(IDwmWindow *p, IDwmWindow *q) override { return Notify(6, "ZOrder", p, q); }
        SLOT1(7, ReparentingFromDesktop) SLOT1(8, StyleChange)
        HRESULT OwnerChange(IDwmWindow *p, IDwmWindow *q) override { return Notify(9, "OwnerChange", p, q); }
        SLOT1(10, ClientMarginsChange) SLOT1(11, ClientGlassChange) SLOT1(12, ActivationChange) SLOT1(13, AlphaChange)
        HRESULT BlurBehindChange(IDwmWindow *p, const DWM_BLURBEHIND *pBlurBehind) override
        {
            char sz[64];
            Hex(sz, sizeof(sz), pBlurBehind, 8);
            Fakes::Add("blur %s rgn=%p t=%d", sz, pBlurBehind->hRgnBlur, pBlurBehind->fTransitionOnMaximized);
            return Notify(14, "BlurBehindChange", p);
        }
        HRESULT ClipChange(IDwmWindow *p) override
        {
            HRESULT hr = Notify(15, "ClipChange", p);
            UINT h = 0;
            HRESULT hrClip = p->GetClipGeometry(c_pClientChannel, &h);
            Fakes::Add("GetClipGeometry 0x%08X 0x%X", hrClip, h);
            return hr;
        }
        HRESULT GDISurfaceChange(IDwmWindow *p) override
        {
            HRESULT hr = Notify(18, "GDISurfaceChange", p);
            UINT h = 0;
            HRESULT hrSurface = p->GetGDISurface(c_pClientChannel, &h);
            Fakes::Add("GetGDISurface 0x%08X 0x%X", hrSurface, h);
            return hr;
        }
        SLOT1(16, DXContentChange) SLOT1(17, ContentProtectionChange) SLOT1(19, GhostChange)
        SLOT1(20, ForceIconicRepresentationChange) SLOT1(21, Flip3DWindowPolicyChange) SLOT1(22, ForceDisconnectClientNode) SLOT1(23, HasIconicBitmapChange)
        SLOT1(24, TransitionsForceDisabledChange) SLOT1(25, LivePreviewExcludeChange) SLOT1(26, ForceActiveWindowAppearanceChange) SLOT1(27, DisallowPeekChange)
        HRESULT GetWindowBounds(HWND, RECT *) override { return E_NOTIMPL; }
        HRESULT GetClientVideoMemory(IDwmWindow *p, unsigned __int64 *pcb) override
        {
            Fakes::Add("client.GetClientVideoMemory %p", p->GetWindowHandle());
            *pcb = 0x1000;
            return S_OK;
        }
        HRESULT ProcessAsyncDwmMessage(DWMCMD cmd, const void *, UINT cb, bool f) override
        {
            Fakes::Add("client.ProcessAsync 0x%X cb=%u %d", cmd, cb, f);
            return S_OK;
        }
        HRESULT ProcessSyncDwmMessage(DWMCMD cmd, void *, UINT cb, bool f, DWORD, const _REMOTE_PORT_VIEW *, LONG *, UINT *pcbReply) override
        {
            Fakes::Add("client.ProcessSync 0x%X cb=%u %d", cmd, cb, f);
            *pcbReply = 0;
            return S_OK;
        }
        HRESULT ProcessBackChannelMessage(const MIL_MESSAGE *) override { return S_OK; }
        HRESULT UpdateScene() override
        {
            Fakes::Add("client.UpdateScene");
            return S_OK;
        }
        SLOT1(28, ParametrizedRenderingChange)
        SLOT1(35, CloakChange)  // PORT10: OpenDWM's slot (after Windows 7's 35); Windows 7's dwmredir never calls it
        SLOT1(38, AccentPolicyChange)   // PORT10: OpenDWM's slot (38); Windows 7's dwmredir never calls it
        SLOT1(39, DpiChange)            // PORT10: OpenDWM's slot (39); Windows 7's win32k never causes it
        // PORT10: OpenDWM's slot (36); Windows 7's dwmredir never calls it.
        HRESULT RegisterSharedThumbnailVisual(HWND hwndDestination, HWND hwndSource, BOOL fDesktop, BOOL fNotify,
                                              const DWM_THUMBNAIL_PROPERTIES &properties, LARGE_INTEGER id, HANDLE hVisual) override
        {
            Fakes::Add("client.RegisterSharedThumbnailVisual %p %p %d %d 0x%X %dx%d 0x%I64X", hwndDestination, hwndSource, fDesktop,
                       fNotify, properties.dwFlags, properties.rcDestination.right, properties.rcDestination.bottom, id.QuadPart);
            if (hVisual)
                CloseHandle(hVisual);       // the client's, whatever the result
            return S_OK;
        }
        // PORT10: OpenDWM's slot (37); Windows 7's dwmredir never calls it.
        HRESULT RegisterSharedVirtualDesktopVisual(HWND hwndDestination, LARGE_INTEGER id, HANDLE hVisual) override
        {
            Fakes::Add("client.RegisterSharedVirtualDesktopVisual %p 0x%I64X", hwndDestination, id.QuadPart);
            if (hVisual)
                CloseHandle(hVisual);       // the client's, whatever the result
            return S_OK;
        }
    } s_client;

    class FakeMessage : public IPortMessage
    {
    public:
        FakeMessage() { memset(m_rgb, 0, sizeof(m_rgb)); }
        ULONG AddRef() override { return 2; }
        ULONG Release() override { return 1; }
        PORT_MESSAGE *GetPortMessage() override { return reinterpret_cast<PORT_MESSAGE *>(m_rgb); }
        HRESULT ReplyToRequest() override
        {
            Fakes::Add("message.Reply hr=0x%08X", *reinterpret_cast<LONG *>(m_rgb + 0x2C));
            return S_OK;
        }
        HRESULT SetMessageReplyAsync() override { return S_OK; }

        BYTE *Set(SHORT type, UINT id, SHORT cb)
        {
            memset(m_rgb, 0, sizeof(m_rgb));
            PORT_MESSAGE *pMsg = GetPortMessage();
            pMsg->Type = type;
            pMsg->DataLength = cb;
            pMsg->TotalLength = cb + 40;
            pMsg->ClientId.UniqueProcess = reinterpret_cast<HANDLE>((ULONG_PTR)c_dwThisProcess);
            pMsg->ClientId.UniqueThread = reinterpret_cast<HANDLE>(0x4321);
            pMsg->MessageId = 0x77777;
            CommandOf(pMsg)->uCommand = id;
            return m_rgb + 0x28;
        }

        BYTE m_rgb[0x300];
    };

    // ---- the manager ----------------------------------------------------------------------------------------------------------------

    struct Api
    {
        decltype(&DwmRedirectionManagerInitialize) Initialize;
        decltype(&DwmRedirectionManagerShutdown) Shutdown;
        decltype(&DwmRedirectionManagerSetClientChannel) SetClientChannel;
        decltype(&DwmRedirectionManagerDispatchMessage) Dispatch;
    };

    Api GetApi()
    {
        Api api;
        api.Initialize = &DwmRedirectionManagerInitialize;
        api.Shutdown = &DwmRedirectionManagerShutdown;
        api.SetClientChannel = &DwmRedirectionManagerSetClientChannel;
        api.Dispatch = &DwmRedirectionManagerDispatchMessage;
        return api;
    }

    void ResetManager()
    {
        g_windowManager.~CMilWindowManager();
        memset(static_cast<void *>(&g_windowManager), 0, c_cbManager);
        new (&g_windowManager) CMilWindowManager();
    }

    class Fixture
    {
    public:
        Fixture()
            : m_send("dwmcore.dll", "MilResource_SendCommand", (void *)FakeSendCommand),
              m_marshal("dwmcore.dll", "MilChannel_GetMarshalType", (void *)FakeGetMarshalType),
              m_commit("dwmcore.dll", "MilChannel_CommitChannel", (void *)FakeCommit),
              m_broadcast("dwmcore.dll", "MilChannel_SetReceiveBroadcastMessages", (void *)FakeSetBroadcast),
              m_create("dwmcore.dll", "MilConnection_CreateChannel", (void *)FakeCreateChannel),
              m_destroy("dwmcore.dll", "MilConnection_DestroyChannel", (void *)FakeDestroyChannel),
              m_addRefResource("dwmcore.dll", "MilResource_CreateOrAddRefOnChannel", (void *)FakeCreateOrAddRef),
              m_releaseResource("dwmcore.dll", "MilResource_ReleaseOnChannel", (void *)FakeReleaseResource),
              m_begin("dwmcore.dll", "MilChannel_BeginCommand", (void *)FakeBeginCommand),
              m_append("dwmcore.dll", "MilChannel_AppendCommandData", (void *)FakeAppend),
              m_end("dwmcore.dll", "MilChannel_EndCommand", (void *)FakeEndCommand),
              m_addRef("dwmcore.dll", "MilTransport_AddRef", (void *)FakeTransportAddRef),
              m_release("dwmcore.dll", "MilTransport_Release", (void *)FakeTransportRelease),
              m_info("USER32.dll", "GetWindowCompositionInfo", (void *)FakeGetWindowCompositionInfo),
              m_attribute("USER32.dll", "GetWindowCompositionAttribute", (void *)FakeGetWindowCompositionAttribute),
              m_post("USER32.dll", "PostMessageW", (void *)FakePostMessageW),
              m_delete("GDI32.dll", "DeleteObject", (void *)FakeDeleteObject),
              m_rect("GDI32.dll", "CreateRectRgn", (void *)FakeCreateRectRgn),
              m_combine("GDI32.dll", "CombineRgn", (void *)FakeCombineRgn),
              m_ext("GDI32.dll", "ExtCreateRegion", (void *)FakeExtCreateRegion),
              m_pid("KERNEL32.dll", "GetCurrentProcessId", (void *)FakeGetCurrentProcessId),
              m_registry("KERNEL32.dll", "RegGetValueW", (void *)FakeRegGetValueW),
              m_rgnEx("USER32.dll", "GetWindowRgnEx", (void *)FakeGetWindowRgnEx),
              m_regionData("GDI32.dll", "GetRegionData", (void *)FakeGetRegionData),
              m_rgnBox("GDI32.dll", "GetRgnBox", (void *)FakeGetRgnBox),
              m_offset("GDI32.dll", "OffsetRgn", (void *)FakeOffsetRgn),
              m_random("GDI32.dll", "GetRandomRgn", (void *)FakeGetRandomRgn),
              m_indirect("GDI32.dll", "CreateRectRgnIndirect", (void *)FakeCreateRectRgnIndirect),
              m_windowRect("USER32.dll", "GetWindowRect", (void *)FakeGetWindowRect),
              m_clientRect("USER32.dll", "GetClientRect", (void *)FakeGetClientRect),
              m_map("USER32.dll", "MapWindowPoints", (void *)FakeMapWindowPoints),
              m_dc("USER32.dll", "GetDC", (void *)FakeGetDC),
              m_releaseDc("USER32.dll", "ReleaseDC", (void *)FakeReleaseDC),
              m_isWindow("USER32.dll", "IsWindow", (void *)FakeIsWindow),
              m_inDestroy("USER32.dll", "IsWindowInDestroy", (void *)FakeIsWindowInDestroy),
              m_ghost("USER32.dll", "GhostWindowFromHungWindow", (void *)FakeGhostWindowFromHungWindow),
              m_invalidate("USER32.dll", "InvalidateRect", (void *)FakeInvalidateRect),
              m_dirty("GDI32.dll", "#1007", (void *)FakeDwmHLSurfGetDirtyRgn),
              m_presentFlags("GDI32.dll", "#1001", (void *)FakeDwmHLsurfSetPresentFlags),
              m_dxRgn("USER32.dll", "#1553", (void *)FakeDwmGetDxRgn),
              m_duplicate("dwmcore.dll", "MilResource_DuplicateHandle", (void *)FakeDuplicateHandle),
              m_flush("dwmcore.dll", "MilComposition_SyncFlush", (void *)FakeSyncFlush),
              m_gui("USER32.dll", "GetGuiResources", (void *)FakeGetGuiResources),
              m_regOpen("API-MS-Win-Core-LocalRegistry-L1-1-0.dll", "RegOpenKeyExW", (void *)FakeRegOpenKeyExW),
              m_eventId("dwmcore.dll", "MilCompositionEngine_GetComposedEventId", (void *)FakeGetComposedEventId)
        {
            Detour::Set((void *)MilInstrumentationCheckHR, (void *)FakeCheckHR, m_rgb[0]);
            Detour::Set((void *)AssertW, (void *)FakeAssertW, m_rgb[1]);
        }

        ~Fixture()
        {
            Detour::Remove((void *)AssertW, m_rgb[1]);
            Detour::Remove((void *)MilInstrumentationCheckHR, m_rgb[0]);
        }

    private:
        Scoped m_send, m_marshal, m_commit, m_broadcast, m_create, m_destroy, m_addRefResource, m_releaseResource, m_begin, m_append, m_end, m_addRef, m_release;
        Scoped m_info, m_attribute, m_post, m_delete, m_rect, m_combine, m_ext, m_pid, m_registry;
        Scoped m_rgnEx, m_regionData, m_rgnBox, m_offset, m_random, m_indirect, m_windowRect, m_clientRect, m_map, m_dc, m_releaseDc, m_isWindow, m_inDestroy, m_ghost;
        Scoped m_invalidate, m_dirty, m_presentFlags, m_dxRgn, m_duplicate, m_flush, m_gui, m_regOpen, m_eventId;
        BYTE m_rgb[2][Detour::c_cb];
    };

    // ---- an event as a message ------------------------------------------------------------------------------------------------------

    HWND H(UINT h)
    {
        return reinterpret_cast<HWND>(static_cast<UINT_PTR>(h));
    }

    HSPRITE S(UINT h)
    {
        return reinterpret_cast<HSPRITE>(static_cast<UINT_PTR>(h));
    }

    BYTE s_rgbRegion[sizeof(RGNDATAHEADER) + 16 * sizeof(RECT)];

    void Send(const Api &api, const Event &event)
    {
        static FakeMessage s_message;
        const void *pView = reinterpret_cast<const void *>(8);
        const UINT id = event.kind;
        const UINT *rgu = event.rgu;
        REMOTE_PORT_VIEW view = {};

        switch (event.kind)
        {
        case KindChildCreate:
        {
            auto *p = reinterpret_cast<MILCMD_DWM_REDIRECTION_NOTIFYCHILDCREATE *>(s_message.Set(c_typeKernelDatagram, id, 52));
            p->hwnd = H(event.hFirst);
            p->hwndParent = H(event.hSecond);
            p->dwStyle = rgu[0];
            p->dwExStyle = rgu[1];
            p->rc = {(LONG)rgu[2], (LONG)rgu[3], (LONG)rgu[4], (LONG)rgu[5]};
            p->dwClassStyle = rgu[6];
            p->fDpiAware = rgu[7];
            break;
        }
        case KindChildLink:
        {
            auto *p = reinterpret_cast<MILCMD_DWM_REDIRECTION_NOTIFYCHILDLINK *>(s_message.Set(c_typeKernelDatagram, id, 28));
            p->hwnd = H(event.hFirst);
            p->hwndParent = H(event.hSecond);
            p->hwndInsertAfter = H(event.hThird);
            break;
        }
        case KindChildUnlink:
        {
            auto *p = reinterpret_cast<MILCMD_DWM_REDIRECTION_NOTIFYCHILDUNLINK *>(s_message.Set(c_typeKernelDatagram, id, 20));
            p->hwnd = H(event.hFirst);
            p->hwndParent = H(event.hSecond);
            break;
        }
        case KindCreateSprite:
        {
            auto *p = reinterpret_cast<MILCMD_DWM_REDIRECTION_CREATESPRITE *>(s_message.Set(c_typeKernelDatagram, id, 84));
            p->hSprite = S(event.hFirst);
            p->hwnd = H(event.hSecond);
            p->rc = {(LONG)rgu[0], (LONG)rgu[1], (LONG)rgu[2], (LONG)rgu[3]};
            p->flags = rgu[4];
            memcpy(p->miniWindowInfo + 32, &rgu[5], 12);
            break;
        }
        case KindZorderSprite:
        {
            auto *p = reinterpret_cast<MILCMD_DWM_REDIRECTION_ZORDERSPRITE *>(s_message.Set(c_typeKernelDatagram, id, 20));
            p->hSprite = S(event.hFirst);
            p->hSpriteInsertAfter = S(event.hSecond);
            break;
        }
        case KindShowSprite:
        {
            auto *p = reinterpret_cast<MILCMD_DWM_REDIRECTION_SHOWSPRITE *>(s_message.Set(c_typeKernelDatagram, id, 16));
            p->hSprite = S(event.hFirst);
            p->fShow = rgu[0];
            break;
        }
        case KindBlurBehind:
        {
            auto *p = reinterpret_cast<MILCMD_DWM_REDIRECTION_NOTIFYBLURBEHINDWINDOWREQUEST *>(s_message.Set(c_typeUserRequest, id, 36) + 8);
            p->hwnd = H(event.hFirst);
            p->dwFlags = rgu[0];
            p->fEnable = rgu[1];
            p->fHasRegion = rgu[2];
            RGNDATA *pRegion = reinterpret_cast<RGNDATA *>(s_rgbRegion);
            memset(s_rgbRegion, 0, sizeof(s_rgbRegion));
            pRegion->rdh.dwSize = sizeof(RGNDATAHEADER);
            pRegion->rdh.nCount = rgu[3];
            view.Length = sizeof(view);
            view.ViewBase = s_rgbRegion;
            view.ViewSize = sizeof(s_rgbRegion);
            pView = &view;
            break;
        }
        case KindUpdateSprite:
        {
            auto *p = reinterpret_cast<MILCMD_DWM_REDIRECTION_UPDATESPRITE *>(s_message.Set(c_typeKernelDatagram, id, 92));
            p->hSprite = S(event.hFirst);
            p->flags = rgu[0];
            p->fHasWindowInfo = rgu[1];
            p->rcWindow = {(LONG)rgu[2], (LONG)rgu[3], (LONG)rgu[4], (LONG)rgu[5]};
            p->rcClient = {(LONG)rgu[2] + 8, (LONG)rgu[3] + 8, (LONG)rgu[4] - 8, (LONG)rgu[5] - 8};
            p->dwStyle = event.hSecond;
            p->dwExStyle = rgu[7] >> 24 ? WS_EX_LAYERED : 0;
            memcpy(p->cachedAttributes, &rgu[6], 4);
            p->cachedAttributes[6] = (BYTE)rgu[7];
            p->cachedAttributes[7] = (BYTE)(rgu[7] >> 8) & 1;
            p->cachedAttributes[8] = (BYTE)(rgu[7] >> 24);
            p->hLogicalSurface = event.hThird;
            p->redirectionStyle = (rgu[7] >> 16) & 3;
            p->cxSurface = 100 * ((rgu[7] >> 12) & 0xF);
            p->cySurface = 100 * ((rgu[7] >> 20) & 0xF);
            break;
        }
        }

        HRESULT hr = api.Dispatch(&s_message, static_cast<const _REMOTE_PORT_VIEW *>(pView));
        Fakes::Add("=> 0x%08X", hr);
    }

}

// The handles and the event helpers of the tests.
namespace
{
    const UINT c_hDesktop = c_hwndBase, c_hW = c_hwndBase + 2, c_hC = c_hwndBase + 4, c_hG = c_hwndBase + 6, c_hW2 = c_hwndBase + 8;
    const UINT c_hS = c_hspriteBase, c_hS2 = c_hspriteBase + 2;

    Event Ev(Kind kind, UINT hFirst, UINT hSecond = 0, UINT hThird = 0, UINT r0 = 0, UINT r1 = 0, UINT r2 = 0, UINT r3 = 0, UINT r4 = 0, UINT r5 = 0, UINT r6 = 0, UINT r7 = 0)
    {
        Event event = {kind, hFirst, hSecond, hThird, {r0, r1, r2, r3, r4, r5, r6, r7}};
        return event;
    }

    Event EvCreate(UINT h, UINT hParent = c_hDesktop)
    {
        return Ev(KindChildCreate, h, hParent, 0, WS_CAPTION, 0, 0, 0, 200, 200);
    }

    // A new surface of 200 by 200, with these flags.
    Event EvSurface(UINT hSprite, UINT uFlags)
    {
        return Ev(KindUpdateSprite, hSprite, WS_CAPTION, 0x51, uFlags | 0x10, 1, 0, 0, 200, 200, 2, 0x00202000 | 0xFF);
    }
}

#include "platform/Platform.h"
#include "platform/UserKeys.h"

namespace
{
    // The state a test starts ours from, after its Fixture: the fakes reset, on the console.
    void ResetForTest()
    {
        s_windowState = WindowState::Mixed;
        ResetManager();
        s_cRegions = 0;
        s_hNext = 0x100;
        s_uRegionNext = 0x7000;
        s_dwCompositionSeed = 0;
        Fakes::Reset();
    }
}

#include "DesktopSwitch.inc"
#include "DCompTargets.inc"
#include "Flip3DPolicy.inc"
#include "AccentPolicy.inc"
#include "BlurBehind.inc"
#include "NcRenderingPolicy.inc"
#include "Protocol15.inc"
#include "WindowDpi.inc"
#include "Failures.inc"

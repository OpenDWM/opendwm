#include "CFlip3DAccessible.h"
#include "CDesktopManager.h"
#include "CFlip3D.h"
#include "CWindowData.h"
#include "Flip3DWindow.h"
#include "Globals.h"

// The host module's string resources (dwm.exe).
const UINT c_idsFlip3DName = 3000;
const UINT c_idsFlip3DDefaultAction = 3001;

CFlip3DAccessible::CFlip3DAccessible()
{
}

// 0x7FF72FD6AC8 CFlip3DAccessible::`scalar deleting destructor'
CFlip3DAccessible::~CFlip3DAccessible()
{
}

// 0x7FF72FD5E28 CFlip3DAccessible::Create
HRESULT CFlip3DAccessible::Create(CFlip3DAccessible **ppAccessible)
{
    CFlip3DAccessible *pAccessible = HeapNew<CFlip3DAccessible>();
    if (!pAccessible)
    {
        MilTrace(E_OUTOFMEMORY, 0x1B);
        return E_OUTOFMEMORY;
    }
    *ppAccessible = pAccessible;
    return S_OK;
}

// ---- IUnknown / IDispatch ------------------------------------------------------------------------------

// 0x7FF72FD5EA8 CFlip3DAccessible::QueryInterface
// IUnknown and IAccessible only (not IDispatch); *ppv is left alone on failure, as in the original.
STDMETHODIMP CFlip3DAccessible::QueryInterface(REFIID riid, void **ppv)
{
    if (riid == IID_IUnknown || riid == IID_IAccessible)
    {
        *ppv = static_cast<IAccessible *>(this);
        AddRef();
        return S_OK;
    }
    return E_NOINTERFACE;
}

// 0x7FF72FD6B10 CFlip3DAccessible::AddRef
STDMETHODIMP_(ULONG) CFlip3DAccessible::AddRef()
{
    return CBaseObject::AddRef();
}

// 0x7FF72FD6B20 CFlip3DAccessible::Release
STDMETHODIMP_(ULONG) CFlip3DAccessible::Release()
{
    return CBaseObject::Release();
}

// 0x7FF72FD6B30 CFlip3DAccessible::put_accName (folded with the IDispatch methods and put_accValue)
STDMETHODIMP CFlip3DAccessible::GetTypeInfoCount(UINT *)
{
    return E_NOTIMPL;
}

STDMETHODIMP CFlip3DAccessible::GetTypeInfo(UINT, LCID, ITypeInfo **)
{
    return E_NOTIMPL;
}

STDMETHODIMP CFlip3DAccessible::GetIDsOfNames(REFIID, LPOLESTR *, UINT, LCID, DISPID *)
{
    return E_NOTIMPL;
}

STDMETHODIMP CFlip3DAccessible::Invoke(DISPID, REFIID, LCID, WORD, DISPPARAMS *, VARIANT *, EXCEPINFO *, UINT *)
{
    return E_NOTIMPL;
}

STDMETHODIMP CFlip3DAccessible::put_accName(VARIANT, BSTR)
{
    return E_NOTIMPL;
}

STDMETHODIMP CFlip3DAccessible::put_accValue(VARIANT, BSTR)
{
    return E_NOTIMPL;
}

// ---- Helpers -------------------------------------------------------------------------------------------

// 0x7FF72FD6750 CFlip3DAccessible::GetString
// From the host process's resources; a missing string is E_OUTOFMEMORY.
HRESULT CFlip3DAccessible::GetString(UINT id, BSTR *pbstr)
{
    HMODULE hModule = GetModuleHandleW(nullptr);
    if (!hModule)
        return E_FAIL;
    WCHAR sz[260];
    if (LoadStringW(hModule, id, sz, ARRAYSIZE(sz)))
    {
        *pbstr = SysAllocString(sz);
        if (*pbstr)
            return S_OK;
    }
    return E_OUTOFMEMORY;
}

// 0x7FF72FD67F0 CFlip3DAccessible::SetWindowIndex
void CFlip3DAccessible::SetWindowIndex(LONG index, VARIANT *pvar)
{
    VariantInit(pvar);
    pvar->lVal = index;
    pvar->vt = VT_I4;
}

// 0x7FF72FD6A74 CFlip3DAccessible::GetChildrenCount
// The caller holds the DWM lock.
LONG CFlip3DAccessible::GetChildrenCount()
{
    CFlip3D *pFlip3D = Desk()->m_pFlip3D;
    if (!pFlip3D)
        return 0;
    Flip3DWindow *pFront = pFlip3D->GetFrontWindow();
    Flip3DWindow *pBack = pFlip3D->GetBackWindow();
    if (!pFront || !pBack)
        return 0;
    return (LONG)pFlip3D->DistanceBetween(pFront, pBack, false) + 1;
}

// 0x7FF72FD6828 CFlip3DAccessible::GetFlip3DWindowBoundingBox
// The screen bounds of a window's projected quad.
HRESULT CFlip3DAccessible::GetFlip3DWindowBoundingBox(int index, long *px, long *py, long *pcx, long *pcy)
{
    CDwmLock lock;
    CFlip3D *pFlip3D = Desk()->m_pFlip3D;
    if (!pFlip3D)
        return DISP_E_MEMBERNOTFOUND;
    Flip3DWindow *pWindow = pFlip3D->GetWindowByIndex(index);
    if (!pWindow)
        return E_INVALIDARG;
    const D2DVector3 &p = pWindow->m_pos;
    float dx = pWindow->m_extent.x;
    float dy = pWindow->m_extent.y;
    D2DVector3 corners[4] = {
        p,
        D2DVector3(p.x + dx, p.y, p.z),
        D2DVector3(p.x + dx, p.y + dy, p.z),
        D2DVector3(p.x, p.y + dy, p.z),
    };
    D2DViewport viewport = { (INT)pFlip3D->m_workArea.X, (INT)pFlip3D->m_workArea.Y, (UINT)(INT)pFlip3D->m_workArea.Width,
                             (UINT)(INT)pFlip3D->m_workArea.Height, 0.0f, 1.0f };
    D3DXVec3ProjectArray(corners, sizeof(D2DVector3), corners, sizeof(D2DVector3), &viewport, &pFlip3D->m_matProjection,
                         &pFlip3D->m_matView, nullptr, ARRAYSIZE(corners));
    LONG minX = 0x7FFFFFFF, minY = 0x7FFFFFFF, maxX = (LONG)0x80000000, maxY = (LONG)0x80000000;
    for (UINT i = 0; i < ARRAYSIZE(corners); i++)
    {
        LONG x = (LONG)corners[i].x;
        LONG y = (LONG)corners[i].y;
        if (x < minX)
            minX = x;
        if (x > maxX)
            maxX = x;
        if (y < minY)
            minY = y;
        if (y > maxY)
            maxY = y;
    }
    *px = minX;
    *py = minY;
    *pcx = maxX - minX;
    *pcy = maxY - minY;
    return S_OK;
}

// ---- IAccessible ---------------------------------------------------------------------------------------

// 0x7FF72FD6364 CFlip3DAccessible::get_accParent
STDMETHODIMP CFlip3DAccessible::get_accParent(IDispatch **ppdispParent)
{
    if (!ppdispParent)
        return E_POINTER;
    *ppdispParent = nullptr;
    return AccessibleObjectFromWindow(GetDesktopWindow(), (DWORD)OBJID_WINDOW, IID_IDispatch, (void **)ppdispParent);
}

// 0x7FF72FD63A4 CFlip3DAccessible::get_accChildCount
STDMETHODIMP CFlip3DAccessible::get_accChildCount(long *pcountChildren)
{
    if (!pcountChildren)
        return E_POINTER;
    CDwmLock lock;
    *pcountChildren = GetChildrenCount();
    return S_OK;
}

// 0x7FF72FD633C CFlip3DAccessible::get_accChild
// The windows are simple children (no objects of their own).
STDMETHODIMP CFlip3DAccessible::get_accChild(VARIANT varChild, IDispatch **ppdispChild)
{
    if (varChild.vt == VT_EMPTY)
        return E_INVALIDARG;
    if (!ppdispChild)
        return E_POINTER;
    *ppdispChild = nullptr;
    return S_FALSE;
}

// 0x7FF72FD6404 CFlip3DAccessible::get_accName
// The view's name, or a window's title.
STDMETHODIMP CFlip3DAccessible::get_accName(VARIANT varChild, BSTR *pszName)
{
    HRESULT hr = E_FAIL;
    if (!pszName)
        return E_POINTER;
    if (varChild.vt != VT_I4)
        return E_INVALIDARG;
    if (!varChild.lVal)
        return GetString(c_idsFlip3DName, pszName);
    if (varChild.lVal - 1 >= 0)
    {
        CDwmLock lock;
        hr = DISP_E_MEMBERNOTFOUND;
        CFlip3D *pFlip3D = Desk()->m_pFlip3D;
        if (pFlip3D)
        {
            Flip3DWindow *pWindow = pFlip3D->GetWindowByIndex(varChild.lVal - 1);
            if (pWindow)
            {
                *pszName = SysAllocString(pWindow->m_pWindowData->m_pszTitle);
                hr = *pszName ? S_OK : E_OUTOFMEMORY;
                if (FAILED(hr))
                    MilTrace(hr, 0x1B4);
            }
            else
            {
                *pszName = nullptr;
                hr = E_INVALIDARG;
            }
        }
    }
    return hr;
}

// 0x7FF72FD6B3C CFlip3DAccessible::get_accValue
STDMETHODIMP CFlip3DAccessible::get_accValue(VARIANT, BSTR *)
{
    return DISP_E_MEMBERNOTFOUND;
}

// 0x7FF72FD662C CFlip3DAccessible::get_accDescription (also get_accHelp and get_accKeyboardShortcut)
STDMETHODIMP CFlip3DAccessible::get_accDescription(VARIANT, BSTR *pszDescription)
{
    if (!pszDescription)
        return E_POINTER;
    *pszDescription = nullptr;
    return S_FALSE;
}

STDMETHODIMP CFlip3DAccessible::get_accHelp(VARIANT varChild, BSTR *pszHelp)
{
    return get_accDescription(varChild, pszHelp);
}

STDMETHODIMP CFlip3DAccessible::get_accKeyboardShortcut(VARIANT varChild, BSTR *pszKeyboardShortcut)
{
    return get_accDescription(varChild, pszKeyboardShortcut);
}

// 0x7FF72FD64FC CFlip3DAccessible::get_accRole
STDMETHODIMP CFlip3DAccessible::get_accRole(VARIANT varChild, VARIANT *pvarRole)
{
    if (!pvarRole)
        return E_POINTER;
    if (varChild.vt != VT_I4)
        return E_INVALIDARG;
    VariantInit(pvarRole);
    pvarRole->vt = VT_I4;
    if (!varChild.lVal)
    {
        pvarRole->lVal = ROLE_SYSTEM_LIST;
        return S_OK;
    }
    if (varChild.lVal - 1 >= 0)
    {
        pvarRole->lVal = ROLE_SYSTEM_LISTITEM;
        return S_OK;
    }
    return E_INVALIDARG;
}

// 0x7FF72FD6578 CFlip3DAccessible::get_accState
// Windows are focusable; the front one has the focus. The view itself reports STATE_SYSTEM_UNAVAILABLE.
STDMETHODIMP CFlip3DAccessible::get_accState(VARIANT varChild, VARIANT *pvarState)
{
    if (!pvarState)
        return E_POINTER;
    if (varChild.vt != VT_I4)
        return E_INVALIDARG;
    LONG state = STATE_SYSTEM_UNAVAILABLE;
    if (varChild.lVal - 1 >= 0)
    {
        state = STATE_SYSTEM_FOCUSABLE;
        CDwmLock lock;
        if (GetChildrenCount() > 0 && varChild.lVal == 1)
            state = STATE_SYSTEM_FOCUSABLE | STATE_SYSTEM_FOCUSED;
    }
    VariantInit(pvarState);
    pvarState->vt = VT_I4;
    pvarState->lVal = state;
    return S_OK;
}

// 0x7FF72FD6648 CFlip3DAccessible::get_accHelpTopic
STDMETHODIMP CFlip3DAccessible::get_accHelpTopic(BSTR *pszHelpFile, VARIANT, long *pidTopic)
{
    if (!pszHelpFile || !pidTopic)
        return E_POINTER;
    *pszHelpFile = nullptr;
    *pidTopic = 0;
    return S_FALSE;
}

// 0x7FF72FD666C CFlip3DAccessible::get_accFocus
STDMETHODIMP CFlip3DAccessible::get_accFocus(VARIANT *pvarChild)
{
    if (!pvarChild)
        return E_POINTER;
    CDwmLock lock;
    if (GetChildrenCount() <= 0)
        return DISP_E_MEMBERNOTFOUND;
    VariantInit(pvarChild);
    pvarChild->vt = VT_I4;
    pvarChild->lVal = 1;
    return S_OK;
}

// 0x7FF72FD6718 CFlip3DAccessible::get_accSelection
STDMETHODIMP CFlip3DAccessible::get_accSelection(VARIANT *pvarChildren)
{
    if (!pvarChildren)
        return E_POINTER;
    VariantInit(pvarChildren);
    pvarChildren->vt = VT_EMPTY;
    return S_OK;
}

// 0x7FF72FD66EC CFlip3DAccessible::get_accDefaultAction
STDMETHODIMP CFlip3DAccessible::get_accDefaultAction(VARIANT, BSTR *pszDefaultAction)
{
    if (!pszDefaultAction)
        return E_POINTER;
    return GetString(c_idsFlip3DDefaultAction, pszDefaultAction);
}

// 0x7FF72FD6138 CFlip3DAccessible::accSelect
// Taking the focus rotates the window to the front.
STDMETHODIMP CFlip3DAccessible::accSelect(long flagsSelect, VARIANT varChild)
{
    if (varChild.vt != VT_I4 || !(flagsSelect & SELFLAG_TAKEFOCUS))
        return E_INVALIDARG;
    CDwmLock lock;
    HRESULT hr = E_INVALIDARG;
    if (varChild.lVal)
    {
        hr = DISP_E_MEMBERNOTFOUND;
        CFlip3D *pFlip3D = Desk()->m_pFlip3D;
        if (pFlip3D)
        {
            Flip3DWindow *pWindow = pFlip3D->GetWindowByIndex(varChild.lVal - 1);
            if (pWindow)
            {
                pFlip3D->BeginRotateToWindow(pWindow);
                hr = S_OK;
            }
        }
    }
    return hr;
}

// 0x7FF72FD5F3C CFlip3DAccessible::accLocation
STDMETHODIMP CFlip3DAccessible::accLocation(long *pxLeft, long *pyTop, long *pcxWidth, long *pcyHeight,
                                            VARIANT varChild)
{
    HRESULT hr = E_INVALIDARG;
    if (!pxLeft || !pyTop || !pcxWidth || !pcyHeight || varChild.vt != VT_I4)
        return hr;
    if (varChild.lVal)
    {
        if (varChild.lVal - 1 >= 0)
            hr = GetFlip3DWindowBoundingBox(varChild.lVal - 1, pxLeft, pyTop, pcxWidth, pcyHeight);
        return hr;
    }
    RECT rc;
    if (GetWindowRect(Desk()->m_hwndFlip3DHook, &rc))
    {
        *pxLeft = rc.left;
        *pyTop = rc.top;
        *pcxWidth = rc.right - rc.left < 0 ? 0 : rc.right - rc.left;
        *pcyHeight = rc.bottom - rc.top < 0 ? 0 : rc.bottom - rc.top;
        hr = S_OK;
    }
    return hr;
}

// 0x7FF72FD6030 CFlip3DAccessible::accNavigate
// Next and previous wrap around the windows.
STDMETHODIMP CFlip3DAccessible::accNavigate(long navDir, VARIANT varStart, VARIANT *pvarEndUpAt)
{
    if (!pvarEndUpAt)
        return E_POINTER;
    if (varStart.vt != VT_I4)
        return E_INVALIDARG;
    CDwmLock lock;
    HRESULT hr = DISP_E_MEMBERNOTFOUND;
    LONG start = varStart.lVal;
    LONG count = GetChildrenCount();
    LONG index;
    if (!start)
    {
        if (navDir == NAVDIR_FIRSTCHILD)
            index = 1;
        else if (navDir == NAVDIR_LASTCHILD)
            index = count;
        else
            return E_INVALIDARG;
    }
    else
    {
        if (start <= 0 || start > count)
            return hr;
        switch (navDir)
        {
        case NAVDIR_DOWN:
        case NAVDIR_RIGHT:
        case NAVDIR_NEXT:
            index = start < count ? start + 1 : 1;
            break;
        case NAVDIR_UP:
        case NAVDIR_LEFT:
        case NAVDIR_PREVIOUS:
            index = start > 1 ? start - 1 : count;
            break;
        default:
            return E_INVALIDARG;
        }
    }
    SetWindowIndex(index, pvarEndUpAt);
    return S_OK;
}

// 0x7FF72FD61C0 CFlip3DAccessible::accHitTest
// A window, the view itself (inside the virtual screen), or nothing (S_FALSE).
STDMETHODIMP CFlip3DAccessible::accHitTest(long xLeft, long yTop, VARIANT *pvarChild)
{
    CDwmLock lock;
    CFlip3D *pFlip3D = Desk()->m_pFlip3D;
    if (!pFlip3D)
        return DISP_E_MEMBERNOTFOUND;
    POINT pt = { xLeft, yTop };
    LONG index;
    Flip3DWindow *pHit = pFlip3D->HitTest3DScene(pt);
    if (pHit)
        index = (LONG)pFlip3D->DistanceBetween(pFlip3D->GetFrontWindow(), pHit, false) + 1;
    else if (PtInRect(&pFlip3D->m_rcVirtualScreen, pt))
        index = 0;
    else
        return S_FALSE;
    SetWindowIndex(index, pvarChild);
    return S_OK;
}

// 0x7FF72FD62A0 CFlip3DAccessible::accDoDefaultAction
// Switches to the window.
STDMETHODIMP CFlip3DAccessible::accDoDefaultAction(VARIANT varChild)
{
    if (varChild.vt != VT_I4 || !varChild.lVal)
        return E_INVALIDARG;
    CDwmLock lock;
    HRESULT hr = DISP_E_MEMBERNOTFOUND;
    CFlip3D *pFlip3D = Desk()->m_pFlip3D;
    if (pFlip3D)
    {
        Flip3DWindow *pWindow = pFlip3D->GetWindowByIndex(varChild.lVal - 1);
        if (pWindow)
        {
            hr = pFlip3D->SelectWindow(pWindow);
            if (FAILED(hr))
                MilTrace(hr, 0x134);
        }
    }
    return hr;
}

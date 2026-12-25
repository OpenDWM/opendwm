// docs/CMediaControl.md: the media-control shared block.

#include "CMediaControl.h"

CMediaControl *g_pMediaControl = nullptr;

// 0x7FF4E154AE0 CMediaControl::CMediaControl
CMediaControl::CMediaControl() : m_hMapping(nullptr), m_pView(nullptr)
{
}

// 0x7FF4E154C98 CMediaControl::~CMediaControl
CMediaControl::~CMediaControl()
{
    UnmapViewOfFile(m_pView);
    m_pView = nullptr;
    CloseHandle(m_hMapping);
    m_hMapping = nullptr;
}

// 0x7FF4E154B40 CMediaControl::Initialize
// Creates the mapping (E_FAIL when the name is already taken), zeroes it and sets the version to 3.
HRESULT CMediaControl::Initialize(const WCHAR *pszName)
{
    if (!pszName)
        return E_INVALIDARG;
    m_hMapping = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, 0x7C, pszName);
    if (m_hMapping)
    {
        if (GetLastError() == ERROR_ALREADY_EXISTS)
        {
            CloseHandle(m_hMapping);
            m_hMapping = nullptr;
            return E_FAIL;
        }
        m_pView = (BYTE *)MapViewOfFile(m_hMapping, FILE_MAP_READ | FILE_MAP_WRITE, 0, 0, 0);
        if (m_pView)
        {
            memset(m_pView, 0, 0x7C);
            *(DWORD *)m_pView = 3;
            return S_OK;
        }
    }
    return HRESULT_FROM_WIN32(GetLastError());
}

// 0x7FF4E154C0C CMediaControl::Create
HRESULT CMediaControl::Create(const WCHAR *pszName, CMediaControl **ppControl)
{
    UNREFERENCED_PARAMETER(ppControl);     // the binary only sets g_pMediaControl
    if (!pszName)
        return E_INVALIDARG;
    void *pv = WPF::g_pProcessHeap->Alloc(sizeof(CMediaControl));
    CMediaControl *pControl = pv ? new (pv) CMediaControl() : nullptr;
    if (!pControl)
        return E_OUTOFMEMORY;
    HRESULT hr = pControl->Initialize(pszName);
    if (SUCCEEDED(hr))
        g_pMediaControl = pControl;
    else
        delete pControl;
    return hr;
}

// 0x7FF4E154CD8 CMediaControl::GetDataPtr
// The global instance's block (whatever `this` is).
CMediaControlFile *CMediaControl::GetDataPtr()
{
    return (CMediaControlFile *)(g_pMediaControl->m_pView + 4);
}

// 0x7FF4E154CF0 CMediaControl::UpdateMaxValuePair
void CMediaControl::UpdateMaxValuePair(DWORD *pdwMax, DWORD *pdwValue)
{
    if (*pdwValue > *pdwMax)
        InterlockedExchange((volatile LONG *)pdwMax, *pdwValue);
    InterlockedExchange((volatile LONG *)pdwValue, 0);
}

// 0x7FF4E154D08 CMediaControl::UpdatePerFrameCounters
void CMediaControl::UpdatePerFrameCounters()
{
    BYTE *pView = g_pMediaControl->m_pView;
    g_pMediaControl->UpdateMaxValuePair((DWORD *)(pView + 92), (DWORD *)(pView + 88));
    g_pMediaControl->UpdateMaxValuePair((DWORD *)(pView + 100), (DWORD *)(pView + 96));
}

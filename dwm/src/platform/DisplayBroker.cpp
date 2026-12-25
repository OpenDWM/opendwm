// The session's display broker on 19041-19045 (DisplayBroker.h).

#include "platform/DisplayBroker.h"

#include <windows.h>
#include <inspectable.h>

#include "platform/Hosted.h"
#include "platform/Platform.h"
#include "platform/Takeover.h"

namespace
{
// DispBrokerDesktop::ISessionBrokerInstance, from DispBroker.Desktop.dll 19041 (public symbols): an IInspectable with
// Initialize (+0x30) and Uninitialize (+0x38) (winrt::impl::produce<SessionBrokerInstance, ISessionBrokerInstance>).
// Its IID is the one 19041's uDWM asks RoActivateInstance's result for (0x18004D8B0).
struct ISessionBrokerInstance : IInspectable
{
    virtual HRESULT STDMETHODCALLTYPE Initialize() = 0;
    virtual HRESULT STDMETHODCALLTYPE Uninitialize() = 0;
};
const IID c_iidSessionBrokerInstance = {0x34fbadee, 0x1168, 0x5c61, {0xb4, 0xb8, 0x82, 0x3a, 0x75, 0xf5, 0x0f, 0xbc}};
const WCHAR c_szSessionBrokerInstance[] = L"DispBrokerDesktop.SessionBrokerInstance";

typedef HRESULT(WINAPI *PFN_CoInitializeEx)(void *pvReserved, DWORD dwCoInit);
typedef void(WINAPI *PFN_CoUninitialize)();
typedef HRESULT(WINAPI *PFN_WindowsCreateStringReference)(PCWSTR psz, UINT32 cch, HSTRING_HEADER *pHeader,
                                                          HSTRING *phstr);
typedef HRESULT(WINAPI *PFN_RoActivateInstance)(HSTRING hstrClassId, IInspectable **ppInstance);

HANDLE s_hStop;
HANDLE s_hThread;

HRESULT ActivateBroker(ISessionBrokerInstance **ppBroker)
{
    *ppBroker = nullptr;
    PFN_WindowsCreateStringReference pfnCreateReference =
        PLATFORM_CALL(WindowsCreateStringReference, PFN_WindowsCreateStringReference);
    PFN_RoActivateInstance pfnActivate = PLATFORM_CALL(RoActivateInstance, PFN_RoActivateInstance);
    if (!pfnCreateReference || !pfnActivate)
        return HRESULT_FROM_WIN32(ERROR_PROC_NOT_FOUND);

    HSTRING_HEADER header;
    HSTRING hstrClassId = nullptr;
    HRESULT hr = pfnCreateReference(c_szSessionBrokerInstance, ARRAYSIZE(c_szSessionBrokerInstance) - 1, &header,
                                    &hstrClassId);
    if (FAILED(hr))
        return hr;
    IInspectable *pInstance = nullptr;
    hr = pfnActivate(hstrClassId, &pInstance);
    if (FAILED(hr))
        return hr;
    hr = pInstance->QueryInterface(c_iidSessionBrokerInstance, reinterpret_cast<void **>(ppBroker));
    pInstance->Release();
    return hr;
}

DWORD WINAPI BrokerThread(void *)
{
    PFN_CoInitializeEx pfnCoInitializeEx = PLATFORM_CALL(CoInitializeEx, PFN_CoInitializeEx);
    PFN_CoUninitialize pfnCoUninitialize = PLATFORM_CALL(CoUninitialize, PFN_CoUninitialize);
    if (!pfnCoInitializeEx || !pfnCoUninitialize)
    {
        Hosted::Log(L"display broker: no COM");
        return 0;
    }
    HRESULT hr = pfnCoInitializeEx(nullptr, COINIT_MULTITHREADED);
    if (FAILED(hr))
    {
        Hosted::Log(L"display broker: COM 0x%08X", hr);
        return 0;
    }

    ISessionBrokerInstance *pBroker = nullptr;
    hr = ActivateBroker(&pBroker);
    if (SUCCEEDED(hr))
        hr = pBroker->Initialize();     // On failure it has uninitialized itself.
    Hosted::Log(L"display broker: started 0x%08X", hr);
    if (SUCCEEDED(hr))
    {
        WaitForSingleObject(s_hStop, INFINITE);
        hr = pBroker->Uninitialize();
        Hosted::Log(L"display broker: stopped 0x%08X", hr);
    }
    if (pBroker)
        pBroker->Release();
    pfnCoUninitialize();
    return 0;
}
}

bool Platform::HostsDisplayBroker()
{
    DWORD build = GetOsBuild();
    return build >= c_build19041 && build <= c_build19045 && Takeover::IsTakeover();
}

void Platform::StartDisplayBroker()
{
    if (!HostsDisplayBroker() || s_hThread)
        return;
    s_hStop = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!s_hStop)
        return;
    s_hThread = CreateThread(nullptr, 0, BrokerThread, nullptr, 0, nullptr);
    if (!s_hThread)
    {
        Hosted::Log(L"display broker: no thread %u", GetLastError());
        CloseHandle(s_hStop);
        s_hStop = nullptr;
    }
}

void Platform::StopDisplayBroker()
{
    HANDLE hThread = InterlockedExchangePointer(&s_hThread, nullptr);
    if (!hThread)
        return;
    SetEvent(s_hStop);
    if (WaitForSingleObject(hThread, c_msStopDisplayBroker) != WAIT_OBJECT_0)
        Hosted::Log(L"display broker: not stopped after %u ms", c_msStopDisplayBroker);
    CloseHandle(hThread);
}

#include "CWmiInstance.h"

#include "DwmImports.h"
#include "Globals.h"
#include "Instrumentation.h"

// The original's buffer comes from msvcrt's operator new[] and delete[], not WPF's heap. The compiler turns any use of those
// into the scalar forms, so they are reached by name.
extern "C" void *__cdecl MsvcrtNewArray(size_t cb);
extern "C" void __cdecl MsvcrtDeleteArray(void *pv);
#pragma comment(linker, "/alternatename:MsvcrtNewArray=??_U@YAPEAX_K@Z")
#pragma comment(linker, "/alternatename:MsvcrtDeleteArray=??_V@YAXPEAX@Z")

// What the results of WmiOpenBlock and WmiQuerySingleInstanceW go through: unlike HRESULT_FROM_WIN32, a signed test.
static HRESULT HrFromWmi(ULONG ulResult)
{
    return static_cast<LONG>(ulResult) <= 0 ? static_cast<HRESULT>(ulResult) : static_cast<HRESULT>((ulResult & 0xFFFF) | 0x80070000);
}

// 0x100006ED0 CWmiInstance::CWmiInstance
CWmiInstance::CWmiInstance()
{
    m_hBlock = INVALID_HANDLE_VALUE;
    m_cbBuffer = 0;
    m_pbBuffer = nullptr;
    m_dwVersion = 0;
    memset(m_szInstanceName, 0, sizeof(m_szInstanceName));
}

// 0x100007138 CWmiInstance::~CWmiInstance
CWmiInstance::~CWmiInstance()
{
    Close();
}

// 0x100006F0C CWmiInstance::Open
HRESULT CWmiInstance::Open(const WCHAR *pszInstanceName, const GUID &guid)
{
    static const LONG s_rgExpected[] = {(LONG)0x80070005, (LONG)0x80071068};    // 0x10001B260

    if (m_hBlock != INVALID_HANDLE_VALUE)
        return S_OK;

    SIZE_T cch = 0;
    if (!pszInstanceName || !StringLengthWithin(pszInstanceName, 0x7FFFFFFF, &cch))
    {
        MilInstrumentationCheckHR(5, s_rgExpected, ARRAYSIZE(s_rgExpected), E_INVALIDARG, 0xB2);
        return E_INVALIDARG;
    }

    if (cch > ARRAYSIZE(m_szInstanceName))
    {
        MilInstrumentationCheckHR(5, s_rgExpected, ARRAYSIZE(s_rgExpected), E_UNEXPECTED, 0xB6);
        return E_UNEXPECTED;
    }

    HRESULT hr = StringCchCopyW(m_szInstanceName, ARRAYSIZE(m_szInstanceName), pszInstanceName);
    if (FAILED(hr))
    {
        MilInstrumentationCheckHR(5, s_rgExpected, ARRAYSIZE(s_rgExpected), hr, 0xB9);
        return hr;
    }

    hr = HrFromWmi(WmiOpenBlock(const_cast<GUID *>(&guid), 1, &m_hBlock));
    if (FAILED(hr))
        MilInstrumentationCheckHR(5, s_rgExpected, ARRAYSIZE(s_rgExpected), hr, 0xBB);
    return hr;
}

// 0x100007140 CWmiInstance::Close
void CWmiInstance::Close()
{
    if (m_hBlock != INVALID_HANDLE_VALUE)
        WmiCloseBlock(m_hBlock);

    m_hBlock = INVALID_HANDLE_VALUE;
    m_szInstanceName[0] = 0;
    if (m_pbBuffer)
    {
        MsvcrtDeleteArray(m_pbBuffer);
        m_pbBuffer = nullptr;
    }
    m_cbBuffer = 0;
}

// 0x1000075A4 CWmiInstance::GetCore
HRESULT CWmiInstance::GetCore(void **ppData, SIZE_T cbData)
{
    static const LONG s_rgExpected[] = {(LONG)0x8007106F, (LONG)0x80071068, (LONG)0x80071069};  // 0x10001B268

    if (m_hBlock == INVALID_HANDLE_VALUE)
    {
        MilInstrumentationCheckHR(5, s_rgExpected, ARRAYSIZE(s_rgExpected), E_FAIL, 0x58);
        return E_FAIL;
    }

    ULONG cbSize = 0;
    ULONG ulResult = WmiQuerySingleInstanceW(m_hBlock, m_szInstanceName, &cbSize, nullptr);
    if (ulResult != ERROR_INSUFFICIENT_BUFFER)
    {
        // Success would leave *ppData unset, but WMI cannot return it for no buffer (dwm.md section 10, "Looked at").
        HRESULT hr = HrFromWmi(ulResult);
        if (FAILED(hr))
            MilInstrumentationCheckHR(5, s_rgExpected, ARRAYSIZE(s_rgExpected), hr, 0x8E);
        return hr;
    }

    if (cbSize > m_cbBuffer)
    {
        if (m_pbBuffer)
        {
            MsvcrtDeleteArray(m_pbBuffer);
            m_pbBuffer = nullptr;
        }
        m_cbBuffer = 0;

        m_pbBuffer = static_cast<BYTE *>(MsvcrtNewArray(cbSize));
        if (!m_pbBuffer)
        {
            MilInstrumentationCheckHR(5, s_rgExpected, ARRAYSIZE(s_rgExpected), E_OUTOFMEMORY, 0x69);
            return E_OUTOFMEMORY;
        }
        m_cbBuffer = cbSize;
    }

    ULONG cbRead = m_cbBuffer;
    HRESULT hr = HrFromWmi(WmiQuerySingleInstanceW(m_hBlock, m_szInstanceName, &cbRead, m_pbBuffer));
    if (FAILED(hr))
    {
        MilInstrumentationCheckHR(5, s_rgExpected, ARRAYSIZE(s_rgExpected), hr, 0x75);
        return hr;
    }

    if (cbRead < sizeof(WNODE_SINGLE_INSTANCE_HEAD))
    {
        MilInstrumentationCheckHR(5, s_rgExpected, ARRAYSIZE(s_rgExpected), E_UNEXPECTED, 0x7A);
        return E_UNEXPECTED;
    }

    const WNODE_SINGLE_INSTANCE_HEAD *pNode = reinterpret_cast<const WNODE_SINGLE_INSTANCE_HEAD *>(m_pbBuffer);
    if (cbRead < cbData + pNode->dwDataBlockOffset)
    {
        MilInstrumentationCheckHR(5, s_rgExpected, ARRAYSIZE(s_rgExpected), E_UNEXPECTED, 0x83);
        return E_UNEXPECTED;
    }

    m_dwVersion = pNode->dwVersion;
    *ppData = m_pbBuffer + pNode->dwDataBlockOffset;
    return hr;
}

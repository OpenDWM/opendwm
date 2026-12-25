// What the platform layer reads about a DXGI adapter (Adapters.h).

#include "platform/Adapters.h"

#include "platform/Platform.h"

#include <winternl.h>
#include <d3dkmthk.h>

typedef NTSTATUS(APIENTRY *PFN_D3DKMTOpenAdapterFromLuid)(const D3DKMT_OPENADAPTERFROMLUID *);

bool Platform::OpenAdapterByLuid(const LUID &luid, UINT *phAdapter)
{
    PFN_D3DKMTOpenAdapterFromLuid pfnOpen = PLATFORM_CALL(D3DKMTOpenAdapterFromLuid, PFN_D3DKMTOpenAdapterFromLuid);
    D3DKMT_OPENADAPTERFROMLUID openAdapter = {luid, 0};
    if (!pfnOpen || !NT_SUCCESS(pfnOpen(&openAdapter)))
        return false;
    *phAdapter = openAdapter.hAdapter;
    return true;
}

UINT Platform::GetAdapterDriverVersion(const LUID &luid)
{
    UINT hAdapter = 0;
    if (!OpenAdapterByLuid(luid, &hAdapter))
        return 0;

    UINT uDriverVersion = 0;
    D3DKMT_QUERYADAPTERINFO queryInfo = {};
    queryInfo.hAdapter = hAdapter;
    queryInfo.Type = KMTQAITYPE_DRIVERVERSION;
    queryInfo.pPrivateDriverData = &uDriverVersion;
    queryInfo.PrivateDriverDataSize = sizeof(uDriverVersion);
    NTSTATUS status = D3DKMTQueryAdapterInfo(&queryInfo);
    D3DKMT_CLOSEADAPTER closeAdapter = {hAdapter};
    D3DKMTCloseAdapter(&closeAdapter);
    return NT_SUCCESS(status) ? uDriverVersion : 0;
}

namespace
{
Platform::PFN_QueryAdapterTypeForTests s_pfnQueryAdapterTypeForTests;
}

bool Platform::IsIndirectDisplayAdapter(UINT hAdapter)
{
    if (IsWin7())
        return false;

    D3DKMT_ADAPTERTYPE type = {};
    NTSTATUS status;
    if (s_pfnQueryAdapterTypeForTests)
    {
        status = s_pfnQueryAdapterTypeForTests(hAdapter, &type.Value);
    }
    else
    {
        D3DKMT_QUERYADAPTERINFO queryInfo = {};
        queryInfo.hAdapter = hAdapter;
        queryInfo.Type = KMTQAITYPE_ADAPTERTYPE;
        queryInfo.pPrivateDriverData = &type;
        queryInfo.PrivateDriverDataSize = sizeof(type);
        status = D3DKMTQueryAdapterInfo(&queryInfo);
    }
    return NT_SUCCESS(status) && type.IndirectDisplayDevice;
}

void Platform::SetAdapterTypeQueryForTests(PFN_QueryAdapterTypeForTests pfnQuery)
{
    s_pfnQueryAdapterTypeForTests = pfnQuery;
}

#pragma once

// docs/CTransportHelpers.md: the session's transport attributes (dwmapi's DwmGetTransportAttributes) and the default
// transport type.

#include "milcore.h"

class CTransportHelpers
{
public:
    static HRESULT GetDefaultTransportTypes(MIL_TRANSPORT_PARAMETERS *pParameters);
    static HRESULT GetTransportParameters(int *pfIsRemoting, int *pfIsConnected, ULONG *pGeneration);
};

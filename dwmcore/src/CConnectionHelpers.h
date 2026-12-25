#pragma once

// docs/CConnectionHelpers.md: builds transports from MIL_TRANSPORT_PARAMETERS and wraps them in client connections.

#include "milcore.h"

class CMilConnection;
class CMilConnectionManager;
class CMILTransportGroup;
struct IMilCommandTransport;

class CConnectionHelpers
{
public:
    static HRESULT CreateConnectionFromTransport(IMilCommandTransport *pTransport,
                                                 const MIL_TRANSPORT_PARAMETERS *pParameters,
                                                 CMilConnection **ppConnection);
    static HRESULT CreatePacketTransport(CMilConnectionManager *pManager, const MIL_TRANSPORT_PARAMETERS *pParameters,
                                         IMilCommandTransport **ppTransport);
    static HRESULT CreateTransportParameters(bool fLocal, MIL_TRANSPORT_PARAMETERS **ppParameters,
                                             unsigned __int64 *pcbParameters);

private:
    static HRESULT InitializeTransportGroup(IMilCommandTransport *pTransport,
                                            const MIL_TRANSPORT_PARAMETERS *pParameters, CMILTransportGroup **ppGroup);
};

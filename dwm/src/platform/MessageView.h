#pragma once

// PORT10: a message's own view (docs/win10-19041-plan.md §6, 2026-12-19). Windows 7's dwmapi, and 10240's and 19041's
// as shared/dll has them, hand a request's extra data (a blur region, an iconic bitmap, a transition bitmap, the
// windows of a shared virtual desktop visual) in the view of their connection: NtConnectPort's client view, which
// CPortBase::PortCompleteConnect maps into PORT_CONTEXT::view. A serviced 19041 dwmapi (19041.7811 in the LTSC VM)
// connects with NtAlpcConnectPort and no view, and sends the data as an ALPC view attribute of the message itself
// (CPortClient::SendComplexSyncRequest 0x18000B0C4); its dwmredir (19041.7417) asks for that attribute on every receive
// (CPortBase::PortThreadInternal 0x180002250) and hands it on as a REMOTE_PORT_VIEW (CSessionPort, CWindowManager::
// ProcessSyncLpc). On every build after Windows 7 the receive shim (Imports.cpp) asks for it too, and the dispatch
// takes it from here.

#include "LpcTypes.h"

namespace MessageView
{
// The view the handlers of pMessage read: the one the message brought, if the receive shim got one with it, else the
// connection's (pConnectionView). Valid while the message is dispatched.
const REMOTE_PORT_VIEW *Of(const PORT_MESSAGE *pMessage, const REMOTE_PORT_VIEW *pConnectionView);
}

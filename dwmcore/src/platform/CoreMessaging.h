#pragma once

// PORT10: CoreMessaging's private interfaces, the slots dwmcore's platform layer calls: the applications' messages
// (AppMessages.cpp) and the Master Input Thread's message loop (MitInput.cpp). The slots are read from 10240's
// CoreMessaging.dll (10.0.10240.21002, public PDB; shared/dll/win10_10240/coremessaging), whose export adapters name
// each one, and the 19041 ones from 19041's dwmcore and CoreMessaging.dll as each says.

#include <windows.h>
#include <stddef.h>
#include <unknwn.h>

namespace CoreMessaging
{
struct IMessageSession;
struct IMessageLoopExtensions;
struct ConversationCallbacks;

// IExportMessageSession (CoreMessaging's IExportMessageSession$X__ExportAdapter, vtable 0x180088138).
struct IMessageSessionVtbl
{
    HRESULT(STDMETHODCALLTYPE *QueryInterface)(IMessageSession *, REFIID, void **);
    ULONG(STDMETHODCALLTYPE *AddRef)(IMessageSession *);
    ULONG(STDMETHODCALLTYPE *Release)(IMessageSession *);
    void *rgpfn18[2];       // GetMessageRegistrar, GetMessageInfo
    HRESULT(STDMETHODCALLTYPE *GetMessageLoopExtensions)(IMessageSession *, IMessageLoopExtensions **);
    void *pfn30;            // CreatePort (named)
    HRESULT(STDMETHODCALLTYPE *CreatePort)(IMessageSession *, PSECURITY_DESCRIPTOR, IUnknown **ppPort);
    void *rgpfn40[30];      // OpenPort .. GetPrivateInterfaceForCoreUIComponents
    HRESULT(STDMETHODCALLTYPE *CreateConversation)(IMessageSession *, const wchar_t *pszName, IUnknown *pPort,
                                                   UINT itemOwner, UINT restartPolicy, UINT connectionMode,
                                                   ConversationCallbacks *pCallbacks, IUnknown **ppConversation);
};
static_assert(offsetof(IMessageSessionVtbl, GetMessageLoopExtensions) == 0x28, "IMessageSession");
static_assert(offsetof(IMessageSessionVtbl, CreatePort) == 0x38, "IMessageSession");
static_assert(offsetof(IMessageSessionVtbl, CreateConversation) == 0x130, "IMessageSession");
struct IMessageSession
{
    const IMessageSessionVtbl *lpVtbl;
};

// A completion handler of the loop (RegisterThreadCompletionHandler): the completion's ApcContext and KeyContext.
typedef HRESULT(STDMETHODCALLTYPE *PFN_ThreadCompletionHandler)(void *pvCtx, ULONG_PTR apcContext, ULONG_PTR keyContext);

// IExportMessageLoopExtensions (10240's IExportMessageLoopExtensions$X__ExportAdapter, vtable 0x180087F70; Run(mode)
// 0x18001CF80).
struct IMessageLoopExtensionsVtbl
{
    HRESULT(STDMETHODCALLTYPE *QueryInterface)(IMessageLoopExtensions *, REFIID, void **);
    ULONG(STDMETHODCALLTYPE *AddRef)(IMessageLoopExtensions *);
    ULONG(STDMETHODCALLTYPE *Release)(IMessageLoopExtensions *);
    void *pfn18;            // Run(mode, bool)
    HRESULT(STDMETHODCALLTYPE *Run)(IMessageLoopExtensions *, UINT mode);
};
static_assert(offsetof(IMessageLoopExtensionsVtbl, Run) == 0x20, "IMessageLoopExtensions");
struct IMessageLoopExtensions
{
    const IMessageLoopExtensionsVtbl *lpVtbl;
};
// 19041's (IExportMessageLoopExtensions$X__ExportAdapter, vtable 0x1800B2F28; the same in the 19041.7811 guest's):
// Run(mode) moved to +0x18, and +0x20 is Wait(UINT, Win32Handle *, UINT, WaitFlags, WaitStatus *), which writes its
// status through its last argument. RegisterThreadCompletionHandler as 19041 dwmcore's CGlobalMit::Run 0x1800AD780
// calls it. GetMessageLoopExtensions gives the same object as IMessageLoopExtensions *.
struct IMessageLoopExtensions19041;
struct IMessageLoopExtensions19041Vtbl
{
    HRESULT(STDMETHODCALLTYPE *QueryInterface)(IMessageLoopExtensions19041 *, REFIID, void **);
    ULONG(STDMETHODCALLTYPE *AddRef)(IMessageLoopExtensions19041 *);
    ULONG(STDMETHODCALLTYPE *Release)(IMessageLoopExtensions19041 *);
    HRESULT(STDMETHODCALLTYPE *Run)(IMessageLoopExtensions19041 *, UINT mode);
    void *rgpfn20[4];       // Wait, GetIsRunning, UrgentExit, AssumeLoopActive
    HRESULT(STDMETHODCALLTYPE *RegisterThreadCompletionHandler)(IMessageLoopExtensions19041 *, HANDLE hIocp,
                                                                PFN_ThreadCompletionHandler pfn, void *pvCtx);
};
static_assert(offsetof(IMessageLoopExtensions19041Vtbl, Run) == 0x18, "IMessageLoopExtensions19041");
static_assert(offsetof(IMessageLoopExtensions19041Vtbl, RegisterThreadCompletionHandler) == 0x40,
              "IMessageLoopExtensions19041");
struct IMessageLoopExtensions19041
{
    const IMessageLoopExtensions19041Vtbl *lpVtbl;
};

// 19041's IExportMessageSession (19041 dwmcore CPartitionVerticalBlankScheduler 0x180026D24 +40,
// CMessageConversationHost::InitializeServer 0x1800B3E4C: CreatePort at +0x40, CreateConversationEx at +0x120;
// CComposition::Channel_SetConnectionId 0x1800D507C: DisconnectClient at +0xD0; CGlobalMit::Run 0x1800AD780: Run at
// +0xD8).
struct ConversationOptions19041
{
    UINT64 reserved;
    UINT mode;
};
struct IMessageSession19041;
struct IMessageSession19041Vtbl
{
    HRESULT(STDMETHODCALLTYPE *QueryInterface)(IMessageSession19041 *, REFIID, void **);
    ULONG(STDMETHODCALLTYPE *AddRef)(IMessageSession19041 *);
    ULONG(STDMETHODCALLTYPE *Release)(IMessageSession19041 *);
    void *rgpfn18[2];
    HRESULT(STDMETHODCALLTYPE *GetMessageLoopExtensions)(IMessageSession19041 *, IMessageLoopExtensions **);
    void *rgpfn30[2];
    HRESULT(STDMETHODCALLTYPE *CreatePort)(IMessageSession19041 *, PSECURITY_DESCRIPTOR, IUnknown **ppPort);
    void *rgpfn48[17];
    HRESULT(STDMETHODCALLTYPE *DisconnectClient)(IMessageSession19041 *, UINT processId, UINT flags);
    HRESULT(STDMETHODCALLTYPE *Run)(IMessageSession19041 *);
    void *rgpfnE0[8];
    HRESULT(STDMETHODCALLTYPE *CreateConversation)(IMessageSession19041 *, const wchar_t *pszName, IUnknown *pPort,
                                                   const ConversationOptions19041 *pOptions, UINT itemOwner,
                                                   UINT restartPolicy, UINT connectionMode,
                                                   ConversationCallbacks *pCallbacks, UINT *pOutId,
                                                   IUnknown **ppConversation);
};
static_assert(offsetof(IMessageSession19041Vtbl, GetMessageLoopExtensions) == 0x28, "IMessageSession19041");
static_assert(offsetof(IMessageSession19041Vtbl, CreatePort) == 0x40, "IMessageSession19041");
static_assert(offsetof(IMessageSession19041Vtbl, DisconnectClient) == 0xD0, "IMessageSession19041");
static_assert(offsetof(IMessageSession19041Vtbl, Run) == 0xD8, "IMessageSession19041");
static_assert(offsetof(IMessageSession19041Vtbl, CreateConversation) == 0x120, "IMessageSession19041");
struct IMessageSession19041
{
    const IMessageSession19041Vtbl *lpVtbl;
};

// IExportMessageConversationServer (vtable 0x1800883E0 on 10240; 19041 CComposition::Channel_SetConnectionId 0x1800D507C
// calls slot +0x18 with (UINT64 connectionId, UINT processId, UINT *pOutConversation)).
struct IMessageConversationServer;
struct IMessageConversationServerVtbl
{
    HRESULT(STDMETHODCALLTYPE *QueryInterface)(IMessageConversationServer *, REFIID, void **);
    ULONG(STDMETHODCALLTYPE *AddRef)(IMessageConversationServer *);
    ULONG(STDMETHODCALLTYPE *Release)(IMessageConversationServer *);
    HRESULT(STDMETHODCALLTYPE *AttachClient)(IMessageConversationServer *, UINT conversation, UINT processId);
};
struct IMessageConversationServer19041;
struct IMessageConversationServer19041Vtbl
{
    HRESULT(STDMETHODCALLTYPE *QueryInterface)(IMessageConversationServer19041 *, REFIID, void **);
    ULONG(STDMETHODCALLTYPE *AddRef)(IMessageConversationServer19041 *);
    ULONG(STDMETHODCALLTYPE *Release)(IMessageConversationServer19041 *);
    HRESULT(STDMETHODCALLTYPE *AttachClient)(IMessageConversationServer19041 *, UINT64 connectionId, UINT processId,
                                             UINT *pOutConversation);
};
struct IMessageConversationServer
{
    const IMessageConversationServerVtbl *lpVtbl;
};
struct IMessageConversationServer19041
{
    const IMessageConversationServer19041Vtbl *lpVtbl;
};

// A conversation's callbacks (ICallbackMessageConversationHost; CoreMessaging's
// ICallbackMessageConversationHost$X__CallbackAdapter calls these slots). The DWM implements them (AppMessages.cpp).
struct ConversationCallbacksVtbl
{
    HRESULT(STDMETHODCALLTYPE *QueryInterface)(ConversationCallbacks *, REFIID, void **);
    ULONG(STDMETHODCALLTYPE *AddRef)(ConversationCallbacks *);
    ULONG(STDMETHODCALLTYPE *Release)(ConversationCallbacks *);
    HRESULT(STDMETHODCALLTYPE *OnItemMessage)(ConversationCallbacks *, UINT, UINT, void *, void *, UINT);
    HRESULT(STDMETHODCALLTYPE *OnPeerConnected)(ConversationCallbacks *, UINT, UINT, UINT, void **ppContext);
    HRESULT(STDMETHODCALLTYPE *OnPeerDisconnected)(ConversationCallbacks *, UINT, void *pContext);
    HRESULT(STDMETHODCALLTYPE *OnIDFreed)(ConversationCallbacks *, UINT, UINT, void *pContext);
};
struct ConversationCallbacks
{
    const ConversationCallbacksVtbl *lpVtbl;
};
} // namespace CoreMessaging

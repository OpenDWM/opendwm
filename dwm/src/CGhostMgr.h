#pragma once

// docs/CGhostMgr.md: the root of the ghost objects. One instance, requests from win32k through the session port.

#include "CDynamicCountedObjectArray.h"
#include "CGhostProcess.h"
#include "CGhostThread.h"
#include "CGhostWindow.h"
#include "CLock.h"
#include "LpcTypes.h"

// Sent to a ghost when CGhostProcess gets the dialog's window, and by CCrashFrostWindow.
const UINT c_uMsgWerDlgReady = 0x500;

enum GHOSTREQUEST
{
    GhostRequestHung = 1,
    GhostRequestCrashed = 2,            // sync
    GhostRequestSiblingFrost = 3,       // from this process only
    GhostRequestWerDialog = 4,
};

// docs/dwm.md section 7. The offsets are unaligned for a HWND on their own, and aligned at +0x2C of GHOSTMSG.
#pragma pack(push, 4)
struct GHOSTINFO
{
    DWORD dwRequest;        // +0x00 GHOSTREQUEST
    HWND hWnd;              // +0x04
    DWORD dwProcessId;      // +0x0C
    DWORD dwThreadId;       // +0x10
    HWND hWndOther;         // +0x14
    ULONGLONG ullReply;     // +0x1C
};
#pragma pack(pop)
static_assert(sizeof(GHOSTINFO) == 0x24, "GHOSTINFO layout");

struct GHOSTMSG
{
    PORT_MESSAGE header;    // +0x00
    DWORD dwCommand;        // +0x28 0x40000036
    GHOSTINFO info;         // +0x2C
};
static_assert(sizeof(GHOSTMSG) == 0x50, "GHOSTMSG layout");

class CGhostMgr : public CCountedObject
{
public:
    CGhostMgr();
    ~CGhostMgr() override;

    BOOL HandleRequest(const GHOSTINFO *pInfo, GHOSTMSG *pMsg, CGhostWindow **ppGhost);

    static HRESULT Initialize();
    static CGhostMgr *GetInstance();
    static HRESULT Cleanup();
    static void SetInShutdown();

    static UINT s_uHangRepMsg;          // 0x10001A178
    static BOOL s_bSuperclassed;        // 0x10001A17C
    static CGhostMgr *s_pgm;            // 0x10001A230
    static BOOL s_bInShutdown;          // 0x10001B518

private:
    CGhostProcess *FindGhostProcess(DWORD dwProcessId);
    CGhostThread *FindGhostThread(const WCHAR *pszDesktop);
    void CleanupGhostThreads(BOOL fWait);
    void CleanupGhostProcs();

    CLock m_lock;                       // +0x10
    CDynamicCountedObjectArray m_rgThreads;     // +0x38
    CDynamicCountedObjectArray m_rgProcesses;   // +0x58
};
static_assert(sizeof(CGhostMgr) == 0x78, "CGhostMgr layout");

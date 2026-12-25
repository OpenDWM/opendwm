#pragma once

// A fake dwmcore: implements the Mil* exports udwm imports and records every call, so tests can check the
// exact command bytes against the layouts in the docs.

#include "milcore.h"

enum FakeCallKind
{
    FakeCreate,         // CreateOrAddRefOnChannel allocating a new handle
    FakeAddRef,         // CreateOrAddRefOnChannel on an existing handle
    FakeRelease,
    FakeCommand,        // SendCommand, or a Begin/Append/End sequence
    FakeBitmapSource,   // SendCommandBitmapSource
    FakeCommit,         // MilChannel_CommitChannel
};

struct FakeCall
{
    FakeCallKind kind;
    MIL_CHANNEL__ *pChannel;
    UINT handle;            // resource handle (Create/AddRef/Release/BitmapSource)
    UINT type;              // resource type (Create)
    UINT cbHeader;          // Begin/End: the header size (SendCommand: the whole command)
    UINT cbDeclaredPayload; // Begin/End: the payload size passed to BeginCommand
    UINT cb;                // bytes recorded in data (header + appended payload)
    UINT bitmapWidth, bitmapHeight;
    BYTE data[8192];
};

struct FakeDwmcore
{
    static void Reset();
    static UINT GetCallCount();
    static const FakeCall &GetCall(UINT i);
    static UINT CountLiveHandles();
    static bool Overflowed();   // more calls or handles than the recorder holds

    // MilChannel_SendSyncCommand: E_NOTIMPL, unless a test gives the reply it copies (cb bytes; nullptr: E_NOTIMPL
    // again, as Reset does). The last sync command is kept either way.
    static void SetSyncReply(const void *pReply, UINT cb);
    static const BYTE *LastSyncCommand(UINT *pcb);

    // What creating a resource returns; not S_OK: none is made. S_OK after Reset.
    static void SetCreateResult(HRESULT hr);

    // MilInput_HitTestMouse: over the top-level window hwndTop in rc (screen coordinates) a button going down, and with
    // fMoves the rest of the mouse, goes to hSink (duplicated per hit; the caller keeps hSink), whose visual has its origin
    // at rc's; none after Reset. LastDragQuery: the last
    // top-level window asked about.
    static const UINT c_interactionId = 77;
    static void SetDragRegion(HWND hwndTop, const RECT &rc, HANDLE hSink, bool fMoves = false);
    static HWND LastDragQuery();

    // Typed access to a recorded command.
    template <typename T>
    static const T *Command(UINT i) { return (const T *)GetCall(i).data; }
};

MIL_CHANNEL__ *const g_pFakeChannel = (MIL_CHANNEL__ *)(ULONG_PTR)0x1000;


#pragma once

// The 10240 port tape (docs/win10-plan.md, Phase 3): every message the genuine 10240 DWM receives on its one LPC port
// ([\Sessions\<n>]\Windows\DwmApiPort, which carries both win32k's kernel stream and dwmapi's requests) and every reply
// it sends, in order. Recorded in the 10240 VM by dwmtape10.dll inside the genuine dwm.exe (tools/win10/tape10/).
// Tapes are generated, never committed: shared/tapes10/.
//
// Layout, little-endian:
//   Tape10Header
//   Tape10Record, followed by cbMessage bytes of the PORT_MESSAGE (0x28-byte header + data), repeated
// A record's size is sizeof(Tape10Record) + cbMessage, padded to 8.
//
// DirectComposition records (docs/dcomp-plan.md, D0): the recorder also wraps the DComp frame calls of 10240's dwmcore
// and dwmredir, in the same tape, so their order against the port messages is kept. Their payloads carry their own
// sizes and cbMessage is 0; a reader that wants port messages only skips them by cbRecord (version 1 readers do).
//   Tape10DCompCall:  Tape10DCompCall, then cbBlob bytes (per ordinal, below)
//   Tape10DCompBatch: Tape10DCompBatch, then cBlocks of {UINT32 cb; cb bytes; padding to 4}: one entry of the frame's
//                     header list (NtDCompositionGetConnectionBatch), written right after that call's record

#include <windows.h>

#define TAPE10_MAGIC   0x30315450414D5744ull   // "DWMAPT10"
#define TAPE10_VERSION 1

struct Tape10Header
{
    UINT64 magic;           // TAPE10_MAGIC
    UINT32 version;         // TAPE10_VERSION
    UINT32 osBuild;         // KUSER_SHARED_DATA NtBuildNumber & 0xFFFF
    UINT64 qpcFrequency;
    UINT32 pid;             // the recorded dwm.exe
    UINT32 sessionId;
    UINT64 startFileTime;   // UTC
};

enum Tape10RecordType : UINT16
{
    Tape10Receive = 1,      // NtReplyWaitReceivePort returned a message (status >= 0)
    Tape10ReceiveFail = 2,  // NtReplyWaitReceivePort failed; no message
    Tape10Reply = 3,        // NtReplyPort, or the reply argument of NtReplyWaitReceivePort; status = its result
    Tape10Note = 4,         // the recorder's own text (ASCII), e.g. which imports it wrapped
    Tape10DComp = 5,        // a dcomp.dll system call of the DWM; status = its result
    Tape10DCompHeader = 6,  // one UCE_RDP_HEADER of a frame's batch list, with its commands
};

struct Tape10Record
{
    UINT32 cbRecord;        // including this header and the padding
    UINT16 type;            // Tape10RecordType
    UINT16 cbMessage;       // bytes that follow (the PORT_MESSAGE as received/sent, capped at 0x200)
    UINT32 seq;
    UINT32 tid;
    INT32 status;           // NTSTATUS of the call
    UINT32 reserved;
    UINT64 qpc;
    UINT64 portContext;     // the PORT_CONTEXT* the receive returned (0 for kernel messages)
};

// A dcomp.dll system call (10240 ordinals; the 10240 dwmcore or dwmredir call site's arguments). After the call, outs[]
// holds what it wrote through its out pointers, and the blob holds a buffer:
//   510 NtTokenManagerOpenSectionAndEvents(&section, &cbSection, &event, &event2): outs = the four values
//  1000 NtDCompositionCreateConnection(event, &connection): outs[0] = connection
//  1001 NtDCompositionGetConnectionBatch(connection, &frameId, &headers): outs = {frameId, headers}; a Tape10DCompBatch
//       record per header follows
//  1002 NtDCompositionDestroyConnection(), 1004 NtDCompositionDestroyChannel(channel),
//  1006 NtDCompositionSubmitDWMBatch(channel, batch): arguments only
//  1003 NtDCompositionCreateDwmChannel(&channel): outs[0] = channel
//  1007 NtDCompositionBeginFrame(connection, &info, &frameId): outs[0] = frameId; blob = info (40 bytes)
//  1008 NtDCompositionGetFrameSurfaceUpdates(&frameId, &count, &more): outs = {frameId, count, more}; blob = count
//       CSM_SURFACE_UPDATE records (264 bytes each), from the token section (510) at offset 0
//  1009 NtDCompositionGetFrameLegacyTokens(&frameId, &count, &more): outs = {frameId, count, more}
//  1011 NtDCompositionConfirmFrame(connection, &frameId), 1013 NtDCompositionDiscardFrame(connection, &frameId):
//       outs[0] = frameId
//  1012 NtDCompositionRetireFrame(connection, &frameId, &stats): outs[0] = frameId; blob = stats (32 bytes)
//  1014 NtDCompositionReferenceSharedResourceOnDwmChannel(dwmChannel, handle, type, &channel, &resource) (dwmredir):
//       outs = {channel, resource}
struct Tape10DCompCall
{
    UINT32 ordinal;         // dcomp.dll export ordinal
    UINT32 cbBlob;          // bytes that follow
    UINT64 args[5];         // as passed
    UINT64 outs[4];
};

// One entry of NtDCompositionGetConnectionBatch's list. The blocks: type 7 (an application channel's batch), the
// cbData bytes at data; type 8 (a DWM channel's batch, the batch object the DWM submitted), each data block's written
// bytes in list order (CDataStreamBlock: GetWrittenSize, GetData); types 5 and 6 (channel opened/closed): none.
struct Tape10DCompBatch
{
    UINT64 frameId;
    BYTE header[40];        // the UCE_RDP_HEADER as returned: {type, size, next @+8, channel @+16, data @+24, cbData @+32}
    UINT32 cBlocks;
    UINT32 reserved;
};

static_assert(sizeof(Tape10Header) == 40, "Tape10Header");
static_assert(sizeof(Tape10Record) == 40, "Tape10Record");
static_assert(sizeof(Tape10DCompCall) == 80, "Tape10DCompCall");
static_assert(sizeof(Tape10DCompBatch) == 56, "Tape10DCompBatch");

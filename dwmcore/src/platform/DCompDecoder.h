#pragma once

// PORT10: the DirectComposition decoder (docs/dcomp-plan.md §5.1, D2). The kernel's application channels become server
// channels of ours on the desktop composition, and each of their commands becomes OpenDWM's (milcore.h), run through
// the composition's dispatcher with its checks, in the kernel's order. The translation is the build's data
// (DCompStream.h, DComp<build>.inl); the decoder keeps no state per resource: the kernel's handles are the handles of
// our channel for the same kernel channel, and what a resource is lives in dwmcore's resources.
//
// The kernel numbers its channels from 1; ours are c_firstChannelId + that number, above the ids our own clients' channels
// take. Everything runs on the composition thread (KernelFrame::Begin).

#include <windows.h>

#include "platform/DCompStream.h"

class CComposition;
class CMilSlaveHandleTable;
class CMilVisual;

namespace DCompDecoder
{
const UINT c_firstChannelId = 0x1000;       // the composition takes ids below 0x10000

// What became of a command.
enum Result
{
    Decoded,        // run on our channel (a failed check is counted), or acted on (PARTITION_FORCERENDER)
    Dropped,        // ignored, unsupported, synchronization, or on a resource the decoder does not create
    Unknown,        // no row, or a size its row does not allow
};

struct Counts
{
    UINT64 opened, closed, commands, decoded, failed, ignored, unsupported, uncreated, unknown, badSize, partial;
};

// The kernel opened or closed a channel. A channel's commands open it too, when its opening was not seen.
void OpenChannel(CComposition *pComposition, UINT channel);
void CloseChannel(CComposition *pComposition, UINT channel);

// One command of an application channel's batch: the item without its size DWORD (opcode first).
Result Decode(CComposition *pComposition, const DCompStream::Format &format, UINT channel, const BYTE *pCommand,
              UINT cbCommand);

// The visual of handle h in the kernel channel's server channel, or nullptr (D2f: a target's system visual).
CMilVisual *FindVisual(UINT channel, UINT h);

// Diagnostics (DCompDump.h): the kernel channels are below ChannelLimit(); the handle table of one, or nullptr.
UINT ChannelLimit();
CMilSlaveHandleTable *ChannelTable(UINT channel);

const Counts &GetCounts();
// Per opcode of the build's (0..255; 256 for the others): commands unsupported, failed, unknown; and the line of the
// last failed check.
UINT64 UnsupportedCount(UINT opcode);
UINT64 FailedCount(UINT opcode);
UINT64 UnknownCount(UINT opcode);
UINT LastFailedLine(UINT opcode);
void LogCounts();

// Every channel closed (its resources released, detached), the counts forgotten.
void Reset();
}

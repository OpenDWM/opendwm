// dwm_translate10 (docs/win10-plan.md, Phase 3): runs a port tape (tools/win10/tape10/tape10.h) through the translator
// (src/platform/Translate.h), with the table of the build the tape was recorded on, and writes the stream the Win7 stack
// would see, in the same tape format:
//   Receive records: what is dispatched (translated, or passed unchanged);
//   Reply records:   what the translator answers itself (ActionAnswer, ActionAnswerThenDispatch).
// Dropped messages are counted, not written. The genuine DWM's own user-mode messages (its own pid) are left
// out: our dwm.exe sends its own, in Win7 form.
//
//   dwm_translate10 <in.tape> [<out.tape>] [--quiet]
//
// Exit code: 0 when every kernel message had a row in the table and every translated message has the size its Win7
// receiver checks; 1 otherwise; 2 on bad input or a build without a table. The report lists counts by id and action.

#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

#include "platform/Translate.h"
#include "../../tools/win10/tape10/tape10.h"

using namespace Translate;

namespace
{
// The Win7 receivers' exact DataLength checks for the kernel ids dwmredir routes (dwmredir/src/Exports.cpp,
// KERNEL_CASE), the udwm ones (udwm/docs/CWindowList.md), and dwm.exe's (dwm/docs/dwm.md §4). 0: variable.
struct Win7Size { UINT id; bool fKernel; USHORT cb; };
const Win7Size c_rgWin7Sizes[] =
{
    { 0x40000002, true, 84 }, { 0x40000003, true, 12 }, { 0x40000004, true, 24 }, { 0x40000005, true, 20 },
    { 0x40000006, true, 92 }, { 0x40000007, true, 16 }, { 0x4000000C, true, 16 }, { 0x40000010, true, 52 },
    { 0x40000011, true, 28 }, { 0x40000012, true, 20 }, { 0x40000013, true, 12 }, { 0x40000014, true, 64 },
    { 0x40000015, true, 20 }, { 0x40000016, true, 12 }, { 0x40000034, true, 20 }, { 0x40000037, true, 20 },
    { 0x4000003F, true, 20 }, { 0x8000000A, true, 12 }, { 0x8000000B, true, 4 },
    { 0x40000001, true, 12 }, { 0x40000008, true, 28 }, { 0x40000009, true, 12 }, { 0x4000000E, true, 12 },
    { 0x4000001A, true, 12 }, { 0x4000002C, true, 16 }, { 0x40000017, true, 52 }, { 0x40000018, true, 156 },
    { 0x80000011, true, 4 }, { 0x80000006, true, 32 }, { 0x4F000023, true, 56 },
    { 0x40000019, false, 36 }, { 0x40000020, false, 36 }, { 0x80000011, false, 12 },
};

int CheckWin7Size(bool fKernel, UINT id, USHORT cb)
{
    for (const Win7Size &s : c_rgWin7Sizes)
    {
        if (s.id == id && s.fKernel == fKernel)
            return s.cb == 0 || s.cb == cb ? 0 : 1;
    }
    if (id == 0x40000029)
        return cb > 24 ? 0 : 1;     // the attribute: more than 24 bytes
    return 0;   // not size-checked here
}

struct Count { UINT id; bool fKernel; bool fSync; Action action; UINT idWin7; UINT c; };
Count s_rgCounts[512];
int s_cCounts;

void Tally(UINT id, bool fKernel, bool fSync, Action action, UINT idWin7)
{
    for (int i = 0; i < s_cCounts; ++i)
    {
        Count &c = s_rgCounts[i];
        if (c.id == id && c.fKernel == fKernel && c.fSync == fSync && c.action == action)
        {
            ++c.c;
            return;
        }
    }
    if (s_cCounts < 512)
        s_rgCounts[s_cCounts++] = { id, fKernel, fSync, action, idWin7, 1 };
}

const char *ActionName(Action a)
{
    switch (a)
    {
    case ActionPass: return "pass";
    case ActionTranslated: return "translate";
    case ActionDrop: return "drop";
    case ActionAnswer: return "answer";
    case ActionAnswerThenDispatch: return "answer+dispatch";
    }
    return "?";
}

void WriteRecord(FILE *f, UINT16 type, const Tape10Record &in, const BYTE *pMsg, UINT32 *pSeq)
{
    if (!f)
        return;
    USHORT cb = (USHORT)(c_cbHeader + DataLength(pMsg));
    if (cb > c_cbMaxMessage)
        cb = (USHORT)c_cbMaxMessage;
    Tape10Record r = in;
    r.type = type;
    r.cbMessage = cb;
    r.seq = (*pSeq)++;
    r.cbRecord = (sizeof(r) + cb + 7) & ~7u;
    BYTE pad[8] = {};
    fwrite(&r, sizeof(r), 1, f);
    fwrite(pMsg, cb, 1, f);
    fwrite(pad, r.cbRecord - sizeof(r) - cb, 1, f);
}
}

int main(int argc, char **argv)
{
    if (argc < 2)
    {
        printf("usage: dwm_translate10 <in.tape> [<out.tape>] [--quiet]\n");
        return 2;
    }
    bool fQuiet = false;
    const char *pszOut = nullptr;
    for (int i = 2; i < argc; ++i)
    {
        if (!strcmp(argv[i], "--quiet"))
            fQuiet = true;
        else
            pszOut = argv[i];
    }
    FILE *fin = fopen(argv[1], "rb");
    if (!fin)
    {
        printf("cannot open %s\n", argv[1]);
        return 2;
    }
    fseek(fin, 0, SEEK_END);
    long cbFile = ftell(fin);
    fseek(fin, 0, SEEK_SET);
    BYTE *pb = (BYTE *)malloc(cbFile);
    if (!pb || fread(pb, 1, cbFile, fin) != (size_t)cbFile)
        return 2;
    fclose(fin);
    const Tape10Header *ph = (const Tape10Header *)pb;
    if (cbFile < (long)sizeof(*ph) || ph->magic != TAPE10_MAGIC || ph->version != TAPE10_VERSION)
    {
        printf("%s: not a port tape\n", argv[1]);
        return 2;
    }
    const Table *pTable = TableForBuild(ph->osBuild);
    if (!pTable)
    {
        printf("%s: no message table for build %u (src/platform/Translate.cpp)\n", argv[1], ph->osBuild);
        return 2;
    }
    FILE *fout = pszOut ? fopen(pszOut, "wb") : nullptr;
    if (fout)
        fwrite(ph, sizeof(*ph), 1, fout);

    UINT cReceived = 0, cSelf = 0, cUnknownKernel = 0, cBadSize = 0, cDispatched = 0, cAnswered = 0, cDropped = 0;
    UINT32 seq = 0;
    for (long off = sizeof(*ph); off + (long)sizeof(Tape10Record) <= cbFile;)
    {
        const Tape10Record *pr = (const Tape10Record *)(pb + off);
        if (pr->cbRecord < sizeof(Tape10Record) || off + (long)pr->cbRecord > cbFile)
            break;
        off += pr->cbRecord;
        if (pr->type != Tape10Receive || pr->cbMessage < c_cbHeader)
            continue;
        ++cReceived;
        BYTE msg[c_cbMaxMessage] = {}, reply[c_cbMaxMessage] = {};
        memcpy(msg, pr + 1, pr->cbMessage);
        USHORT type = LpcType(msg) & 0x7FFF;
        bool fKernel = IsKernel(msg), fSync = type == 1;
        if (!fKernel && (type == 1 || type == 3) && *(const ULONG_PTR *)(msg + 8) == ph->pid)
        {
            ++cSelf;
            continue;
        }
        UINT id = DataLength(msg) >= 4 ? MessageIdOf(msg) : 0;
        SyncState sync;
        static State state;    // one for the whole tape
        Action action = Inbound(pTable, msg, ph->pid, reply, &sync, &state);
        UINT idWin7 = 0;
        if (type == 1 || type == 3)
        {
            Classify(pTable, fKernel, fSync, id, &idWin7);
            // A kernel message the table has no row for (or a size it does not know) is an error of the table.
            if (fKernel && !IsKnown(pTable, fKernel, fSync, id, DataLength((const BYTE *)(pr + 1))))
            {
                if (!cUnknownKernel++ || !fQuiet)
                    printf("unknown: K %s %08X len %u\n", fSync ? "sync" : "async", id,
                           DataLength((const BYTE *)(pr + 1)));
            }
            Tally(id, fKernel, fSync, action, idWin7);
        }
        switch (action)
        {
        case ActionPass:
        case ActionTranslated:
            if (action == ActionTranslated && CheckWin7Size(fKernel, MessageIdOf(msg), DataLength(msg)))
            {
                ++cBadSize;
                printf("size: %u %08X -> Win7 %08X len %u\n", ph->osBuild, id, MessageIdOf(msg), DataLength(msg));
            }
            ++cDispatched;
            WriteRecord(fout, Tape10Receive, *pr, msg, &seq);
            break;
        case ActionDrop:
            ++cDropped;
            break;
        case ActionAnswer:
            ++cAnswered;
            WriteRecord(fout, Tape10Reply, *pr, reply, &seq);
            break;
        case ActionAnswerThenDispatch:
            ++cAnswered;
            ++cDispatched;
            WriteRecord(fout, Tape10Reply, *pr, reply, &seq);
            WriteRecord(fout, Tape10Receive, *pr, msg, &seq);
            break;
        }
    }
    if (fout)
        fclose(fout);

    if (!fQuiet)
    {
        printf("%-4s %-5s %-10s %-10s %-16s %s\n", "src", "kind", "id", "Win7 id", "action", "count");
        for (int i = 0; i < s_cCounts; ++i)
        {
            const Count &c = s_rgCounts[i];
            printf("%-4s %-5s %08X   %08X   %-16s %u\n", c.fKernel ? "K" : "U", c.fSync ? "sync" : "async", c.id,
                   c.idWin7, ActionName(c.action), c.c);
        }
    }
    printf("%s: %u received, %u own (skipped), %u dispatched, %u answered, %u dropped, %u kernel unknown, "
           "%u bad sizes\n", argv[1], cReceived, cSelf, cDispatched, cAnswered, cDropped, cUnknownKernel, cBadSize);
    free(pb);
    return cUnknownKernel || cBadSize ? 1 : 0;
}

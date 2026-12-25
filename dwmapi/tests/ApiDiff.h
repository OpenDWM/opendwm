#pragma once

// The engine of LocalApiTests.cpp (docs/plan.md "One engine, many rows"): the exports that answer from win32k or from
// this process alone, as applications see them. A script runs once against the original (exports by ordinal, internal
// functions by IDA address) and once against ours, each from an empty trace, and the traces must match: every faked
// import call with its arguments, every ETW event (descriptor and payload), every stack capture (hr and line), and
// whatever the script records of results and out-parameters.

#include <windows.h>

#include "Etw.h"
#include "Fakes.h"
#include "Instrumentation.h"
#include "OrigDwmapi.h"

namespace ApiDiff
{
    struct Side
    {
        bool fOrig;
        StackCaptureFrame *pFrames;
        volatile LONG *pCaptureIndex;
        MCGEN_TRACE_CONTEXT *pDwmApiContext;
        MCGEN_TRACE_CONTEXT *pShellCoreContext;

        // The export of that ordinal: the original's, or ours.
        template <typename F>
        F Export(WORD ordinal, F pfnOurs) const
        {
            return fOrig ? reinterpret_cast<F>(OrigDwmapi::Export(ordinal)) : pfnOurs;
        }

        // An internal function: the original's at its IDA address, or ours.
        template <typename F>
        F Internal(ULONGLONG ea, F pfnOurs) const
        {
            return fOrig ? reinterpret_cast<F>(OrigDwmapi::Address(ea)) : pfnOurs;
        }

        LONG Mark() const { return *pCaptureIndex; }
        // Records the captures since mark: hr and line (the frames differ between the sides).
        void AddCaptures(LONG mark) const;
        // Both providers enabled for everything, or disabled.
        void EnableEtw(bool fEnable) const;
    };

    const Side &Orig();
    const Side &Ours();

    // OrigDwmapi::AttachForTests, and our provider handles set to the original's values so that the events compare.
    bool Load();

    // Records every event: provider (Dwm-Api or Shell-Core), descriptor id, opcode, and the payload bytes.
    ULONG NTAPI FakeEtwEventWrite(REGHANDLE hProvider, PCEVENT_DESCRIPTOR pDescriptor, ULONG cData,
                                  PEVENT_DATA_DESCRIPTOR pData);

    // Runs script(side) on each side and compares the traces.
    template <typename TScript>
    bool Compare(const char *pszTest, TScript script)
    {
        return Fakes::CompareTraces(pszTest, [&] { script(Orig()); }, [&] { script(Ours()); });
    }

    // Formats n bytes as hex into the trace, after a label.
    void AddBytes(const char *pszLabel, const void *pv, size_t cb);
}

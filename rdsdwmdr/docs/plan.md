# rdsdwmdr: plan and status

The module is step 2 of `../../docs/rdp-plan.md`. Its scope is the desktop path (D2).

## Status (2026-11-28)

**Done: the desktop path.** `DwmIndirectCreate`, `DwmIndirectOutput`, `DwmIndirectSetDebugFlag`; `DWMIndirect` (surface,
updates, moves, reconnect, debug rectangles, sync thread, statistics); the update processor and the driver IO (start
and end of frame, reconnect probing); the platform layer (10240's escapes and gdi32 #1014/#2000, Windows 7's plain DC).
The superbuild builds and stages it; `rdsdwmdr_audit` and `docs/imports.md` cover it.

## Testing

`rdsdwmdr_tests`: every path above against 10240's DLL, trace for trace, and OpenDWM's own choices
(section ownership, no RemoteApp, Windows 7's path). A deliberate change to one payload field fails `Diff_Update` at
that escape.

Coverage: of the original's 161 functions, the desktop path's are re-implemented; not, by design: WPP tracing
(`WPP_SF_*`, `WppControlCallback`), the `CTSUnknown`/`CTSObject` COM base and object registry, the connection
properties, and RemoteApp (`RdpDWMDirectWindowContext`, `CTSSimpleArray`/`CTSSimpleComPtrArray`, the update processor's
`Process*` window functions, the driver IO's version 2 messages).

## Next

RemoteApp (D2's later part), if wanted (`../../docs/open.md`). The rest of `../../docs/rdp-plan.md` (steps 3 to 7: dwmcore, dwm.exe, 10240,
Windows 7, 19041-19045) is done. On 19041-19045 this module serves the RDPUDD path only, which the policy
`fEnableWddmDriver` = 0 selects; the default path is `../../docs/rdp-plan.md` §8.

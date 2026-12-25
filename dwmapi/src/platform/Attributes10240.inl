// PORT10: the window attributes of Windows 10 build 10240 (Attributes.h). Included once, by Attributes.cpp, which
// defines the row format and lists this table with the builds it covers.
//
// Read from 10240's dwmapi.dll: DwmGetWindowAttribute 0x180001360 and DwmSetWindowAttribute 0x1800017D0 map the same
// values to the same numbers. win32kfull's NtUserSetWindowCompositionAttribute 0x1C0045000 names what each number sets.
//   { DWMWINDOWATTRIBUTE, 10240's WINDOWCOMPOSITIONATTRIB }
//
// Not here: 8 (DWMWA_FLIP3D_POLICY; 10240 has no such attribute). Its get is E_INVALIDARG, as from 10240's dwmapi; its
// set never reaches this table, on any build (LocalApi.cpp, PROTOCOL 1.2).
// Not rebuilt: 10240's DwmSetWindowAttribute sets 15 (freeze representation) only on a shell-managed window, not at
// all in bands 7 and 13, and flushes after it; here it is the kernel's call alone.

const AttributeRow c_rgAttributes10240[] =
{
    { 1, 1 },           // NCRENDERING_ENABLED
    { 2, 2 },           // NCRENDERING_POLICY
    { 3, 3 },           // TRANSITIONS_FORCEDISABLED
    { 4, 4 },           // ALLOW_NCPAINT
    { 5, 5 },           // CAPTION_BUTTON_BOUNDS
    { 6, 6 },           // NONCLIENT_RTL_LAYOUT
    { 7, 7 },           // FORCE_ICONIC_REPRESENTATION
    { 9, 8 },           // EXTENDED_FRAME_BOUNDS
    { 10, 9 },          // HAS_ICONIC_BITMAP
    { 11, 16 },         // DISALLOW_PEEK
    { 12, 13 },         // EXCLUDED_FROM_PEEK
    { 13, 17 },         // CLOAK
    { 14, 18 },         // CLOAKED
    { 15, 20 },         // FREEZE_REPRESENTATION
    { 0x10000, 10 },    // (private) theme attributes
    { 0x10001, 11 },    // (private) NC rendering exiled
    { 0x10002, 12 },    // (private) NC adornment info
};

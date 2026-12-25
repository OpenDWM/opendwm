// PORT10: the window attributes of Windows 10 builds 19041-19045 (Attributes.h; docs/win10-19041-plan.md §7 Q7, P2).
// Included once, by Attributes.cpp, which defines the row format and lists this table with the builds it covers.
//
// Read from 19041's dwmapi.dll (19041.4717): DwmSetWindowAttribute 0x180003530 and DwmGetWindowAttribute 0x180004980.
// 1-15 and the private ones are 10240's (Attributes10240.inl); 16 and 20 are new. 17-19 (the tab shell's) are
// E_INVALIDARG there, and so here.
//   { DWMWINDOWATTRIBUTE, 19041's WINDOWCOMPOSITIONATTRIB }
//
// Not here: 8 (DWMWA_FLIP3D_POLICY), as on 10240 (Attributes10240.inl).
// Not rebuilt, as on 10240: 19041's DwmSetWindowAttribute sets 15 (freeze representation) only on a shell-managed
// window, and flushes after it; here it is the kernel's call alone.

const AttributeRow c_rgAttributes19041[] =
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
    { 16, 25 },         // PASSIVE_UPDATE_MODE
    { 20, 26 },         // USE_IMMERSIVE_DARK_MODE
    { 0x10000, 10 },    // (private) theme attributes
    { 0x10001, 11 },    // (private) NC rendering exiled
    { 0x10002, 12 },    // (private) NC adornment info
};

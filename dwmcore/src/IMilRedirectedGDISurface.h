#pragma once

// A redirected GDI surface as dwmcore's sprites see it (docs/CMilRedirectedGDISurface.md). Vtable
// CMilRedirectedGDISurface::`vftable'{for `IMilRedirectedGDISurface'} 0x7FF4E1764C0.

#include "dwmcore.h"
#include <dxgiformat.h>

enum RedirectGDISurfaceInformationClass
{
    RedirectGDISurfaceDirtyRegion = 0,      // get: REDIRECT_SURFACE_DIRTYREGION
    RedirectGDISurfaceSignalOnDirty = 1,    // set: a BOOL, on the surface as a whole
    RedirectGDISurfaceData = 2,             // get: REDIRECT_SURFACE_DATA
    RedirectGDISurfaceStyle = 3,            // get: REDIRECT_SURFACE_STYLE
    RedirectGDISurfaceSignalOnDirtyDx = 4,  // set: REDIRECT_SURFACE_STYLE (of one shared handle)
    RedirectGDISurfaceOpenCompositorRef = 5,    // set: nothing
    RedirectGDISurfaceCloseCompositorRef = 6,   // set: nothing
};

// Class 0 (0x20 bytes). The caller asks for the regions it passes a pointer for; they are the caller's to delete.
struct REDIRECT_SURFACE_DIRTYREGION
{
    UINT64 id;              // +0x00
    HRGN *phrgnDirty;       // +0x08
    HRGN *phrgnVisible;     // +0x10
    UINT64 result;          // +0x18 written through a pointer; its low DWORD goes to NotifyDirtySurface
};
static_assert(sizeof(REDIRECT_SURFACE_DIRTYREGION) == 0x20, "REDIRECT_SURFACE_DIRTYREGION layout");

struct REDIRECT_SURFACE_SHARED
{
    LUID luidAdapter;       // +0x00
    UINT64 hShared;         // +0x08
};

// Class 2 (0x138 bytes).
struct REDIRECT_SURFACE_DATA
{
    UINT type;              // +0x00 0 none, 1 a section in system memory, 3 a shared DX surface
    UINT64 reserved08;      // +0x08
    UINT64 updateId;        // +0x10
    HANDLE hSection;        // +0x18
    UINT width;             // +0x20
    UINT height;            // +0x24
    UINT stride;            // +0x28 in pixels for type 1 (UpdateSurface multiplies by 4)
    DXGI_FORMAT format;     // +0x2C in: the caller's; out: 87 for type 3
    UINT cShared;           // +0x30
    REDIRECT_SURFACE_SHARED rgShared[16];   // +0x38
};
static_assert(offsetof(REDIRECT_SURFACE_DATA, rgShared) == 0x38, "REDIRECT_SURFACE_DATA layout");
static_assert(sizeof(REDIRECT_SURFACE_DATA) == 0x138, "REDIRECT_SURFACE_DATA layout");

// Classes 3 and 4 (0x20 bytes).
struct REDIRECT_SURFACE_STYLE
{
    UINT type;              // +0x00 3: a shared DX surface
    UINT reserved04;
    UINT value08;           // +0x08 class 4: 1 (guess: enable)
    UINT value0C;           // +0x0C class 4: the format
    UINT64 value10;         // +0x10 class 4: the adapter's LUID
    UINT64 hShared;         // +0x18
};
static_assert(sizeof(REDIRECT_SURFACE_STYLE) == 0x20, "REDIRECT_SURFACE_STYLE layout");

struct IMilRedirectedGDISurface : public IUnknown
{
    virtual HRESULT GetInformation(RedirectGDISurfaceInformationClass cls, ULONG *pcb, void *pvBuffer) = 0;  // +0x18
    virtual HRESULT SetInformation(RedirectGDISurfaceInformationClass cls, ULONG cb, void *pvBuffer) = 0;    // +0x20
};

#pragma once

#include "udwm.h"
#include <dwmapi.h>

class CThumbnailVisual;
class CWindowData;

// docs/CThumbnailData.md: one DwmRegisterThumbnail registration, stored inside CWindowList's thumbnail table
// (the table owns the 0x50-byte element). Several properties sit at unaligned offsets.
// PORT10: or one of 10240's shared thumbnails (docs/dcomp-plan.md D5a; 10240 udwm's CDCompThumbnailData), whose visual
// hangs in the destination application's DirectComposition tree instead of in the destination window (m_fShared).
#pragma pack(push, 1)
class CThumbnailData
{
public:
    HRESULT EnsureThumbnailVisual();
    HRESULT UpdateProperties(const DWM_THUMBNAIL_PROPERTIES *pProperties);
    // PORT10: a shared thumbnail's visual into, and out of, the shared visual hShared names (dwmcore takes the handle).
    HRESULT AttachToSharedVisual(HANDLE hShared);
    void DetachFromSharedVisual();

    LARGE_INTEGER m_id;                 // +0x00 key
    CWindowData *m_pDestWindow;         // +0x08 the window that shows the thumbnail
    CWindowData *m_pSourceWindow;       // +0x10 the window shown
    BYTE m_fSourceFlag;                 // +0x18
    BYTE m_fNotify;                     // +0x19
    DWORD m_flagsSet;                   // +0x1A DWM_TNP_* supplied so far
    RECT m_rcDestination;               // +0x1E
    RECT m_rcSource;                    // +0x2E
    BYTE m_opacity;                     // +0x3E
    BOOL m_fVisible;                    // +0x3F
    BOOL m_fSourceClientAreaOnly;       // +0x43
    BYTE m_fShared;                     // +0x47 PORT10: a shared thumbnail (padding in the original)
    CThumbnailVisual *m_pVisual;        // +0x48 referenced
};
#pragma pack(pop)
static_assert(offsetof(CThumbnailData, m_flagsSet) == 0x1A, "CThumbnailData layout");
static_assert(offsetof(CThumbnailData, m_fSourceClientAreaOnly) == 0x43, "CThumbnailData layout");
static_assert(offsetof(CThumbnailData, m_pVisual) == 0x48, "CThumbnailData layout");
static_assert(sizeof(CThumbnailData) == 0x50, "CThumbnailData layout");

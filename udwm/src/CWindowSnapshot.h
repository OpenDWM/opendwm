#pragma once

#include "CBaseObject.h"

class CTopLevelWindow;
class CWindowData;

// docs/CWindowSnapshot.md: a frozen copy of a window: a clone of its visual tree over a private copy of its
// record. Kept while the window has no content of its own (e.g. minimized), for thumbnails and Flip3D.
class CWindowSnapshot : public CBaseObject
{
public:
    static HRESULT Create(CTopLevelWindow *pWindow, CWindowSnapshot **ppSnapshot);

    CWindowSnapshot();

protected:
    ~CWindowSnapshot() override;

    HRESULT Initialize(CTopLevelWindow *pWindow);

public:
    CTopLevelWindow *m_pWindow;     // +0x10 the clone (also referenced by m_pData->m_pTopLevel)
    CWindowData *m_pData;           // +0x18 owned copy of the source record's geometry, margins and surfaces
};
static_assert(offsetof(CWindowSnapshot, m_pData) == 0x18, "CWindowSnapshot layout");
static_assert(sizeof(CWindowSnapshot) == 0x20, "CWindowSnapshot layout");

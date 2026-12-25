#pragma once

// docs/CLogicalSurfaceHandleMap.md: embedded in the composition (+0x38): a table from a logical surface's handle to its
// sprite, and the list of the sprites that are backed by shared DX surfaces (linked through the sprite's +0x1F0).

#include "CGenericTableMap.h"

class CMilGdiSpriteBitmap;

class CLogicalSurfaceHandleMap
{
public:
    struct LSEENTRY
    {
        UINT64 handle;
        CMilGdiSpriteBitmap *pSprite;
    };

    CLogicalSurfaceHandleMap();

    void FindGdiSpriteBitmap(UINT64 handle, CMilGdiSpriteBitmap **ppSprite);
    HRESULT CreateLogicalSurfaceEntry(UINT64 handle, CMilGdiSpriteBitmap *pSprite);
    void RemoveLogicalSurfaceEntry(CMilGdiSpriteBitmap *pSprite, UINT64 handle);
    HRESULT RecreateTexturesForDeviceBitmaps();
    HRESULT EnsureTextures();
    HRESULT CreateDxSharedEntry(CMilGdiSpriteBitmap *pSprite);
    void RemoveDxSharedEntry(CMilGdiSpriteBitmap *pSprite);
    void FindGdiSpriteBitmapFromDxShared(UINT64 hShared, CMilGdiSpriteBitmap **ppSprite);

    RTL_GENERIC_TABLE m_table;      // +0x00
    LIST_ENTRY m_dxSharedList;      // +0x48
};
static_assert(offsetof(CLogicalSurfaceHandleMap, m_dxSharedList) == 0x48, "CLogicalSurfaceHandleMap layout");
static_assert(sizeof(CLogicalSurfaceHandleMap) == 0x58, "CLogicalSurfaceHandleMap layout");

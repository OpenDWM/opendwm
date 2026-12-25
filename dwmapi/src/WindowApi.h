#pragma once

// docs/Globals.md section 9: the iconic bitmap copy, shared by #149 and #150 (and reached by the tests).

#include <windows.h>

HRESULT CopyIconicBitmap(HBITMAP hbm, SIZE *pSize, UINT cb, void *pv);

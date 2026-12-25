#pragma once

// docs/Globals.md section 7: the local helpers other topics call.

#include <windows.h>

#include "Win32kPrivate.h"

BOOL DWMWA_To_WCS(DWORD dwAttribute, WINDOWCOMPOSITIONATTRIB *pAttrib);
BOOL DwmGetIdealIconicThumbnailSize(SIZE *pSize);

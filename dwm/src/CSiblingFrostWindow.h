#pragma once

// docs/CSiblingFrostWindow.md: a frosted stand-in for a responsive window of a hung process.

#include "CGhostWindow.h"

class CSiblingFrostWindow : public CGhostWindow
{
public:
    CSiblingFrostWindow(HWND hWnd, CGhostProcess *pProcess);
    ~CSiblingFrostWindow() override;

private:
    BOOL RegisterGhost(HWND hWndGhost, HWND hWndHung) override;
    BOOL HandleButtonOrKeyDown(UINT uMsg, WPARAM wParam, LPARAM lParam) override;
    BOOL HandleActivate(WORD wState, HWND hWndOther) override;
    BOOL HandleClose() override;
};
static_assert(sizeof(CSiblingFrostWindow) == 0xE8, "CSiblingFrostWindow layout");

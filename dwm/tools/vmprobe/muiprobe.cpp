// MUI probe for the Windows 7 VM (docs/plan.md, layer 0, step 7). Build it as "dwm.exe" with muiprobe.rc, which carries the original's
// RT_MUI resource, and run it from a folder with en-US\dwm.exe.mui beside it. It reports whether the loader finds the original's satellite
// for an EXE that is not the original, the same way dwm.exe loads each resource type.
//   cl /MT /EHsc muiprobe.cpp muiprobe.res /Fe:dwm.exe user32.lib
#define UNICODE
#include <windows.h>
#include <stdio.h>

int main()
{
    HMODULE self = GetModuleHandleW(nullptr);
    wchar_t text[256] = L"";
    int n = LoadStringW(self, 1200, text, 256);
    wprintf(L"string 1200: %d chars, error %lu: %.60s\n", n, GetLastError(), text);

    HRSRC dialog = FindResourceW(self, MAKEINTRESOURCEW(1000), RT_DIALOG);
    wprintf(L"dialog 1000: %s, error %lu\n", dialog ? L"found" : L"missing", GetLastError());

    wchar_t *message = nullptr;
    DWORD m = FormatMessageW(FORMAT_MESSAGE_FROM_HMODULE | FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_IGNORE_INSERTS, self, 0x4000232A,
                             0, reinterpret_cast<wchar_t *>(&message), 0, nullptr);
    wprintf(L"message 0x4000232A: %lu chars, error %lu: %.60s\n", m, GetLastError(), message ? message : L"");
    return 0;
}

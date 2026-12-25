#pragma once

// Globals.md sections 1.2 to 1.5: what DwmCoreDllMain runs at process attach and detach, and the globals it sets.

#include "CCriticalSection.h"

// A precompiled shader (RT_RCDATA 1000+k vertex, 2000+k pixel; the blobs are in the DLL's resources).
struct ShaderEntry
{
    WORD cDwords;               // +0x00 bytecode size in DWORDs (static data)
    const DWORD *pBytecode;     // +0x08 the locked resource, set by Load_g_rg*Shaders
};
static_assert(sizeof(ShaderEntry) == 16, "ShaderEntry layout");

const UINT c_cVertexShaders = 46;
const UINT c_cPixelShaders = 282;

extern ShaderEntry g_rgVertexShaders[c_cVertexShaders];    // 0x7FF4E18A160
extern ShaderEntry g_rgPixelShaders[c_cPixelShaders];      // 0x7FF4E18A440

extern HINSTANCE g_DllInstance;                 // 0x7FF4E189128
extern CCriticalSection g_csCompositionEngine;  // 0x7FF4E18CEC0
extern float g_DesktopDpiX;                     // 0x7FF4E1890D8
extern float g_DesktopDpiY;                     // 0x7FF4E1890DC

HRESULT Startup();
void Shutdown();
HRESULT HwStartup();
void HwShutdown();
void Load_g_rgVertexShaders();
void Load_g_rgPixelShaders();

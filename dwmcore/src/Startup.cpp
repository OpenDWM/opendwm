// Globals.md sections 1.2 to 1.5: process startup and shutdown.

#include "Startup.h"
#include "Instrumentation.h"
#include "Registry.h"
#include "OSInfo.h"
#include "CCommonRegistryData.h"
#include "CD3DModuleLoader.h"
#include "CD3DDeviceManager.h"
#include "CDisplayManager.h"
#include "ShaderEntryTable.inc"

HINSTANCE g_DllInstance;
CCriticalSection g_csCompositionEngine;
float g_DesktopDpiX;
float g_DesktopDpiY;

namespace
{
    const WORD c_rgVertexShaderSizes[c_cVertexShaders] = { G_RGVERTEXSHADERS_SIZES };
    const WORD c_rgPixelShaderSizes[c_cPixelShaders] = { G_RGPIXELSHADERS_SIZES };

    // The sizes are static data of the original's tables; the pointers are filled by the loaders.
    struct ShaderTableInitializer
    {
        ShaderTableInitializer()
        {
            for (UINT i = 0; i < c_cVertexShaders; ++i)
                g_rgVertexShaders[i].cDwords = c_rgVertexShaderSizes[i];
            for (UINT i = 0; i < c_cPixelShaders; ++i)
                g_rgPixelShaders[i].cDwords = c_rgPixelShaderSizes[i];
        }
    };

    // 0x7FF4E106D00 sub_7FF4E106D00 (registers the destructor below with atexit)
    // 0x7FF4E174C20 sub_7FF4E174C20
    struct CompositionEngineLockCleanup
    {
        ~CompositionEngineLockCleanup() { g_csCompositionEngine.DeInit(); }
    };

    // Locks the resource; NULL when it is missing.
    const DWORD *LockShaderResource(UINT id)
    {
        HRSRC hResource = FindResourceW(g_DllInstance, MAKEINTRESOURCEW(id), RT_RCDATA);
        HGLOBAL hData = LoadResource(g_DllInstance, hResource);
        return static_cast<const DWORD *>(LockResource(hData));
    }
}

ShaderEntry g_rgVertexShaders[c_cVertexShaders];
ShaderEntry g_rgPixelShaders[c_cPixelShaders];
static ShaderTableInitializer s_shaderTableInitializer;
static CompositionEngineLockCleanup s_compositionEngineLockCleanup;

// 0x7FF4E1074F4 Startup
// The settings, the D3D module loader and the display manager, the desktop DPI (96 when GDI does not report one) and
// the shader blobs.
HRESULT Startup()
{
    HKEY hKey = nullptr;
    OSInfo::Initialize();
    if (SUCCEEDED(CCommonRegistryData::InitializeFromRegistry()) && SUCCEEDED(GetAvalonRegistrySettingsKey(&hKey, FALSE))
        && hKey)
        RegCloseKey(hKey);

    HRESULT hr = CD3DModuleLoader::Startup();
    if (FAILED(hr))
    {
        DoStackCapture(hr, 164);
        return hr;
    }

    hr = g_DisplayManager.Init();
    if (FAILED(hr))
    {
        DoStackCapture(hr, 165);
        return hr;
    }

    HDC hdc = CreateICW(L"DISPLAY", nullptr, nullptr, nullptr);
    if (hdc)
    {
        g_DesktopDpiX = (float)GetDeviceCaps(hdc, LOGPIXELSX);
        g_DesktopDpiY = (float)GetDeviceCaps(hdc, LOGPIXELSY);
        DeleteDC(hdc);
    }
    if (g_DesktopDpiX <= 0.0f || g_DesktopDpiY <= 0.0f)
    {
        g_DesktopDpiX = 96.0f;
        g_DesktopDpiY = 96.0f;
    }

    Load_g_rgVertexShaders();
    Load_g_rgPixelShaders();
    return hr;
}

// 0x7FF4E15431C Shutdown
void Shutdown()
{
    CD3DModuleLoader::Shutdown();
}

// 0x7FF4E107460 HwStartup
HRESULT HwStartup()
{
    HRESULT hr = CD3DDeviceManager::Create();
    if (FAILED(hr))
        DoStackCapture(hr, 38);
    return hr;
}

// 0x7FF4E1564C0 HwShutdown
void HwShutdown()
{
    CD3DDeviceManager::Delete();
}

// 0x7FF4E106168 Load_g_rgVertexShaders
void Load_g_rgVertexShaders()
{
    for (UINT i = 0; i < c_cVertexShaders; ++i)
        g_rgVertexShaders[i].pBytecode = LockShaderResource(1000 + i);
}

// 0x7FF4E1075E8 Load_g_rgPixelShaders
void Load_g_rgPixelShaders()
{
    for (UINT i = 0; i < c_cPixelShaders; ++i)
        g_rgPixelShaders[i].pBytecode = LockShaderResource(2000 + i);
}

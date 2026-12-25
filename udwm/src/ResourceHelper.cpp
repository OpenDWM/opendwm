#include "ResourceHelper.h"
#include "CDesktopManager.h"
#include "Globals.h"

// Takes a local reference on the caller's resource, or creates one on the desktop channel.
static HRESULT GetOrCreateResource(CResource *pExisting, MIL_RESOURCE_TYPE type, CResource **ppResource)
{
    if (pExisting)
    {
        pExisting->AddRef();
        *ppResource = pExisting;
        return S_OK;
    }
    return CResource::Create(type, CDesktopManager::s_pDesktopManagerInstance->GetChannel(), ppResource);
}

// 0x7FF72FA8F6C ResourceHelper::CreateGeometryFromHRGN
// A NULL region gives an empty geometry.
HRESULT ResourceHelper::CreateGeometryFromHRGN(HRGN hrgn, CResource **ppGeometry)
{
    CResource *pGeometry = nullptr;
    RGNDATA *pRgnData = nullptr;
    RGNDATAHEADER emptyRegion = {};

    HRESULT hr = GetOrCreateResource(*ppGeometry, TYPE_PATHGEOMETRY, &pGeometry);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x9A);
        goto Cleanup;
    }

    if (hrgn)
    {
        SetLastError(0);
        DWORD cb = GetRegionData(hrgn, 0, nullptr);
        if (!cb)
        {
            hr = HrFromLastError();
            MilTrace(hr, 159);
            goto Cleanup;
        }

        pRgnData = (RGNDATA *)GpMalloc(0, cb);
        if (!pRgnData)
        {
            hr = E_OUTOFMEMORY;
            MilTrace(hr, 162);
            goto Cleanup;
        }
        memset(pRgnData, 0, cb);

        SetLastError(0);
        if (!GetRegionData(hrgn, cb, pRgnData))
        {
            hr = HrFromLastError();
            MilTrace(hr, 170);
            goto Cleanup;
        }
    }

    hr = UpdateGeometryFromRegionData(pGeometry->GetChannel(),
                                      pRgnData ? pRgnData : (const RGNDATA *)&emptyRegion, pGeometry->GetHandle());
    if (FAILED(hr))
    {
        MilTrace(hr, 177);
        goto Cleanup;
    }

    ReplaceInterface(*ppGeometry, pGeometry);

Cleanup:
    ReleaseInterface(pGeometry);
    if (pRgnData)
        GpFree(pRgnData);
    return hr;
}

// 0x7FF72FB5250 ResourceHelper::CreateRectangleGeometry
HRESULT ResourceHelper::CreateRectangleGeometry(int x, int y, int width, int height, CResource **ppGeometry)
{
    // BUG FIX (udwm.md section 16.4): the original takes no reference on an existing *ppGeometry but still
    // releases it when the send fails, dropping the caller's reference.
    CResource *pGeometry = nullptr;
    HRESULT hr = GetOrCreateResource(*ppGeometry, TYPE_RECTANGLEGEOMETRY, &pGeometry);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x46);
        return hr;
    }

    MILCMD_RECTANGLEGEOMETRY cmd = {};
    cmd.Type = MilCmdRectangleGeometry;
    cmd.Rect.X = (double)x;
    cmd.Rect.Y = (double)y;
    cmd.Rect.Width = (double)width;
    cmd.Rect.Height = (double)height;
    hr = pGeometry->Send(&cmd, sizeof(cmd));
    if (FAILED(hr))
        MilTrace(hr, 0x53);
    else
        ReplaceInterface(*ppGeometry, pGeometry);

    pGeometry->Release();
    return hr;
}

// 0x7FF72FBE078 ResourceHelper::CreateCombinedGeometry
// The binary always sends mode 1 (its only caller's value).
HRESULT ResourceHelper::CreateCombinedGeometry(const CResource *pGeometry1, const CResource *pGeometry2,
                                               MilCombineMode::Enum mode, CResource **ppGeometry)
{
    CResource *pGeometry = nullptr;
    HRESULT hr = GetOrCreateResource(*ppGeometry, TYPE_COMBINEDGEOMETRY, &pGeometry);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x75);
        return hr;
    }

    MILCMD_COMBINEDGEOMETRY cmd = {};
    cmd.Type = MilCmdCombinedGeometry;
    cmd.CombineMode = mode;
    cmd.hGeometry1 = GetHandle(pGeometry1);
    cmd.hGeometry2 = GetHandle(pGeometry2);
    hr = pGeometry->Send(&cmd, sizeof(cmd));
    if (FAILED(hr))
        MilTrace(hr, 0x7F);
    else
        ReplaceInterface(*ppGeometry, pGeometry);

    pGeometry->Release();
    return hr;
}

// 0x7FF72FD9888 ResourceHelper::CreateOrUpdateDouble
// Values within 1.1920929e-6 of 0 or 1 (tested in single precision) are snapped to exactly 0 or 1.
HRESULT ResourceHelper::CreateOrUpdateDouble(double value, CResource **ppDouble)
{
    if (fabsf((float)value) < 1.1920929e-6f)
        value = 0.0;
    if (fabsf((float)value - 1.0f) < 1.1920929e-6f)
        value = 1.0;

    // BUG FIX (udwm.md section 16.4): see CreateRectangleGeometry.
    CResource *pDouble = nullptr;
    HRESULT hr = GetOrCreateResource(*ppDouble, TYPE_DOUBLERESOURCE, &pDouble);
    if (FAILED(hr))
    {
        MilTrace(hr, 0x24);
        return hr;
    }

    MILCMD_DOUBLERESOURCE cmd = { MilCmdDoubleResource, 0, value };
    hr = pDouble->Send(&cmd, sizeof(cmd));
    if (FAILED(hr))
        MilTrace(hr, 0x2A);
    else
        ReplaceInterface(*ppDouble, pDouble);

    pDouble->Release();
    return hr;
}

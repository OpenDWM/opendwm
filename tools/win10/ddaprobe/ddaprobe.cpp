// ddaprobe.exe [seconds] [out.bmp] (docs/win10-plan.md §6, 2026-11-25): does DXGI Desktop Duplication work under the
// session's DWM?
//
// Duplicates output 0 of the default adapter (IDXGIOutput1::DuplicateOutput on a D3D11 device) and acquires frames for
// the given seconds (default 5), printing one line per frame: the frames it accumulates, whether it has a new image,
// and its dirty and move rectangles. The last image is saved as a top-down 32-bit BMP (default ddaprobe.bmp), with its
// mean colour, to compare with a screenshot. Exit 0 when at least one image came, else 1. Standalone tool (static CRT).
//
// Build (from the repo root, in a VS x64 prompt):
//   cl /nologo /O2 /MT /EHsc tools\win10\ddaprobe\ddaprobe.cpp /Fe:build\ddaprobe\ddaprobe.exe /Fo:build\ddaprobe\
//      d3d11.lib dxgi.lib

#include <windows.h>
#include <d3d11.h>
#include <dxgi1_2.h>
#include <stdio.h>
#include <stdlib.h>

static bool Check(const char *step, HRESULT hr)
{
    if (FAILED(hr))
        printf("%s: 0x%08lX\n", step, (unsigned long)hr);
    return SUCCEEDED(hr);
}

// The staging texture's pixels as a BMP, and their mean colour.
static void Save(ID3D11DeviceContext *pContext, ID3D11Texture2D *pStaging, const wchar_t *pszPath)
{
    D3D11_TEXTURE2D_DESC texture;
    pStaging->GetDesc(&texture);
    UINT cx = texture.Width, cy = texture.Height;
    D3D11_MAPPED_SUBRESOURCE mapped;
    if (!Check("Map", pContext->Map(pStaging, 0, D3D11_MAP_READ, 0, &mapped)))
        return;
    BITMAPFILEHEADER file = {};
    BITMAPINFOHEADER info = {};
    info.biSize = sizeof(info);
    info.biWidth = (LONG)cx;
    info.biHeight = -(LONG)cy;
    info.biPlanes = 1;
    info.biBitCount = 32;
    file.bfType = 0x4D42;
    file.bfOffBits = sizeof(file) + sizeof(info);
    file.bfSize = file.bfOffBits + 4 * cx * cy;
    unsigned long long rgSum[3] = {};
    FILE *pFile = nullptr;
    _wfopen_s(&pFile, pszPath, L"wb");
    if (pFile)
    {
        fwrite(&file, sizeof(file), 1, pFile);
        fwrite(&info, sizeof(info), 1, pFile);
    }
    for (UINT y = 0; y < cy; y++)
    {
        const BYTE *pRow = static_cast<const BYTE *>(mapped.pData) + y * mapped.RowPitch;
        for (UINT x = 0; x < cx; x++)
        {
            for (int c = 0; c < 3; c++)
                rgSum[c] += pRow[4 * x + c];
        }
        if (pFile)
            fwrite(pRow, 4, cx, pFile);
    }
    if (pFile)
        fclose(pFile);
    pContext->Unmap(pStaging, 0);
    unsigned long long cPixels = (unsigned long long)cx * cy;
    printf("image %ux%u saved to %ls: mean colour (%llu, %llu, %llu)\n", cx, cy, pszPath, rgSum[2] / cPixels,
           rgSum[1] / cPixels, rgSum[0] / cPixels);
}

int wmain(int argc, wchar_t **argv)
{
    DWORD msRun = 1000 * (argc > 1 ? (DWORD)_wtoi(argv[1]) : 5);
    const wchar_t *pszOut = argc > 2 ? argv[2] : L"ddaprobe.bmp";

    ID3D11Device *pDevice = nullptr;
    ID3D11DeviceContext *pContext = nullptr;
    IDXGIDevice *pDxgiDevice = nullptr;
    IDXGIAdapter *pAdapter = nullptr;
    IDXGIOutput *pOutput = nullptr;
    IDXGIOutput1 *pOutput1 = nullptr;
    IDXGIOutputDuplication *pDuplication = nullptr;
    ID3D11Texture2D *pStaging = nullptr;
    UINT cImages = 0;

    if (Check("D3D11CreateDevice", D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, nullptr, 0,
                                                     D3D11_SDK_VERSION, &pDevice, nullptr, &pContext)) &&
        Check("IDXGIDevice", pDevice->QueryInterface(__uuidof(IDXGIDevice), reinterpret_cast<void **>(&pDxgiDevice))) &&
        Check("GetAdapter", pDxgiDevice->GetAdapter(&pAdapter)) &&
        Check("EnumOutputs", pAdapter->EnumOutputs(0, &pOutput)) &&
        Check("IDXGIOutput1", pOutput->QueryInterface(__uuidof(IDXGIOutput1), reinterpret_cast<void **>(&pOutput1))) &&
        Check("DuplicateOutput", pOutput1->DuplicateOutput(pDevice, &pDuplication)))
    {
        DXGI_OUTDUPL_DESC desc;
        pDuplication->GetDesc(&desc);
        printf("duplication: %ux%u, rotation %u, image in system memory %d\n", desc.ModeDesc.Width,
               desc.ModeDesc.Height, desc.Rotation, desc.DesktopImageInSystemMemory);

        DWORD msStart = GetTickCount();
        while (GetTickCount() - msStart < msRun)
        {
            DXGI_OUTDUPL_FRAME_INFO frame;
            IDXGIResource *pResource = nullptr;
            HRESULT hr = pDuplication->AcquireNextFrame(500, &frame, &pResource);
            if (hr == DXGI_ERROR_WAIT_TIMEOUT)
            {
                printf("%5lu ms: no frame\n", GetTickCount() - msStart);
                continue;
            }
            if (!Check("AcquireNextFrame", hr))
                break;

            UINT cDirty = 0, cMove = 0;
            RECT rcFirst = {};
            if (frame.TotalMetadataBufferSize)
            {
                UINT cbBuffer = frame.TotalMetadataBufferSize;
                BYTE *pb = static_cast<BYTE *>(malloc(cbBuffer));
                UINT cb = 0;
                if (pb && SUCCEEDED(pDuplication->GetFrameMoveRects(
                              cbBuffer, reinterpret_cast<DXGI_OUTDUPL_MOVE_RECT *>(pb), &cb)))
                    cMove = cb / sizeof(DXGI_OUTDUPL_MOVE_RECT);
                if (pb && SUCCEEDED(pDuplication->GetFrameDirtyRects(cbBuffer, reinterpret_cast<RECT *>(pb), &cb)))
                {
                    cDirty = cb / sizeof(RECT);
                    if (cDirty)
                        rcFirst = *reinterpret_cast<RECT *>(pb);
                }
                free(pb);
            }
            printf("%5lu ms: %u frames, image %s, %u dirty (first %ld,%ld,%ld,%ld), %u moved, pointer %s\n",
                   GetTickCount() - msStart, frame.AccumulatedFrames, frame.LastPresentTime.QuadPart ? "new" : "-",
                   cDirty, rcFirst.left, rcFirst.top, rcFirst.right, rcFirst.bottom, cMove,
                   frame.LastMouseUpdateTime.QuadPart ? "moved" : "-");

            if (frame.LastPresentTime.QuadPart)
            {
                ID3D11Texture2D *pTexture = nullptr;
                if (Check("ID3D11Texture2D",
                          pResource->QueryInterface(__uuidof(ID3D11Texture2D), reinterpret_cast<void **>(&pTexture))))
                {
                    if (!pStaging)
                    {
                        D3D11_TEXTURE2D_DESC texture;
                        pTexture->GetDesc(&texture);
                        texture.Usage = D3D11_USAGE_STAGING;
                        texture.BindFlags = 0;
                        texture.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
                        texture.MiscFlags = 0;
                        Check("CreateTexture2D", pDevice->CreateTexture2D(&texture, nullptr, &pStaging));
                    }
                    if (pStaging)
                    {
                        pContext->CopyResource(pStaging, pTexture);
                        cImages++;
                    }
                    pTexture->Release();
                }
            }
            pResource->Release();
            pDuplication->ReleaseFrame();
        }
        printf("%u images\n", cImages);
        if (pStaging)
            Save(pContext, pStaging, pszOut);
    }

    if (pStaging)
        pStaging->Release();
    if (pDuplication)
        pDuplication->Release();
    if (pOutput1)
        pOutput1->Release();
    if (pOutput)
        pOutput->Release();
    if (pAdapter)
        pAdapter->Release();
    if (pDxgiDevice)
        pDxgiDevice->Release();
    if (pContext)
        pContext->Release();
    if (pDevice)
        pDevice->Release();
    return cImages ? 0 : 1;
}

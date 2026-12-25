# CTransportHelpers

**Base:** none (static methods) · **Source:** `export/classes/CTransportHelpers.c` (2 functions, 84 lines) · **Re-implemented:**
`src/CTransportHelpers.h/.cpp` (layer 4)

## Methods

**0x7FF4E0FFE2C `GetDefaultTransportTypes(MIL_TRANSPORT_PARAMETERS *p)`**: `p->type` 0 becomes 1 (cross-thread). `S_OK`.

**0x7FF4E141580 `GetTransportParameters(int *pfIsRemoting, int *pfIsConnected, ULONG *pGeneration)`**: dwmapi's
`DwmGetTransportAttributes(BOOL *pfIsRemoting, BOOL *pfIsConnected, DWORD *pDwGeneration)` (the public API). Before Vista
(`DWMAPI::CheckOS`) `E_INVALIDARG` without a trace; `DWMAPI::Load` (485); the export (`DWMAPI::GetProcAddress`; `GetLastError`
mapped, 493); its result (499). Failures go through `MilInstrumentationCheckHR(STACKCAPTURE, {E_INVALIDARG}, ...)` (the list
0x7FF4E182160, shared with `CGradientTextureGenerator::GenerateGradientTexture`), so `E_INVALIDARG` is not traced.

(The pseudocode passes a `DWMAPI *` first: Hex-Rays named the first argument after the folded `DWMAPI::CheckOS`'s `this`.)

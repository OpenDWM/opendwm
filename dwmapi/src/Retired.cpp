// docs/Globals.md section 11, docs/dwmapi.md section 2.2: the retired exports. Two bodies serve nine ordinals through
// the aliases of src/dwmapi.def. Neither reads its arguments.

#include "Exports.h"

// 0x7FF70F68110 DwmGetGraphicsStreamClient
// #109, #110, #111 DwmAttachMilContent, #112, #117 DwmDetachMilContent, #139 DwmGetGraphicsStreamClient,
// #140 DwmGetGraphicsStreamTransformHint
HRESULT WINAPI DwmGetGraphicsStreamClient(UINT, UUID *)
{
    return DWM_E_COMPOSITIONDISABLED;
}

// 0x7FF70F670D0 DwmpSetColorizationColor
// #104, #108
HRESULT WINAPI DwmpSetColorizationColor()
{
    return E_NOTIMPL;
}

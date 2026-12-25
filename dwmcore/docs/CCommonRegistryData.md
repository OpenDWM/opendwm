# CCommonRegistryData

**Base:** none (static state) · **Source:** `export/classes/CCommonRegistryData.c` (1 function, 37 lines)

## Purpose
Holds three process-wide Direct3D debug/compatibility switches read from the WPF/Avalon registry key at start-up.

## Static state

| Name | Registry value (REG_DWORD) | Meaning (from name) |
|---|---|---|
| `CCommonRegistryData::m_fUseD3D10DebugLayer` | `UseD3DDebugLayer` | create the D3D10 device with the debug layer |
| `CCommonRegistryData::m_fForce10Level9` | `Force10Level9` | limit D3D10 to feature level 9.3 (`CD3DDeviceTable::CreateD3DDevice`) |
| `CCommonRegistryData::m_fForce10OnWDDM1_0` | `Force10OnWDDM1_0` | force D3D10 on WDDM 1.0 drivers |

Defaults are the current static values (zero unless set elsewhere). Each value is replaced only if its registry read succeeds.

## Methods

**0x7FF4E1060E4 `InitializeFromRegistry()`**: `GetAvalonRegistrySettingsKey(&hKey, 1)` (the key is the WPF settings key, owned by
`_global`). On success reads the three values with `RegReadDWORD` (each into a temporary cleared first), then closes the key.
Always returns 0 (`S_OK`), even when the key does not exist.

## Relationships
Read by the D3D device creation code (`CD3DDeviceTable`, `CD3DDeviceLevel1`, group 4/5). Initialised from the startup path.

## Open questions
None: `GetAvalonRegistrySettingsKey(&hKey, 1)` opens `HKEY_CURRENT_USER\Software\Microsoft\Avalon.Graphics`
(`KEY_QUERY_VALUE`; 0 selects HKLM, see Globals.md section 6.6). `m_flBlurSigma` (`0x7FF4E18CE90`, 3.0) is also a member;
nothing in SP1 reads it from the registry.

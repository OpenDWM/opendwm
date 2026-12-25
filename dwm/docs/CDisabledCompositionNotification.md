# CDisabledCompositionNotification

The balloon when an application or a mirror driver disables composition. Base: `CSystrayNotification`. Icon 9905, information icon. **Size:** `8`, vtable `0x1000154C0`.

| Method | Address | Behaviour |
|---|---|---|
| `Show` | `0x10000F3D4` | Strings 1310..1312, unless the preference `SuppressDisableCompositionUI` is set |
| `Remove` | `0x10000F434` | |
| `OwnsIconId` | `0x10000F44C` | 9905 |

A click opens `CDisabledCompositionUI` and removes the icon, unless the dialog's thread could not start.

Open questions: none.

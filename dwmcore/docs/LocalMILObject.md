# LocalMILObject
**Base:** `T` (a `CMILObject` class) · **Implements:** nothing new · **Size:** `sizeof(T)`
**Source:** no functions of its own (its slots fold into existing bodies); `/src/CMILBrush.h`.

## Purpose
A `CMILObject` class used on the stack or embedded in another object: AddRef and Release return 1 and never delete.
`CBrushRealizer` embeds `LocalMILObject<CMILBrushSolid>`; `CImmediateBrushRealizer` and the bitmap and gradient brushes
are also used this way (layers 6-9).

## Vtables
| Instance | Primary vtable | Others |
|---|---|---|
| `LocalMILObject<CMILBrushSolid>` | 0x7FF4E179E18 | CMILBrush 0x7FF4E17A8D8, IMILBrushSolid 0x7FF4E17AFA0 |
| `LocalMILObject<CMILBrushLinearGradient>` | 0x7FF4E179E40 | CMILBrush 0x7FF4E17A930, CMILResourceCache 0x7FF4E17AF70, IMILBrushGradient 0x7FF4E180B10, IMILBrushLinearGradient 0x7FF4E182A80 |
| `LocalMILObject<CMILBrushBitmap>` | 0x7FF4E179DF0 | CMILBrush 0x7FF4E17AF48 |

AddRef/Release are `CMilSlaveResource::OnChanged` (0x7FF4E0B44B4, `return 1`) or adjustor thunks to it
(0x7FF4E0CBAF8 {24}, 0x7FF4E148D10 {32}, 0x7FF4E14ABE4 {96}, 0x7FF4E14AC20 {208}). The destructors fold with `T`'s.

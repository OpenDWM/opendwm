# CPopulationSinkAdapter

**Base:** none (vptr `CPopulationSinkAdapter::vftable`) · **Size:** at least 0x54 bytes (fields to `+0x52`) · **Source:** `export/classes/CPopulationSinkAdapter.c` (6 functions, 141 lines)

## Purpose
An **adapter between a path/geometry producer and a fill/stroke population sink**: it receives figure-building calls (`StartFigure`, `AddLine`, `EndFigure`,
`SetFillMode`, stroke state, smoothing) and forwards them to the wrapped sink (`this[2]`, the `IGpPopulationSink`-style object of the rasterizer), while
keeping the current figure state (open or not, the start point, the smoothing and stroke flags) so that the sink receives the calls in the order it
expects. The pending flags (`+0x52`) defer the stroke change until the next segment. This is the WPF-derived geometry path (`CScanner`/`CTessellator` side);
the class is used when a path geometry is populated into the scanner (`CMilPathGeometryDuce` and friends).

## Field layout

| Offset | Type | Name | Notes |
|---|---|---|---|
| +0x00 | vptr | `CPopulationSinkAdapter::vftable` | |
| +0x08 | IGpSink * | base sink | `this[1]`: used by `StartFigure` (`vtbl[+104]`) |
| +0x10 | DWORD/QWORD | start-point storage | `this+16`: passed by address to the base sink's `StartFigure` (a `GpPointR`) |
| +0x10 | IGpPopulationSink * | population sink | `this[2]`: the rasterizer's sink (`StartFigure` `vtbl[+0]`, `AddLine` `[+8]`, `EndFigure` `[+8]`/`[+24]`, stroke `[+16]`) |
| +0x18 | DWORD | figure state | `this[6]`: 0 = no figure, 1 = figure open (`AddLine` requires 1) |
| +0x20 | GpPointR | current point | `this[4..5]`: the last point added (set by `AddLine`) |
| +0x50 | BYTE | smooth | `this+80`: the current vertex smoothing (`SetCurrentVertexSmooth`) |
| +0x51 | BYTE | stroke | `this+81`: stroke state (`SetStrokeState`) |
| +0x52 | BYTE | stroke changed | `this+82`: set when the stroke state changed; the change is sent to the sink before the next line |
| +0x38 | DWORD | fill mode | `this[7]`... via `SetFillMode` (`result+56` of the sink object, see below) |

Note: `+0x10` is used both as the address of a point (`this+16` for `StartFigure`) and as the sink pointer (`this[2]`); the two accesses use
different offsets in the pseudocode (`this + 16` for the address, `this[2]` = `+0x10` as a QWORD for the sink). Treat `+0x10..+0x17` as the sink pointer and
the point storage as a separate 16-byte field if re-implementing (open question 1).

## Methods

**0x7FF4E16CDA8 `StartFigure(const GpPointR &pt)`**: `base->vtbl[+104](base, &pt)` (BeginFigure on the base sink, line 71 on error), then
`sink->vtbl[+0]()` (line 72), figure state = 0 (no figure yet).

**0x7FF4E16CE24 `AddLine(const GpPointR &pt, ...)`**: if the figure is open (state 1) and the sink accepts the line
(`sink->vtbl[+0](sink, &pt, ...)` with the smoothing flag), error otherwise. If the stroke changed (`+0x52`), `sink->vtbl[+16](sink, stroke)` first and clear
`+0x52`. On success the current point is stored (`+0x20`), state 1, smoothing cleared (`+0x50 = 0`).

**0x7FF4E16CECC `SetCurrentVertexSmooth(bool)`**: `this+80 = value`.
**0x7FF4E16CED8 `SetStrokeState(bool)`**: if changed: `this+81 = value`, `this+82 = 1` (deferred stroke change).
**0x7FF4E16CEEC `EndFigure(bool closed, ...)`**: if the figure is open: `sink->vtbl[+8](sink, ...)` (the closing segment), the pending stroke change, then if
`closed`: `sink->vtbl[+24]()` (close figure, line 124); the figure state is then cleared (`sink = 0`). Errors 120, 124.
**0x7FF4E16CF9C `SetFillMode(MilFillMode::Enum mode)`**: stores the mode in the sink object at `+56` (the rasterizer's fill rule; field of the population sink
(`*(this+8)+56`)).

## Relationships
- Used by the path geometry population code (`CMilPathGeometryDuce`, `CScanner`, `CTessellator`, group 4/5).
- The base and population sinks are rasterizer objects (group 4/5).

## Open questions
1. Field `+0x10`: the pseudocode uses it both as a sink pointer and as the address `this+16` of the start point (in `StartFigure`). Confirm the object layout in the asm.
2. The `GpPointR` type: two doubles (`X`, `Y`) per the `AddLine` copy (`*(QWORD*)a2`, `*(QWORD*)(a2+8)`).

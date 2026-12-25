# CMilExpressionDuce

**OpenDWM** (not in the original; `../../docs/dcomp-plan.md` D7e2). **Base:** `CMilBaseExpressionDuce` · **Type:** 0x4F27
`TYPE_EXPRESSION` (10240's 90, `CExpression`) · **Commands:** 0x4F53 `EXPRESSION_SETNODESINFO` (10240's 0xAC); 19041's
0x4F75 `EXPRESSION_SETNODESINFO19041` (0x94), 0x4F73 `EXPRESSION_SETREFERENCEINFO` (0x95) and 0x4F74
`EXPRESSION_SETSOURCES` (0x96), below.

## Purpose
Windows.UI.Composition's `ExpressionAnimation`: a program the application compiled, run each frame (or once) on the
expression manager's value stack (`CMilExpressionValueStack.md`); what it leaves on the stack is its value. A reference
node reads a resource's property, and keeps what it read in the expression's cache, which the application can read back.

## State
| Field | 10240 | Meaning |
|---|---|---|
| `m_pNodeSection`, `m_cbNodes`, `m_ibNodes` | +0x88, +0x90, +0x94 | the program: a referenced shared section, its range |
| `m_pCacheSection`, `m_ibCache`, `m_cbCache` | +0xA0, +0xA8 (an address), +0xB0 | the cache: a referenced shared section, or none |
| `m_cCacheEntries` | +0xB4 | |
| `m_fMustRecompute` | +0xB8 | each frame; else once (`MustRecomputeValue`) |

## Command
`MILCMD_EXPRESSION_SETNODESINFO {hNodeSection, cbNodes, ibNodes, maxStack, hCacheSection, cbCache, ibCache, fClearCache,
cCacheEntries, fMustRecompute, outputType}` (52 bytes), once (again: `UCEERR_MALFORMEDPACKET`, 44401). The program's
section (44401-44402); a cache section with entries, or neither (44403); at least 4 bytes of nodes and 8 of cache per
entry (44404). The channel is set (44405); with entries, the cache must resolve as writable (else `E_OUTOFMEMORY`, 44406),
and is zeroed when asked. `maxStack` is not used: 10240 reserves its stack by it, ours grows.

## The program
Nodes in order, each at least as long as its operator's (`MilExpressionOp`, `milcore.h`); too short a node: `E_FAIL`
(44424-44427), an unknown operator (23 among them): `E_FAIL` (44428), a failed one: its error (44429).

| Op | Bytes | Does |
|---|---|---|
| 0-5 | 4 + floats | pushes a constant: a scalar, vector2-4, 3x2 or 4x4 matrix |
| 6 | 28 | a reference (`MilExpressionReferenceNode {op, hSource, property, reserved[2], kind, ibCache}`), below |
| 7-22, 24-26, 29 | 4 | an operator of the stack (`CMilExpressionValueStack.md`) |
| 27, 28 | 16, 24 | a swizzle (`MilExpressionSwizzle` at +4, +8) |

**BUG FIX:** a swizzle node (27) holds 12 of the swizzle's 16 bytes; 10240 reads the 4 after the node. Ours copies what
is left of the program and zeros the rest.

## References and the cache
`QueryObjectPropertyValue` (10240's `CExpressionValueStack::QueryObjectPropertyValue` 0x1801022D0) computes the
expressions whose target is the property first (`CMilExpressionManager::CalculateTargetsOf`), then reads it from its
resource (`MilProperties::Get`; a resource of the expression's channel). A cycle reads the property as it is.

`ProcessReferenceNode` (0x180101DA4), by the node's `MilExpressionReference`:
- 1 `CacheFirst`: the cache's value; without one, the property's, stored in the cache (44416-44418).
- 2 `Live`: the property's, stored in the cache; when it cannot be read, the cache's, else the read's failure
  (44419-44421).
- another: `E_UNEXPECTED` (44422).

A cache entry at `ibCache` of the cache: `{type (4), reserved (4), floats}`, 12 to 72 bytes. An empty entry (type 0) has
no value; a store writes the type only into an empty entry, and the value's floats whatever type it has, as 10240 does.
Past the cache: `E_BOUNDS` (44408), an overflow: `HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW)` (44407); an entry of
no type's size: `E_INVALIDARG` (44410, 44412).

## Methods
| Method | 10240 | Behaviour |
|---|---|---|
| constructor, destructor | 0x18010F074, 0x18010F09C | the sections released |
| `IsOfType` | 0x18010F810 | 0x4F27, or the base's |
| `ProcessSetNodesInfo` | 0x180110024 | above |
| `GetCache` | `CSharedSection::ResolveAllocation` | the cache's writable view, resolved at each use (10240 keeps its address) |
| `EnsureCacheBounds` | 0x18010F798 | above |
| `ReadValueFromCache`, `StoreValueToCache` | | above |
| `CalculateValueWorker` | 0x18010F160 | the program; a program that cannot be resolved: `E_OUTOFMEMORY` (44423) |

## 19041's expressions (`../../docs/dcomp-plan.md` §11)
`EXPRESSION_SETNODESINFO19041` marks the expression (`m_fFormat19041`): its value's type came with
`BASEEXPRESSION_SETTARGET19041`, its program has 19041's operators, and its cache 19041's type numbers (`FromType19041`,
`ToType19041`: 17 a boolean, 18 a scalar, 70 a colour, 71 a quaternion, ...).
- `ProcessSetSources` (0x18006460C) appends the resources it reads, `ProcessSetReferenceInfo` (0x180062E64) the references:
  `MilExpressionReferenceInfo19041 {property, targetType, mode, ibCache, fApplyTargetMask, sourceIndex}`, 24 bytes each.
  More than the announced total: `UCEERR_MALFORMEDPACKET` (44430, 44432).
- `CalculateValueWorker19041` (0x18005A4B0) runs the program: constants, references by their index (`ProcessReferenceNode19041`
  0x18005C160, with 10240's two modes), the stack's operators, and conditional blocks up to 32 deep (only the chosen branch
  runs). A time span (operators 89-91) is its milliseconds.
- `QueryObjectPropertyValue19041` (0x1802007FC): as 10240's, with the property's id mapped (`MilProperties::MapFrom19041`), and
  only the floats the target's mask names when the reference asks for that.

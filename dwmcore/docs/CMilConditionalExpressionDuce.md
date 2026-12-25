# CMilConditionalExpressionDuce

**OpenDWM** (not in the original; `../../docs/dcomp-plan.md` §11). **Base:** `CMilBaseExpressionDuce` · **Type:** 0x4F4D
`TYPE_CONDITIONALEXPRESSION` (19041's `CConditionalExpression`, 43) · **Commands:** 0x4F9B
`CONDITIONALEXPRESSION_ADDCONDITIONS`, 0x4F9C `..SETDEFAULT`, 0x4F9D `..SETSELECTION`.

## Purpose
Conditions, each with a value to take when it holds. An interaction tracker's inertia modifiers and center points, and
the modifiers of an interaction source, are such expressions (`CMilInteractionTrackerDuce.md`).

## State
- `m_conditions`, `m_values`: base expressions, in pairs; references. `m_pDefault`: the value when no condition holds.
- `m_selection` (`MilConditionalSelection`): 1 (`First`) the value of the first condition that holds, 2 (`Sum`) the sum
  of all that do. `m_selected`: the condition `Select` chose,
  or `c_none`.

## Methods
- `ProcessAddConditions` (19041 0x1801BDB10), `ProcessSetDefault` (0x1801BDE6C), `ProcessSetSelection`.
- `Select` (`IsAnyConditionSatisfied` 0x1801BD9C4): the first condition that holds. A later value is of the same one, so a
  modifier chosen when an inertia begins stays the one it follows.
- `HasSelection`, `GetValue` (0x1801BD804): the selected one's value.
- `Evaluate` (`ProcessConditionalExpression` 0x1801BDD94, without its change of sign): both, for each frame.
- `CalculateValueWorker` (0x1801BD430): as an expression of its own, by `m_selection`.

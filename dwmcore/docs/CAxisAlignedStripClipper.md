# CAxisAlignedStripClipper

**Base:** `CStripClipper` (CStripClipper.md; the boundary-intersection override) · **Size:** as CStripClipper.
**Source:** `export/classes/CAxisAlignedStripClipper.c` (1 function, `GetIntersectionWithBound` `0x7FF4E16DBA0`).

## Purpose
The axis-aligned variant of the strip clipper's **boundary intersection**: the intersection of a segment with a strip boundary
that is a horizontal (or vertical) line. The boundary value is one of the two strip bounds (selected by the caller), and the
orientation flag decides whether the segment is parameterised by x or by y.

## Method: `GetIntersectionWithBound(const GpPointR &p, const GpPointR &q, GpPointR &out, int which)` returns `GpPointR*`
(decompiled arguments: `a1` = this, `a2` = the output point, `a3` = p, `a4` = q, `a5` = the PointRegion of the bound)
```c
bound = (which != 0) ? this.bound_upper : this.bound_lower;   // this+0x68 or +0x60 (see CStripClipper.md)
if (this.axis_flag == 0) {                                     // (this+0x70 byte) boundary is a horizontal line y = bound
    // solve for x on the segment p..q at y = bound
    x = ((bound - q.y) * p.x - (bound - p.y) * q.x) / (p.y - q.y);   // decompiled: v6 = ((v5 - a4[1])*a3[0] - (v5 - a3[1])*a4[0]) / (a3[1]-a4[1])
    y = bound;
} else {                                                       // vertical boundary x = bound
    x = bound;
    y = ((bound - q.x) * p.y - (bound - p.x) * q.y) / (p.x - q.x);
}
out = (x, y);
```
The result is the crossing point of the line through p and q with the boundary line (the standard two-point intercept formula
with the bound as the constant). The output is written as two doubles (the GpPointR layout).

## Notes
- The division is by `p.y - q.y` (or `p.x - q.x`); the caller guarantees the segment crosses the boundary (the two endpoints are in
  different regions), so the denominator is non-zero for the horizontal case. A segment exactly parallel to the boundary is never
  passed here.
- The double precision result is not rounded; the scanner snaps the point later with its grid rule (CScanner.md, AddLine).

## Open questions
1. The orientation byte (decompiled `a1[112]` = byte +0x70): confirm which value means horizontal (the `0` branch computes the x on
   the segment, so `0` = horizontal boundary).
2. Confirm the which-bound mapping (`a5 != 0` picks the byte-104 value, the upper bound) with the caller in CStripClipper.

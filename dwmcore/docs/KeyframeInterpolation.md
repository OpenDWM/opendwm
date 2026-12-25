# KeyframeInterpolation (OpenDWM)

How 19041's keyframe animations get from one keyframe to the next: easing functions, and the interpolation of colours,
quaternions, booleans and paths. Not in the original; 10240's cubic and linear segments are
`CMilKeyframeSequence`'s. Source: `src/KeyframeInterpolation.h/.cpp`.

## Keyframe data (48 bytes)

`{time, interpolation, 4 parameters, valueKind, reserved, value[4]}`; `valueKind`: 1 a constant, 2 an expression's index,
3 the starting value.

| Interpolation | Easing | Parameters |
|---|---|---|
| 0 | linear | |
| 1 | cubic Bezier | two control points |
| 2 | steps | count, first, last, flags (1: the first step takes a single frame, 2: the last) |
| 65537 | back | mode, amplitude |
| 65538 | bounce | mode, bounces, bounciness |
| 65539 | circle | mode |
| 65540 | elastic | mode, oscillations, springiness |
| 65541 | exponential | mode, exponent |
| 65542 | power | mode, power |
| 65543 | sine | mode |

Mode 0 eases in, 1 out, 2 in and out.

## Values

- **Colours** (type 70): colour space 0 and 1 HSL, 2 RGB, 3 linear HSL, 4 linear RGB.
- **Quaternions** (71): spherical, the short way. BUG FIX: 19041 takes the angle of the long way with the short
  way's sign, which leaves the short way.
- **Booleans** (17): the keyframe's value from its time on.
- **Paths** (11): figure by figure (`CInterpolatePathsOperation`); paths of a different structure do not blend.

## Playback (`CMilKeyframeAnimationDuce`)

- Directions: 0 normal, 1 reverse, 2 alternate, 3 alternate reverse, 4 driven by an expression.
- An iteration count of n repeats `ceil(n) - 1` times and ends at the fraction of the last iteration. A long frame shows
  the end value of the iteration it was in and passes several.
- The stop behavior "final value" uses the iteration before the last, as 19041's does.
- The playback rate is clamped to [1/16, 16] either way, or 0.
- Delay behavior 0 leaves the target's own value during the delay, 1 shows the first keyframe's.
- A progress seek covers both ways of an alternating animation; progress behavior 1 includes the delay. A paused
  animation that is sought shows that one value.

Not done: the delay as a time span (property 16) and the time scale (30) of type 42.

## Tests

`Expression19041_KeyframePlayback` and the other `Expression19041_*` tests; wucsuite page 5.

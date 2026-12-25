# CMilNaturalAnimationDuce, NaturalMotion (OpenDWM)

19041's natural animations (`CNaturalAnimation`, type 110; `SpringScalarNaturalMotionAnimation`,
`BounceVector3NaturalMotionAnimation`, ...): a value that a spring pulls to its final value, or that falls on it and
bounces. Not in the original. `CMilNaturalAnimationDuce` is a base expression (`CMilBaseExpressionDuce.md`) of type
`TYPE_NATURALANIMATION`; `NaturalMotion` is the motion.

## Commands

| OpenDWM | 19041 | Fields |
|---|---|---|
| 0x4F87 `SetBounceParameters` | 0x10C | +8 acceleration, +12 restitution |
| 0x4F89 `SetSpringParameters` | 0x111 | +8 damping ratio, +12 period in seconds |
| 0x4F88 `SetCommonParameters` | 0x10D | +8 delay, +12 delay behavior, +16 stop behavior, +24 QPC of the begin; or it begins with its first frame |

The final value (0x10E), the initial value (0x10F) and the initial velocity (0x110) are values of the properties 38, 42
and 46, always 3 floats. The others are 47 damping ratio, 48 period, 49 acceleration, 50 restitution.

## The motion

- Set up once, at the first value. What the application gave no value for is the target's own.
- The axis from the initial to the final value (the velocity's, when they are the same) has the force; two axes across it
  only friction (-50 times the velocity). The basis turns with the offset.
- Steps of 10 ms, fourth order Runge-Kutta; a value between two steps is interpolated, so it runs up to a step behind the
  frame's time.
- **Spring:** `a = -(x / T^2 + 2 * ratio * v / T)`. T is the application's period as given: a whole undamped oscillation
  takes 2 pi T. Defaults 0.7 and 0.05 s.
- **Bounce:** `a = -sign(x) * acceleration / 0.01` farther than 0.005 from the final value; there the velocity turns
  within a step, times the restitution. Defaults 10 and 0.5.
- At rest when the acceleration and velocity of every axis are below 0.0008 and 0.0003 of the greatest offset and speed,
  clamped to [0.01, 10]. Then the stop behavior's value stays.

Because the bounce asks for its acceleration four times a step and remembers the greatest answer, between small values
(0.1 to 0.5) it can go through the final value and come back. Windows does the same (wucsuite `bounce.small.slow`: 0.635 at
its greatest), and ours keeps it.

BUG FIX: when the binding breaks before the first value, 19041 sets the stop value, 0; ours leaves the target alone.

Not done: the delay and the period as a time span value (type 42).

## Tests

`Expression19041_NaturalAnimations`; wucsuite page 5, `spring.*` and `bounce.*`.

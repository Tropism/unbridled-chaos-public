# The Lorenz attractor

Three equations that Edward Lorenz boiled down from a model of air heated from below, in 1963. The path circles one wing, then the other, changing sides in an order that never repeats.

## The rule

    dx/dt = 10 (y − x)
    dy/dt = x (ρ − z) − y
    dz/dt = x y − (8/3) z

Each line says how fast one of the three numbers is changing. The Heating setting is ρ (rho): how hard the air is heated. Lorenz used 28.

## What to look for

- **Two wings.** Each has an empty eye at its middle. A path spirals outwards round one eye until it is flung across to the other. How many turns it makes before crossing is, for practical purposes, unpredictable. [Show me: Lorenz's butterfly](show:attractors/01-lorenz-butterfly)
- **It is not two surfaces.** Paths cannot cross, so where the wings seem to merge there must be many sheets very close together. There are infinitely many. [Show me: the butterfly from above](show:attractors/07-lorenz-from-above)
- **Turn the heating down** below about 24 and the chaos stops: every path winds in to one eye or the other and rests there.

## Where it came from

Lorenz was a meteorologist at MIT, running a toy weather on an early computer. One day in 1961 he restarted a run from numbers he had printed out, rounded to three decimal places where the machine kept six. The new weather followed the old for a while and then went its own way entirely. He saw what that meant for forecasting, cut the problem down to these three equations, and published them in 1963 in a paper called *Deterministic Nonperiodic Flow*. It was hardly read for ten years.

See also [strange attractors](page:attractors) and [the butterfly effect](page:butterfly-effect).

## On the web

- [Lorenz system, on Wikipedia](https://en.wikipedia.org/wiki/Lorenz_system)
- [Edward Norton Lorenz, on Wikipedia](https://en.wikipedia.org/wiki/Edward_Norton_Lorenz)

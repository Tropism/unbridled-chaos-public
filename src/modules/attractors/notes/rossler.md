# The Rössler attractor

Otto Rössler's design, from 1976, for the simplest chaos he could make: a spiral that is lifted, folded over and laid back on itself, like dough. Only one of its three equations multiplies two of the numbers together.

## The rule

    dx/dt = −y − z
    dy/dt = x + 0.2 y
    dz/dt = 0.2 + z (x − c)

The first two lines alone make a point spiral outwards in a flat disc. The third does nothing until x grows larger than c; then z shoots up, and the path is thrown back to the middle of the disc. The Fold setting is c. Rössler used 5.7.

## What to look for

- **The fold.** Follow one path: round and round, wider each time, then up, over and back in. [Show me: Rössler's fold](show:attractors/02-rossler-fold)
- **The road to chaos.** With c at 2.5 the path is one plain loop. [Show me: one plain loop](show:attractors/09-rossler-plain-loop) Turn it up and the loop goes round twice before closing. [Show me: a loop that has doubled](show:attractors/08-rossler-doubled-loop) Then four times, then eight, faster and faster, and by about 4.5 it never closes at all.

That doubling is the commonest way into [chaos](page:chaos). The same thing happens along the middle line of the Mandelbrot set, at the same rate. See [the path of a point](page:orbits).

Rössler said he had in mind a taffy-pulling machine, which stretches the toffee and folds it over on itself, again and again.

See also [strange attractors](page:attractors) and [the butterfly effect](page:butterfly-effect).

## On the web

- [Rössler attractor, on Wikipedia](https://en.wikipedia.org/wiki/R%C3%B6ssler_attractor)
- [Otto Rössler, on Wikipedia](https://en.wikipedia.org/wiki/Otto_R%C3%B6ssler)

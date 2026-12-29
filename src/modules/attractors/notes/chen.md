# Chen's attractor

Found in 1999 by Guanrong Chen and Tetsushi Ueta, who were trying to make a calm system chaotic on purpose. Its equations look like Lorenz's with a few terms moved, but its two wings are wound far tighter.

## The rule

    dx/dt = 35 (y − x)
    dy/dt = (c − 35) x − x z + c y
    dz/dt = x y − 3 z

Compare [Lorenz's equations](page:lorenz): the first and third lines have the same form. Only the middle one differs. The Drive setting is c; the usual value is 28. (Some accounts of it have 40 where this has 35.)

## What to look for

- **A tighter tangle.** There are two wings, as in Lorenz's attractor, but they lean into one another and the path crosses between them far more often. [Show me: Chen's tangle](show:attractors/06-chen-tangle)
- **Speed.** By its own clock it is much the fastest of the six, so this program slows it down the most to keep it watchable.
- **Just past 28** the tangle gives way to a plain loop.

Alike as the two sets of equations look, the attractors differ, and whether Chen's system is truly a new one or Lorenz's in disguise has been argued over ever since.

Engineers usually want to get rid of chaos. Chen and Ueta were doing the opposite: looking for ways to create it where it is useful, for example in mixing liquids.

See also [strange attractors](page:attractors) and [the butterfly effect](page:butterfly-effect).

## On the web

- [Multiscroll attractor, on Wikipedia](https://en.wikipedia.org/wiki/Multiscroll_attractor)

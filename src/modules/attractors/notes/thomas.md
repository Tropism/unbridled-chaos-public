# Thomas's attractor

René Thomas's system of 1999 treats x, y and z exactly alike: each is pushed by the sine of the next and held back by friction. With little friction, a point wanders through an endless maze.

## The rule

    dx/dt = sin y − b x
    dy/dt = sin z − b y
    dz/dt = sin x − b z

Swap x for y, y for z and z for x and the equations are unchanged. That is why the shape looks the same from three directions. The Friction setting is b.

## What to look for

- **A maze of cells.** The sines repeat for ever in every direction, so space is divided into identical cells, and a path threads from one to the next. [Show me: Thomas's maze](show:attractors/04-thomas-maze)
- **Less friction, more wandering.** As b is turned down the path reaches further. With no friction at all it would roam through the whole of space, like a random walk with no chance in it. [Show me: lightly damped](show:attractors/10-thomas-wandering)
- **More friction** shrinks it towards a simple loop. A little past the top of the slider the motion stops altogether.
- **Chaos comes and goes** on the way. At some settings neighbouring points stay together for a long time; at others they part at once. Try Launch from one place at a few settings.

Thomas was a Belgian biologist. He was studying feedback loops, of the kind by which genes switch one another on and off, and wanted the simplest example with chaos in it.

See also [strange attractors](page:attractors) and [the butterfly effect](page:butterfly-effect).

## On the web

- [Thomas' cyclically symmetric attractor, on Wikipedia](https://en.wikipedia.org/wiki/Thomas%27_cyclically_symmetric_attractor)

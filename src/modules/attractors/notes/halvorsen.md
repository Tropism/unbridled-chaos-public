# Halvorsen's attractor

Three identical wings, each a third of a turn from the next. Like Thomas's system it treats x, y and z alike, but its pushes come from squares, and it moves far more violently.

## The rule

    dx/dt = −a x − 4 y − 4 z − y²
    dy/dt = −a y − 4 z − 4 x − z²
    dz/dt = −a z − 4 x − 4 y − x²

Swap x for y, y for z and z for x and the equations are unchanged, which is where the three-way symmetry comes from. The Damping setting is a.

## What to look for

- **Three wings**, seen best looking straight down the line where x, y and z are equal: the opening view. [Show me: Halvorsen's three wings](show:attractors/05-halvorsen-wings)
- **Speed.** The colours show how fast each point is moving. Here they sweep through the whole palette on every circuit: slow at the middle, very fast round the outside.
- **More damping** calms it into an almost regular weave, where neighbouring points stay together far longer. [Show me: calmed down](show:attractors/12-halvorsen-calm)

It is credited to Arne Dehli Halvorsen, and became widely known through the catalogues of chaotic systems put together by the physicist Julien Sprott.

See also [strange attractors](page:attractors) and [the butterfly effect](page:butterfly-effect).

## On the web

- [Attractor, on Wikipedia](https://en.wikipedia.org/wiki/Attractor)

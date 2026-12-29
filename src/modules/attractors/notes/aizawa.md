# The Aizawa attractor

A ball with a tube through its middle. Points wind down round the outside, are drawn up through the tube and come out at the top to wind round again.

## The rule

    dx/dt = (z − 0.7) x − 3.5 y
    dy/dt = 3.5 x + (z − 0.7) y
    dz/dt = 0.6 + 0.95 z − z³/3 − (x² + y²)(1 + 0.25 z) + f z x³

The first two lines turn the point round the upright axis, moving it outwards when it is high up and inwards when it is low. The third moves it up and down. The Twist setting is f, the strength of the very last term.

## What to look for

- **With no twist** the rule is the same all the way round the axis. The points wind evenly round a doughnut, and two that start together stay together: no chaos.
- **A little twist** spoils the evenness, and the paths begin to wander. The usual value is 0.1. [Show me: Aizawa's globe](show:attractors/03-aizawa-globe)
- **More twist** and chaos takes over. [Show me: with more twist](show:attractors/11-aizawa-twisted)

It is usually named after the Japanese physicist Yoji Aizawa. Much the same equations were studied by William Langford in the 1980s, and it is sometimes called by his name.

See also [strange attractors](page:attractors) and [the butterfly effect](page:butterfly-effect).

## On the web

- [Attractor, on Wikipedia](https://en.wikipedia.org/wiki/Attractor)

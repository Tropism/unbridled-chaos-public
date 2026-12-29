# Lyapunov fractals

Take the logistic map, and give it two numbers to use in turn where it had one. This is a map of every pair of numbers: amber where the rule settles down, blue where it never does. The swooping shapes are the border between order and chaos.

## What it shows

The [logistic map](page:logistic-map) is one rule with one number, r:

    next x = r x (1 − x)

Here r is two numbers, a and b, taken in a fixed order that repeats. The order is the **sequence**. With the sequence AB the rule uses a, then b, then a, then b. With AAB it uses a twice, then b.

Across the picture is a, up it is b. Every point is one pair, and its colour says what a run of the rule does with that pair, by one number: the [Lyapunov exponent](page:lyapunov-exponent).

- **Amber** (below 0): the run settles into a cycle. The darker, the faster it settles.
- **Blue** (above 0): chaos. The run never repeats.
- **Black**: the run flies away. That is what happens once a number is much past 4, or below −2, and in many places where one number is below 0 and the other above.

[Show me: AB, where it began](show:lyapunov/01-where-it-began)

## Try it

- Zoom in on the edge of the blue. The hooked shapes there are called swallows, and there are swallows on swallows without end. [Show me: the swallow](show:lyapunov/02-the-swallow)
- **Sequence** changes the order of the turns. Every order has its own picture. [Show me: AABAB](show:lyapunov/11-aabab)
- **Another sequence** makes one up.
- One sequence has a name: BBBBBBAAAAAA is Zircon Zity. [Show me: Zircon Zity](show:lyapunov/15-zircon-zity)
- **Goes measured** is how long each run is watched. More makes the blue less grainy and the fine threads clearer.
- Change the palette. The colours are only a code: order starts at one place on the palette and chaos at another.

## Things to notice

- **The dark threads** through the amber are where a run settles fastest of all. The cycle there passes over the very top of the rule's hump, where a small difference is wiped out in one go.
- **The corner to corner line**, where a and b are the same, is the plain logistic map again. Going up it from 3 to 4 is going along the [bifurcation diagram](page:bifurcation): order, then chaos, with windows of order in it. [Show me: order and chaos in that diagram](show:bifurcation/02-order-and-chaos)
- **Shapes seem to lie over one another**, like sheets of cut paper. For some pairs the rule can settle in more than one way, and where it starts decides which. Every run here starts at a half. Where the answer changes from one way to the other there is an edge, though nothing in the rule has an edge. [Show me: layers that cross](show:lyapunov/14-layers-that-cross)
- **The picture goes on below zero.** Where both numbers are between −2 and 0 the rule still keeps its runs in bounds, and there is order and chaos there too. [Show me: below zero too](show:lyapunov/07-below-zero-too)

## How the picture is made

For every pixel the graphics card runs the rule with that pixel's pair of numbers, starting from a half: some goes for the run to find where it settles, then several hundred more, adding up the logarithm of how much each go stretches a small difference. The average is the exponent. Close views are given more goes.

## Where it comes from

These pictures were discovered in the late 1980s by Mario Markus, a Germano-Chilean physicist at the Max Planck Institute of Molecular Physiology, and are also called Markus-Lyapunov fractals. A. K. Dewdney wrote about them in Scientific American in 1991, under the title "Leaping into Lyapunov Space", and they have been drawn in amber and blue ever since.

With a third number and a third letter the same recipe gives a picture in three dimensions. This program keeps to two.

## Read more

- [Lyapunov fractal](https://en.wikipedia.org/wiki/Lyapunov_fractal), on Wikipedia.
- [Logistic map](https://en.wikipedia.org/wiki/Logistic_map), on Wikipedia.

# Newton fractals

Newton's method is a recipe for homing in on a solution of an equation. Start it from every point of the plane, colour each point by the solution it reaches, and the borders between the colours turn out to be fractal.

## The rule

    z → z − (zⁿ − 1) / (n zⁿ⁻¹)

The equation being solved is zⁿ = 1. It has n solutions, spaced evenly round a circle, and the Roots setting is n. Each go of the rule moves z closer to one of them, usually. The colour says which one it reached, and the shading says how many goes that took.

## What to look for

- **Near each solution** everything is calm: start close and you arrive.
- **Between them** the method cannot choose. A start a hair to one side goes to one solution; a hair to the other, to another. [Show me: five roots](show:mandelbrot/16-newton-five)
- **Every colour meets at every border.** Zoom into any border between two colours and all the other colours are there as well, in a chain of beads that never ends. [Show me: seven roots](show:mandelbrot/18-newton-seven)

There is no black here, because almost every start arrives somewhere, and no Julia set to show, because the picture already is one.

## Where it came from

Arthur Cayley asked the question in 1879. With two solutions the answer is easy: the border is a straight line half way between them. He expected three to be only a little harder and had to admit it was not. A century later the first computer pictures showed why.

## On the web

- [Newton fractal, on Wikipedia](https://en.wikipedia.org/wiki/Newton_fractal)
- [Newton's method, on Wikipedia](https://en.wikipedia.org/wiki/Newton%27s_method)

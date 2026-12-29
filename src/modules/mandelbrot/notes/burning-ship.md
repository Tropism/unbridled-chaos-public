# The Burning Ship

One small change to the Mandelbrot rule: before squaring, make both parts of z positive. The smooth bulbs turn into towers, girders and something that looks like a ship on fire.

## The rule

    z → (|x| − i|y|)² + c     where z = x + iy

Making a number positive is a fold: everything left of the middle is flipped to the right, everything below is flipped up. (The minus sign only turns the picture the right way up, masts above the hull.) The [Mandelbrot set](page:mandelbrot) gets its smooth curves from a rule with no creases in it. This rule has two, and they show everywhere as straight edges and sharp corners.

## What to look for

- **The ship** is not the big shape. It is a small one out on the needle to the left, with masts and rigging above it. [Show me: the Burning Ship](show:mandelbrot/13-burning-ship)
- **No symmetry.** The Mandelbrot set is the same above and below the middle line. This is not.
- **Julia sets** of the same rule, in the small picture in the corner, are just as angular.

It was found by Michael Michelitsch and Otto Rössler in 1992. This is the same Rössler whose [strange attractor](page:rossler) is in this program.

## On the web

- [Burning Ship fractal, on Wikipedia](https://en.wikipedia.org/wiki/Burning_Ship_fractal)

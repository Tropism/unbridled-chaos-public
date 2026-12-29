# Deep zoom

Several trillion times in, ordinary arithmetic has too few digits to tell one point of the picture from the next. The program then does its sums another way, and the Mandelbrot set, its higher powers and the Julia sets of both can be followed down for hundreds of digits more.

## Why ordinary sums give out

A computer's ordinary numbers hold about sixteen digits. Zoom in far enough and the points under two neighbouring pixels agree in all sixteen, so to the computer they are one point, and the picture turns to blocks.

Numbers with more digits can be had, hundreds of them if need be. But only the processor can work with them, and slowly: far too slowly to follow every pixel of a picture that way.

## The way round it

One point is followed with all the digits the depth calls for: one at the middle of the picture, or near it. That is slow, but it is one point and not a million.

Every other pixel is then followed as a difference: how far its path is from that one path, step by step. Call the middle path Z and the difference d. Putting them through the rule z → z² + c gives a rule for the difference alone:

    d → 2Zd + d² + d₀

Here d₀ is how far the pixel's own point is from the middle one. The long numbers have dropped out. The differences are very small, but a small number needs no more digits than a large one, only a note of how small it is, and ordinary numbers keep one. So the graphics card can follow every pixel at once, as it does near the surface.

There is one catch. When a pixel's path passes much closer to zero than the middle path does, the difference is nearly the whole of Z, and its digits are used up cancelling it. The pixel then starts measuring again from the first step of the middle path, where Z is zero and the difference is simply z.

A [higher power](page:multibrot) has a longer rule for the difference, and the long numbers drop out of it in the same way.

In a [Julia set](page:julia) every pixel has the same c and its own starting point. So d₀ is where the difference starts, and nothing is added at each step. The middle path now starts at the middle of the picture and not at zero, so it is no path to start measuring again from. A second path is kept for that: the path of zero itself.

## What to try

- **A small copy of the set, thirty-four places down**, ringed by spirals. [Show me: a lagoon of stars](show:mandelbrot/19-deep-stars)
- **Another, forty-seven places down.** [Show me: the compass](show:mandelbrot/20-deep-compass)
- **A spiral near the bottom**, 277 places down, and as quick to draw as one near the top: the points round it leave after a few thousand steps. [Show me: a spiral, 277 digits down](show:mandelbrot/21-deep-spiral)
- **A small copy of the set beside that spiral.** It needs a million steps a point, takes about two minutes to come sharp, and the panels answer slowly while it does. [Show me: the copy, 277 digits down](show:mandelbrot/deep-copy)
- **A Julia set, a hundred places down.** Where three ears of Douady's rabbit meet, three arms still meet a hundred places down. Zoom out from there and the same picture comes round again and again, turned a little each time. [Show me: where the rabbit's ears meet](show:mandelbrot/24-deep-rabbit)
- **A Julia set that is dust**, a hundred places down in the middle of one of its whirlpools. [Show me: a whirlpool of dust](show:mandelbrot/25-deep-whirlpool)
- **The fifth power**, sixty places down at the tip of a twig. [Show me: twigs of the fifth power](show:mandelbrot/26-deep-fifth-power)
- **Watch the zoom reading.** Past the trillions it is written as a power of ten: 2.3 × 10²⁷⁷ times.
- **If the middle of a deep picture is a plain black blob**, raise Iterations. The small copies deep down take hundreds of thousands of steps to show their shape, sometimes the full million, and Automatic stops at 100,000.
- **Bookmark a deep place** and it is kept to as many digits as its depth calls for. So is the place of a picture you save.

## What it does not do

- **It ends near 10²⁹⁷ times.** There the differences become too small for an ordinary number even to note how small they are.
- **At the very middle of a Julia set it ends sooner.** One step from there squares every difference, so two points 10⁻¹⁵⁰ apart are 10⁻³⁰⁰ apart a moment later, and the differences run out in half the depth: roughly 10¹⁴⁵ times for the square, 10⁹⁵ for the cube and 10³² for the eighth power. A little to one side the view goes deeper again.
- **The Burning Ship and Newton's method do not go deep.** They still stop at several trillion times.
- **A Julia set with an inside can be slow deep down.** Automatic asks for up to 100,000 steps there, and every point of the inside takes them all. Most Julia sets need far fewer: untick Automatic and lower Iterations until the edge begins to blur, then raise it a little.
- **The pointer is too coarse down there.** In a very deep view the [path of a point](page:orbits) is not offered, and the Julia set in the corner is the same wherever the pointer is: ordinary numbers cannot tell the points of the picture apart.

## Where it came from

K. I. Martin's program SuperFractalThing made the method widely known in 2013.

## On the web

- [Plotting algorithms for the Mandelbrot set, on Wikipedia](https://en.wikipedia.org/wiki/Plotting_algorithms_for_the_Mandelbrot_set)
- [Deep zoom theory and practice, on mathr.co.uk](https://mathr.co.uk/blog/2021-05-14_deep_zoom_theory_and_practice.html)

# Julia sets

The same rule as the Mandelbrot set, used the other way round: c is fixed, and every point of the picture is a different starting value. Each c has its own Julia set. The Mandelbrot set is the map of them all.

## One for every point

    z → z² + c

For the Mandelbrot set, z starts at zero and c is the point of the picture. For a Julia set, c is one chosen number and z starts at the point of the picture. Black points stay small for ever; the colours show how fast the rest run away.

Move the pointer over the Mandelbrot set: the small picture in the corner is the Julia set of the point under it. (J hides it and shows it again.) Click to hold a point, and press Space to swap the two pictures.

The other formulas have Julia sets too, made the same way from their own rules: those of [Multibrot sets](page:multibrot), and of [the Burning Ship](page:burning-ship).

## What to look for

- **Inside the Mandelbrot set**, the Julia set is all one piece. [Show me: Douady's rabbit](show:mandelbrot/10-julia-rabbit)
- **Outside it**, the Julia set is a dust of separate points. [Show me: a dust of spirals](show:mandelbrot/12-julia-dust)
- **Near the edge** are the most intricate ones. [Show me: whirlpools](show:mandelbrot/11-julia-whirlpools)
- **A Julia set looks like its neighbourhood.** Zoom into the Mandelbrot set at c, and what you find there resembles the Julia set of c. [Show me: the Julia set from Seahorse Valley](show:mandelbrot/09-julia-seahorse)

- **They go as deep as the Mandelbrot set does**, hundreds of digits down. Where the Mandelbrot set keeps changing on the way down, a Julia set shows much the same shapes at every depth. [Show me: where the rabbit's ears meet, a hundred places down](show:mandelbrot/24-deep-rabbit) ([how deep zoom works](page:deep-zoom))

Whether the Julia set of c is in one piece or in dust is, in fact, one way of saying what the Mandelbrot set is: it is the set of c whose Julia sets hold together.

## Where they came from

Gaston Julia and Pierre Fatou, working separately in France around 1918, worked out the theory with pencil and paper. Neither ever saw one drawn properly: that had to wait sixty years for computers.

## On the web

- [Julia set, on Wikipedia](https://en.wikipedia.org/wiki/Julia_set)
- [Gaston Julia, on Wikipedia](https://en.wikipedia.org/wiki/Gaston_Julia)

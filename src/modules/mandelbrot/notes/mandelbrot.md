# The Mandelbrot set

Take a number c. Start at zero, then square and add c, over and over. If the result stays small for ever, c is in the set: the black part. The colours show how quickly everything else runs away.

## The rule

    z → z² + c

The numbers are complex numbers, which are simply points of the plane: across is the ordinary part, up is the imaginary part. Every point of the picture is a different c.

Once z is more than 2 away from zero it can never come back. The program lets it run a little further, which makes the colours smoother, then stops and counts how many goes it took. That count is the colour. See [how the pictures are coloured](page:colour).

## What to look for

- **The heart and the disc.** In the big heart shape the rule settles to one value. In the disc on its left it ends up hopping between two. Every smaller bulb has its own rhythm. See [the path of a point](page:orbits).
- **Valleys.** The creases between bulbs are where the detail is. [Show me: Seahorse Valley](show:mandelbrot/01-seahorse-valley) and [Show me: Elephant Valley](show:mandelbrot/02-elephant-valley)
- **Copies of the whole set**, complete with their own bulbs and valleys, strung along every filament. [Show me: a copy on the needle](show:mandelbrot/04-copy-on-the-needle)
- **Spirals** wherever you zoom towards a copy. [Show me: spiral galaxies](show:mandelbrot/08-spiral-galaxies)
- **A map of Julia sets.** Every point of the picture has a [Julia set](page:julia) of its own. Move the pointer and watch the small picture in the corner.

## How deep it goes

The edge never gets simpler. Several trillion times in, the computer's ordinary arithmetic runs out of digits; the program then does its sums another way and carries on, to hundreds of digits. See [deep zoom](page:deep-zoom).

## Where it came from

Robert Brooks and Peter Matelski printed a first rough picture of it in 1978. Benoit Mandelbrot, at IBM, drew it in detail in 1980 and saw how much was in it. Adrien Douady and John Hubbard worked out its mathematics, proved that it is all one piece, and named it after him.

## On the web

- [Mandelbrot set, on Wikipedia](https://en.wikipedia.org/wiki/Mandelbrot_set)
- [Benoit Mandelbrot, on Wikipedia](https://en.wikipedia.org/wiki/Benoit_Mandelbrot)

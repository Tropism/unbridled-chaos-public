# The Hilbert curve

One line that visits every square of a grid once, without lifting the pen and without crossing itself. Double the grid, and a line of the same kind visits every square of that. Carried on for ever, it is a line that passes through every point of a square.

## The word

    start    A
    rules    A → +BF-AFA-FB+
             B → -AF+BFB+FA-
    angle    90 degrees

Only F draws. A and B draw nothing: each stands for "a curve of the next size down goes here", one of them the mirror image of the other. So the rule for A says: a small mirrored curve, a line, a small curve, a line, another small curve, a line, and a last mirrored one, with the turns that join them up.

- [Show me: the Hilbert curve](show:lsystems/04-hilbert). Pull **Generations** down to 1 for the three lines it starts from, then up. The colours run along the line from its beginning to its end.
- **Draw it again** shows the pen finishing each quarter of the square before it moves on to the next.

## Filling a square

At 6 generations the grid is 64 squares each way and the line has 4,095 steps. Every generation doubles the grid. Places near each other along the line are always near each other in the square, which is what makes the curve useful. It is used to lay things that come in a row out over a surface while keeping neighbours together: maps of the addresses of the internet are drawn this way, and some 3D printers fill the insides of their prints with it.

- [Show me: a Hilbert curve too fine to see](show:lsystems/25-hilbert-glow). At 9 generations the line is a quarter of a million steps long, and too fine to follow: what shows is a fine weave, or in a small window an even glow. The colours still show the order: the line does one quarter of the square, then the next.
- [Show me: leaning](show:lsystems/22-hilbert-at-85). At 85 degrees the line no longer closes up into a grid.

A line has one dimension and a square two. This line, in the end, has the [dimension](page:fractals) of the square.

## Where it comes from

David Hilbert, a German mathematician, described it in 1891. Giuseppe Peano had found the first curve that fills a square the year before.

See also [the Gosper curve](page:gosper-curve), which fills a shape with a crinkled edge, and [plants and curves](page:lsystems) for how the word and the turtle work.

## On the web

- [Hilbert curve, on Wikipedia](https://en.wikipedia.org/wiki/Hilbert_curve)

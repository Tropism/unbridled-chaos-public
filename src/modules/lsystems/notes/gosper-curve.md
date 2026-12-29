# The Gosper curve

A line that fills a shape as the Hilbert curve fills a square, but on a grid of triangles. The shape it fills has a crinkled edge of its own, and seven of them fit together to make the same shape, larger.

## The word

    start    A
    rules    A → A-B--B+A++AA+B-
             B → +A-BB--B-A++A+B
    angle    60 degrees

Both letters mean "forward one step, drawing". Each rule puts seven lines where there was one. The two are the same path walked from opposite ends.

- [Show me: the Gosper curve](show:lsystems/08-gosper). Pull **Generations** down to 1 and bring it up one at a time.
- **Draw it again** shows the line finishing each of seven patches in turn. Each patch is the whole curve of the generation before.

## Seven of itself

The line never crosses itself and never comes to the same place twice. The shape it fills is called the Gosper island. Seven small islands make a large one exactly, with no gaps, and each of the seven can be cut into seven again.

It is also called the flowsnake, which is "snowflake" with the first letters of its two halves changed about.

## Where it comes from

It is named after Bill Gosper.

See also [the Hilbert curve](page:hilbert-curve), and [plants and curves](page:lsystems) for how the word and the turtle work.

## On the web

- [Gosper curve, on Wikipedia](https://en.wikipedia.org/wiki/Gosper_curve)

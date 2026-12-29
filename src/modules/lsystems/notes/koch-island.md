# A Koch island

The snowflake's idea with right angles. Start with a square. On each side put a step up, a step along, a step down below the line, and a step back up. The square becomes an island with a crinkled coast, and each generation crinkles every stretch of the coast in the same way.

## The word

    start    F+F+F+F
    rule     F → F+F-F-FF+F+F-F
    angle    90 degrees

The start is the square. The rule puts eight lines where there was one, each a quarter as long, so the coast is twice as long every generation.

- [Show me: the island](show:lsystems/11-koch-island). Pull **Generations** down to 0 for the square, then up.

## Twice the coast, the same land

What the rule adds above the line it takes away below it: a bay for every headland, the same size. So the island's area never changes. It is still the square's, however long the coast becomes.

The coast has a [dimension](page:fractals) of log 8 / log 4, which is exactly one and a half.

Try other values of **Angle**: the same word then draws a coast that no longer closes up into an island.

See also [the Koch snowflake](page:koch-snowflake), and [plants and curves](page:lsystems) for how the word and the turtle work.

## On the web

- [Koch snowflake, on Wikipedia, which also describes right-angled kinds](https://en.wikipedia.org/wiki/Koch_snowflake)
- [Paul Bourke's L-system manual, where this is the Koch curve](https://paulbourke.net/fractals/lsys/)

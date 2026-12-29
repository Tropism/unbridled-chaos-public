# The Koch snowflake

Take a triangle. On the middle third of each side, build a smaller triangle pointing outwards, and rub out its base. Do the same to every side of the star that makes, and keep on. The edge grows without end, and the shape never gets much bigger.

## The word

    start    F--F--F
    rule     F → F+F--F+F
    angle    60 degrees

The start is the triangle: three lines, with two turns to the right between each. The rule says what to do to a line. Go a third of the way, turn left, go up one side of the tent, turn right twice, come down the other, turn left, and finish the line.

- [Show me: the snowflake](show:lsystems/02-koch-snowflake). Pull **Generations** down to 0 for the triangle, then up one at a time.
- [Show me: its edge, close to](show:lsystems/23-snowflake-edge). Every part of the edge is the whole edge again.

## Longer and longer

Every generation puts four lines where there was one, each a third as long: the edge is a third longer each time. After 9 generations the edge is 13 times as long as the triangle's, and it would go on growing for ever. The area does not: it closes in on eight fifths of the triangle's. So this is a shape you could paint, with an edge you could never finish drawing.

Its edge has a [dimension](page:fractals) of log 4 / log 3, about 1.26: more than a line and less than a surface.

## Other angles

The rule only says "turn". Give the turtle another angle and the same word draws something else.

- [Show me: at 85 degrees](show:lsystems/18-snowflake-at-85). The tents are so steep that they nearly close, and the curve nearly fills a square.
- [Show me: at 72 degrees](show:lsystems/19-snowflake-at-72). Each turn is now a fifth of a circle. What was a triangle is three sides of a five-pointed star, crinkled, and it no longer closes.

## Where it comes from

Helge von Koch, a Swedish mathematician, described the curve in 1904, in a paper called "On a continuous curve without tangents, constructible from elementary geometry". The paper is about the curve: one side. The closed snowflake, three of his curves round a triangle, is not in it.

The chaos game draws the same curve from four small copies of itself: see [Koch's curve](page:koch-curve). For how the word and the turtle work, see [plants and curves](page:lsystems).

## On the web

- [Koch snowflake, on Wikipedia](https://en.wikipedia.org/wiki/Koch_snowflake)

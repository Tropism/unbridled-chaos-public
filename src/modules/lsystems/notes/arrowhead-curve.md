# The Sierpinski arrowhead

One unbroken line that never crosses itself, and that, given enough generations, goes everywhere in a triangle full of triangular holes.

## The word

    start    A
    rules    A → B-A-B
             B → A+B+A
    angle    60 degrees

Both letters mean "forward one step, drawing". They differ only in what the rules make of them. An A becomes three lines bending to the right; a B becomes three bending to the left. Each generation swaps the two about, which is why the picture turns as **Generations** goes up by one.

- [Show me: the arrowhead](show:lsystems/09-arrowhead). Pull **Generations** down to 1 and bring it up one at a time.

## What it becomes

After a few generations it looks like the Sierpinski triangle, and in the end it is the same set of points: a triangle with its middle taken out, and the middle of each of the three triangles left taken out, and so on. But the triangle is usually made by taking things away. Here it is drawn in one stroke of the pen, from one corner to the next.

Every generation has three times as many lines, each half as long, so the curve is half as long again each time. Its [dimension](page:fractals) is log 3 / log 2, about 1.58.

- Move **Angle** away from 60 degrees and the triangles open out or run into each other.

The chaos game makes the same triangle by jumping halfway towards one of three corners, chosen by dice: see [the chaos game](page:chaosgame). For how the word and the turtle work, see [plants and curves](page:lsystems).

## On the web

- [Sierpinski curve, on Wikipedia, which has the arrowhead](https://en.wikipedia.org/wiki/Sierpi%C5%84ski_curve)
- [L-system, on Wikipedia](https://en.wikipedia.org/wiki/L-system)

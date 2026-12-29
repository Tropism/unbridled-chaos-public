# Plants and curves

Start with a short word. Swap each of its letters for a few more, by a fixed rule, then do the same to the word that makes, and again. Hand the word to a turtle that reads each letter as an order: forward, turn left, turn right. What it draws is the picture: a snowflake, a dragon, a weed.

## Rewriting

The word and its rules are called an L-system. This is the one for the Koch snowflake:

    start    F--F--F
    rule     F → F+F--F+F

One generation swaps every F for F+F--F+F, all of them at once. The pluses and minuses have no rule and stay as they are. The three F's of the start become twelve; the next generation makes forty-eight, and the next a hundred and ninety-two. The panel shows the start, the rules and how many lines there are.

- **Generations** is how many times the rules are used. [Show me: the snowflake](show:lsystems/02-koch-snowflake), then pull Generations down to 0 and bring it up one at a time.

## The turtle

The turtle stands on the paper with a pen and reads the word from left to right:

    F    go forward one step, drawing a line
    +    turn left by the angle
    -    turn right by the angle
    [    remember this place and the way you are facing
    ]    go back to the last place remembered, and face as you did then

Other letters draw nothing: they are only there for the rules to work on. In some of the systems here other letters than F draw a line as well; the page about each says which.

- **Draw it again** has the turtle draw the picture from its first line to its last while you watch.
- **Angle** is how far it turns. It starts at the angle that belongs to the rules, and **The rules' own angle** puts it back there. Any other angle gives the same word to the turtle with different orders. [Show me: the snowflake's word at 85 degrees](show:lsystems/18-snowflake-at-85).

## Curves and plants

Without the square brackets the turtle draws one unbroken line: [the snowflake](page:koch-snowflake), [a Koch island](page:koch-island), [the arrowhead](page:arrowhead-curve), [the dragon](page:dragon-by-turns), [the C curve](page:levy-by-turns), [the Hilbert curve](page:hilbert-curve) and [the Gosper curve](page:gosper-curve).

With them it can draw a side branch and come back to carry on with the stem, and [the pictures are plants](page:branching). One of them is [grown by chance](page:chance-plants), and comes out differently each time.

## The colours and the lines

- **Colour by** is what a line's colour says about it: how far along the drawing it comes, how many branches off the trunk it is, or which way it points.
- **Line width**. A line's width belongs to the drawing and not to the screen, so lines broaden as you zoom in, as they would on paper under a glass.
- Where two lines cross, the one the turtle drew later lies on top.
- Where the lines are too fine and too many to tell apart, they show as a glow, as bright as the share of the paper they cover. **Brightness** makes it stronger. [Show me: a dragon of a million lines](show:lsystems/24-dragon-of-a-million).
- **Zoom** stops while there are still a few of the turtle's steps in the picture: a couple of dozen, for the finest drawings. Unlike the Mandelbrot set, a drawing of so many generations has nothing smaller in it.

## Where it comes from

Aristid Lindenmayer, a Hungarian biologist working at the University of Utrecht, devised these systems in 1968. He was not drawing anything. He wanted a way to write down how a simple living thing grows, cell by cell: a thread of algae, where each cell either divides or does not according to what kind of cell it is. Every cell does its part at the same moment, which is why every letter of the word is swapped at once. The L is for Lindenmayer.

The turtle comes from somewhere else. Seymour Papert gave the Logo programming language its turtle in the late 1960s, to drive a small robot of that name.

The book that set out how to draw plants this way is *The Algorithmic Beauty of Plants*, which Lindenmayer wrote with Przemyslaw Prusinkiewicz. It came out in 1990, the year after he died, and can be read free on the web.

The same shapes can be made another way. See [pictures made of small copies of themselves](page:small-copies), where the chaos game draws [Koch's curve](page:koch-curve) and [the dragon](page:dragon-curve) by throwing dice.

## On the web

- [L-system, on Wikipedia](https://en.wikipedia.org/wiki/L-system)
- [Aristid Lindenmayer, on Wikipedia](https://en.wikipedia.org/wiki/Aristid_Lindenmayer)
- [The Algorithmic Beauty of Plants, on Wikipedia](https://en.wikipedia.org/wiki/The_Algorithmic_Beauty_of_Plants)
- [Turtle graphics, on Wikipedia](https://en.wikipedia.org/wiki/Turtle_graphics)
- [Paul Bourke's L-system manual, with many more to try](https://paulbourke.net/fractals/lsys/)

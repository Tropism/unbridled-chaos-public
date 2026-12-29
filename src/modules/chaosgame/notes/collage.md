# A game of your own

Take any of the games over, and each of its moves becomes a frame laid over the picture: the frame shows where that move puts the whole of it. Drag the frames about and the picture follows. A fern is four frames. Pull them somewhere else and it is a fern no longer.

## Try it

- [Show me: the fern's four frames](show:chaosgame/20-the-ferns-four-frames). The big frame is the move that makes the fern above its lowest fronds; the two small tilted ones make those two fronds; the one squeezed flat is the stem.
- **Drag a frame by its first corner** (the larger disc) to move it whole. **Drag either of the other two corners** to turn it, stretch it or lean it over.
- Take the big frame of the fern and turn it a little. Every frond turns, and the fronds on the fronds: the whole fern curls.
- **Right-click a corner** to take its frame out of the game, and press **Add a frame** for a new one (there can be up to eight, and no fewer than two).
- With another game showing, **Make it my own** takes that game over as it stands (if it has no more than eight moves, and no rule about which move may follow which). [Show me: a triangle to pull about](show:chaosgame/21-a-triangle-to-pull-about).
- Set **Colour by** to **The last move** and each frame's copy of the picture has a colour of its own.

## What a frame is

A box is drawn round the picture as it was when the game was taken over. Each move shrinks the whole plane, and may turn it, lean it or shift it, so it puts that box somewhere smaller: that is the move's frame. The picture inside the frame is a small copy of the whole picture, frames and all.

Three corners of a frame say everything about its move, which is why three are there to be dragged. In numbers, the move takes the point (x, y) to

    (a x + b y + e,  c x + d y + f)

and the six numbers are fixed by where three corners of the box are to go.

## Making a picture you want

The picture the game draws is the one shape that is exactly covered by its own copies in the frames. So to draw a shape you have in mind, cover it with a few smaller copies of itself, as a collage is pasted together, and use the moves that make those copies. The closer the copies come to covering the shape, the closer the game's picture comes to it. This is called the collage theorem. Barnsley's fern shows it at work: its four frames are four smaller, squashed and tilted ferns that together cover the whole one.

It is also a way of keeping a picture in very little room, as a handful of numbers (the fern is twenty-four of them, and four chances), and the theorem is used for that, in what is called fractal compression.

## Frames that are too big

A move has to shrink, or the point is thrown further out at every jump and there is no picture. So a frame cannot be pulled out larger than the box, or very nearly: the corner stops there, and slides along the limit after the pointer. A frame with one side at the limit has no room left for the other side to lean.

A game taken over keeps the chances its moves had. Once a frame is reshaped, added or taken away, the dice pick each move as often as its frame is big, which is what lights the picture evenly. A frame squeezed flat is still a move (the fern's stem is one), and the dice still pick it now and then, so that the line it draws is not too faint to see. Where a reshaping corner lies on top of a frame's first corner, as the stem's does, it is shown a little to one side so that either can be taken hold of.

## Where it comes from

Sets of shrinking moves like these are called iterated function systems. John Hutchinson gave them their present form in 1981, and Michael Barnsley's book *Fractals Everywhere* (1988) made them widely known. See also [pictures made of small copies of themselves](page:small-copies), [Barnsley's fern](page:barnsley-fern) and [the chaos game](page:chaosgame).

## On the web

- [Collage theorem, on Wikipedia](https://en.wikipedia.org/wiki/Collage_theorem)
- [Iterated function system, on Wikipedia](https://en.wikipedia.org/wiki/Iterated_function_system)

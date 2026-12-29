# The dragon curve, by turns

Fold a strip of paper in half, then in half again the same way, as often as it will go. Open every fold to a right angle. Here the turtle walks along the strip, and the word tells it which way each fold turns.

## The word

    start    F
    rules    F → F+G
             G → F-G
    angle    90 degrees

Both letters mean "forward one step, drawing". Every generation puts two lines where there was one, with a turn between them: to the left in the middle of what was an F, to the right in the middle of what was a G.

- [Show me: the dragon](show:lsystems/03-dragon). Pull **Generations** down to 1 and bring it up one at a time: each is the one before, and then the one before again, backwards, round a corner.
- **Draw it again** shows the order the folds come in.

## Folding

Read off the turns of three generations and they go left, left, right, left, left, right, right. Those are the creases of a strip folded three times: the creases of two folds, then the one new crease in the middle, then the creases of two folds again, backwards and turned over. Every generation is made from the last in that way, and that is all the dragon is.

It never goes along the same line twice, though it touches itself at corner after corner. Given enough generations it covers a patch of the paper completely, with a coast whose [dimension](page:fractals) is about 1.52.

- [Show me: a dragon of a million lines](show:lsystems/24-dragon-of-a-million). The lines are far too fine to see: what shows is the paper they cover.
- [Show me: at 100 degrees](show:lsystems/20-dragon-at-100). With the folds opened a little too far, the dragon no longer lies on a grid, and turns to cloud.

## Where it comes from

John Heighway, Bruce Banks and William Harter, physicists at NASA, were the first to look into it, in 1966. It was found by folding paper. Martin Gardner wrote about it in *Scientific American* in 1967. It is on the title pages of the sections of Michael Crichton's novel *Jurassic Park*.

The chaos game draws the same dragon from two small copies of itself: see [the dragon curve](page:dragon-curve). For how the word and the turtle work, see [plants and curves](page:lsystems).

## On the web

- [Dragon curve, on Wikipedia](https://en.wikipedia.org/wiki/Dragon_curve)
- [L-system, on Wikipedia](https://en.wikipedia.org/wiki/L-system)

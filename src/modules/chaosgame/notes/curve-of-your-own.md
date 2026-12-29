# A curve of your own

Take a line with a few bends in it. Put a small copy of the whole bent line on each of its stretches, a smaller copy on each stretch of those, and so on for ever. Drag the bends, and the curve that comes of it follows.

## How it works

Each stretch of the line, from one bend to the next, is one move of [the chaos game](page:chaosgame): it shrinks the whole curve, turns it and lays it along that stretch. A line with three bends has four stretches, and so is a game of four moves. The line drawn over the picture is only the first rough shape. The picture is what the moves make of it.

[Koch's curve](page:koch-curve) is a line with three bends: a tent on its middle third. That is the line this starts with. [Lévy's C curve](page:levy-c-curve) is a line with one bend, a right angle.

## Its dimension

A straight line is three copies of itself, each a third as long, and three thirds make one. Koch's curve is four copies of itself, each a third as long: more than a line has room for. That is what its [dimension](page:fractals) measures. It is the number D for which the lengths of the stretches, each raised to the power D, add up to 1:

    r1^D + r2^D + ... = 1

For Koch's curve that is four times (1/3)^D, which makes D = log 4 / log 3, about 1.26. The panel works D out for the line in hand.

The sum holds as long as the copies keep clear of each other. Where they overlap, the true dimension may be less than the sum says, and is never more. And nothing drawn on a plane has a dimension above 2, however long its stretches.

## Try it

- [Show me: Koch's curve, to bend](show:chaosgame/28-kochs-curve-to-bend). Pull the top of the tent upwards and watch the dimension climb. Pull it down flat and the curve is a line, with a dimension of 1.
- [Show me: eight stretches a quarter as long](show:chaosgame/29-eight-quarters). This one is known as the Minkowski sausage. Eight copies a quarter as long: D = log 8 / log 4, which is exactly one and a half.
- [Show me: a lopsided curve](show:chaosgame/30-a-lopsided-curve). The stretches need not be alike. A long one holds a large copy of the curve, a short one a small copy.
- **Add a bend** puts one more in the middle of the longest stretch (there can be up to seven). A **right-click** on a bend takes it out.
- Set **Colour by** to **The last move** and each stretch's copy has a colour of its own.
- **Make it my own** turns the stretches into frames, which can also be leant over and squashed. See [a game of your own](page:collage).

See also [pictures made of small copies of themselves](page:small-copies).

## On the web

- [Minkowski sausage, on Wikipedia](https://en.wikipedia.org/wiki/Minkowski_sausage)
- [Hausdorff dimension, on Wikipedia](https://en.wikipedia.org/wiki/Hausdorff_dimension)

# Barnsley's fern

Four moves, picked by unfair dice, and the point draws a fern. Nothing in the four moves looks like a leaf: they only say how the fern is made of smaller copies of itself.

## The four moves

Each move takes the point (x, y) to (a x + b y + e, c x + d y + f).

    stem     a 0      b 0      c 0      d 0.16   e 0   f 0      1 time in 100
    smaller  a 0.85   b 0.04   c -0.04  d 0.85   e 0   f 1.6    85 in 100
    left     a 0.2    b -0.26  c 0.23   d 0.22   e 0   f 1.6    7 in 100
    right    a -0.15  b 0.28   c 0.26   d 0.24   e 0   f 0.44   7 in 100

- **Smaller** makes a copy of the whole fern, a little smaller, a little higher and turned a few degrees. That copy is the fern above its lowest pair of fronds: so every frond is the one below it, moved up.
- **Left** and **right** make the lowest frond on each side: small, tilted copies of the whole fern. So every frond is a fern, whose fronds are ferns.
- **Stem** squashes the whole fern flat into a short upright line.

The dice are loaded because the copies differ so much in size: the move that makes most of the fern is picked most often. With fair dice the same fern would appear, but its stem would be finished long before its tip.

## What to try

- [Show me: fronds on fronds](show:chaosgame/15-fronds). Close up, each frond is the whole fern again.
- **Curl** is the b and c of the "smaller" move: how far each frond is turned from the one below. At 0 the fern stands straight; below 0 it leans the other way.
- **Colour by**, set to **The last move**, shows which move made each part.
- **Play it slowly**, to see how little the first jumps look like a fern.

## Where it comes from

Michael Barnsley, a British mathematician, described the fern in his book *Fractals Everywhere*, and made it to look like the black spleenwort, a real fern. The four moves say how a fern can be covered with small copies of itself: see [pictures made of small copies of themselves](page:small-copies).

See also [the chaos game](page:chaosgame).

## On the web

- [Barnsley fern, on Wikipedia](https://en.wikipedia.org/wiki/Barnsley_fern)
- [Michael Barnsley, on Wikipedia](https://en.wikipedia.org/wiki/Michael_Barnsley)

# The chaos game

Mark three corners. Start anywhere, pick a corner by throwing dice, and jump half-way to it. Do that again, and again. The places the point lands are not a scatter: they draw Sierpinski's triangle, every time.

## Play it

- [Show me: the game played slowly](show:chaosgame/play). One point, on the dark, a jump at a time and then faster. The rings are the corners. After two thousand jumps the picture comes up: it is the same game played a few million times more.
- **Play it slowly** in the panel does the same for whatever game is showing.
- **Jumps of one point** (or the O key) draws the jumps of a point that starts under the pointer, over the picture. Click to hold the point where it is. **Jumps shown** sets how many are drawn.

## Why a picture comes out

After a jump half-way towards a corner, a point that was in the triangle is somewhere in the half-size triangle at that corner, wherever in the triangle it was before. (One that starts outside is drawn in, half as far out with every jump.) So after any jump it is in one of three half-size triangles, and never in the upside-down one between them. The jump before that put it in a half-size triangle too, which the last jump shrank to quarter size: so it is in one of nine, and not in the holes between those. And so on down, for ever.

What is left when every hole is taken away is the picture. It is made of three copies of itself, each half the size: one for each corner. [Show me: three copies of itself](show:chaosgame/02-three-copies), where each place has the colour of the corner the point last jumped towards. There is more about this in [pictures made of small copies of themselves](page:small-copies).

## Wherever it starts

The dice are what matter, not the starting place. Two points that start far apart and are sent towards the same corners are half as far apart after each jump: after twenty jumps, a millionth as far. Tick Jumps of one point and move the pointer about. The first few jumps swing round with it; the later ones do not move at all.

## Sierpinski's triangle

Wacław Sierpiński, a Polish mathematician, described it in 1915, though patterns like it were inlaid in stonework as long ago as the 13th century. It has no area: each round of holes takes away a quarter of what was left. Its [dimension](page:fractals) is log 3 / log 2, about 1.585: more than a line, less than a surface. [Show me: the triangle, far in](show:chaosgame/03-triangle-far-in). It looks the same however close the view.

## Other games

Four corners and jumps of half-way give no picture at all: the point lands everywhere in the square equally. It takes a rule, or another jump.

- **A rule about which corner may follow which.** [Show me: never the same corner twice](show:chaosgame/04-never-the-same-twice). [Show me: never the next corner round](show:chaosgame/05-never-the-next-round). [Show me: never the corner opposite](show:chaosgame/06-never-the-one-opposite). With five corners: [Show me: a star of stars](show:chaosgame/08-star).
- **Longer jumps and more places to aim for.** Jumps of two thirds of the way, towards the corners of a square and the middles of its sides, give Sierpinski's carpet, which he described in 1916. [Show me: Sierpinski's carpet](show:chaosgame/09-sierpinski-carpet). Towards the corners and the centre they give the cross that Tamás Vicsek proposed. [Show me: a cross of crosses](show:chaosgame/10-cross-of-crosses)
- **More corners.** The jump that makes the small copies just touch is 0.618 of the way for a pentagon and two thirds for a hexagon. [Show me: a ring of pentagons](show:chaosgame/11-ring-of-pentagons). [Show me: a hexagon snowflake](show:chaosgame/12-hexagon-snowflake)
- **Corners anywhere.** The corners need not stand in a ring: drag one, and the picture follows. Three corners give Sierpinski's triangle whatever triangle they make, leaning and stretched as that triangle is, since half-way between two points is still half-way when the whole plane is leant over or stretched. [Show me: a triangle pulled askew](show:chaosgame/25-a-triangle-pulled-askew). With more corners the picture is a different one for every way they stand. [Show me: four corners, anywhere](show:chaosgame/26-four-corners-anywhere). [Show me: five corners, one pulled out](show:chaosgame/27-five-corners-one-pulled-out)
- **A twist.** The point is swung round the corner as it jumps. [Show me: a pinwheel](show:chaosgame/13-pinwheel)
- **Other moves altogether.** [Barnsley's fern](page:barnsley-fern), the [dragon curve](page:dragon-curve), [Lévy's C curve](page:levy-c-curve) and [Koch's curve](page:koch-curve) are the same game, with moves that do more than jump towards a corner.

## Where it comes from

The chaos game was one of the six parts of the Autodesk program this one is made in the spirit of (see [about this program](page:about)). It is set out in Michael Barnsley's book *Fractals Everywhere* of 1988, which made this way of drawing fractals widely known.

## On the web

- [Chaos game, on Wikipedia](https://en.wikipedia.org/wiki/Chaos_game)
- [Sierpiński triangle, on Wikipedia](https://en.wikipedia.org/wiki/Sierpi%C5%84ski_triangle)
- [Sierpiński carpet, on Wikipedia](https://en.wikipedia.org/wiki/Sierpi%C5%84ski_carpet)
- [Vicsek fractal, on Wikipedia](https://en.wikipedia.org/wiki/Vicsek_fractal)

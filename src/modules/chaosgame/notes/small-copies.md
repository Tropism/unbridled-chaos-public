# Pictures made of small copies of themselves

Sierpinski's triangle is three half-size copies of itself. A fern is a slightly smaller fern with two fronds added at the bottom. Say what the copies are, and the chaos game will draw the picture.

## A move makes a copy

Each move of [the chaos game](page:chaosgame) shrinks the whole plane, and may also turn it, lean it or slide it. Whatever it does to the plane it does to the picture: it makes a small copy of it somewhere. A game with three moves is a recipe that says "the picture is these three small copies of itself, put together".

Only one shape fits such a recipe, and the game finds it. John Hutchinson proved in 1981 that there is always exactly one, so long as every move brings any two points nearer to each other. Michael Barnsley's book *Fractals Everywhere* made the idea widely known. The usual name for such a set of moves is an iterated function system.

    x → a x + b y + e
    y → c x + d y + f

Those six numbers are one move. The first four shrink, turn and lean; the last two slide.

## Why throwing dice works

A point on the picture, moved by any of the moves, lands on one of the small copies: so it is still on the picture. A point off the picture is brought nearer to it by every move, and is soon as good as on it. So a point that keeps moving, by whichever move the dice pick, wanders over the whole picture and nowhere else. Where it has been is the picture.

The dice need not be fair. In [Barnsley's fern](page:barnsley-fern) one move is picked 85 times in a hundred, because the copy it makes is most of the fern. Unfair dice change how soon each part fills in, not what the picture is.

## Seeing the copies

Set **Colour by** to **The last move** and each copy has a colour of its own. [Show me: three copies of itself](show:chaosgame/02-three-copies). **The last few moves** goes further: the copies inside each copy are told apart too, more faintly. [Show me: the dragon](show:chaosgame/16-dragon)

## Running it backwards

Barnsley is credited with the collage theorem, which is the same idea the other way about. To find the moves for a picture you already have, cover it with small copies of itself: the better the copies cover it, the nearer the game's picture will be to it. The same idea was tried as a way of storing photographs in very little space: Barnsley founded a company, Iterated Systems, in 1987 to do it.

## On the web

- [Iterated function system, on Wikipedia](https://en.wikipedia.org/wiki/Iterated_function_system)
- [Collage theorem, on Wikipedia](https://en.wikipedia.org/wiki/Collage_theorem)
- [Michael Barnsley, on Wikipedia](https://en.wikipedia.org/wiki/Michael_Barnsley)

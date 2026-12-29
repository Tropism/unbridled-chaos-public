# Fractal flames

The chaos game, with a twist: after each move has shrunk and shifted the plane, it bends it as well, into waves, into a spiral, or inside out. One point is moved millions of times, and the places it lands build up like smoke. Scott Draves invented them in 1992.

## What is being drawn

A flame is a handful of moves: here, up to five. Each move has a plain part, the kind [the chaos game](page:chaosgame) is played with, which shrinks the plane and may turn, lean or shift it. Then comes the part the chaos game has not got: the move bends the plane. There are 23 [bends](page:flame-bends) to choose from.

A point picks a move by throwing dice, makes it, and does so again, millions of times a second. The program keeps a tally of how often it has landed in each pixel, as it does for the [attractor pictures](page:density), and the tally is the picture.

- [Show me: three plain moves](show:flames/bent-straight). With no bend this is the chaos game, and these three moves give Sierpinski's triangle.
- [Show me: the same three moves, bent like a swirl](show:flames/bent-swirl). Drag **Bend** slowly down to 0 and the triangle comes back.

The plain moves bring far points closer together, which is what makes a picture come out: see [pictures made of small copies of themselves](page:small-copies). A bend need not, so a flame is a looser thing than Sierpinski's triangle. Its copies of itself are bent copies, laid over one another.

## What to try

- **Surprise me** makes up a flame by throwing dice for every number in it. Most flames made that way are a blot or a few specks, so it keeps trying until one is spread out enough to be worth looking at, and fits the view to it. [Show me: one it made](show:flames/02-crescents)
- **Bend** is how much of each move's bend is used: 0 is the plain chaos game, 1 the whole bend. [Show me: a wing](show:flames/01-wing) and [the same flame, half bent](show:flames/30-wing-half-bent).
- **Turn** turns the plain part of every move. The flame changes shape all the way round and is itself again at 360 degrees. [Show me: the wing, turned a third of the way](show:flames/31-wing-turned). **Keep turning** does it by itself, once round in a minute; the picture is grainy while it moves and clears when it stops. [Show me: the wing, kept turning](show:flames/32-wing-turning)
- **Symmetry** gives the picture arms that are all alike, and **Mirrored** makes its left half the mirror image of its right. [Show me: three sails](show:flames/07-three-sails). [Show me: a rose window](show:flames/03-rose-window). [Show me: a beetle](show:flames/10-beetle)
- **Change** picks one move, and the settings under it are that move's: how often it is made, the two ways it bends the plane and how they are mixed, and its colour. Changing **Bent like** on a flame you like is the quickest way to something new.
- **Shape it by hand** shows the plain part of each move as a triangle: where the move puts the faint white triangle, before it bends anything. Drag a triangle by its larger corner to shift the move, or by a smaller corner to turn, stretch or lean it, and the flame follows. A click on a corner brings that move's settings into the panel, a right-click takes the move out of the flame, and **Add a move** puts one in. Apophysis, a program for designing flames, has an editor that works this way. [Show me: three moves to take hold of](show:flames/33-three-moves-to-shape-by-hand)
- **Brightness** and **Colour by** are about how the tally is shown: see [how a flame is lit and coloured](page:flame-colour).

The view stops zooming where the picture would never finish, for the reason the [attractor pictures](page:density) give.

## How these differ from Draves's own

In Draves's algorithm a move may add together any number of bends, each with a weight of its own; here a move has two, mixed. His program knows many more bends than the 23 here. And the arms and the mirror are made here in the simplest way: after every move the point is turned by a random number of arms, or put across the mirror on the toss of a coin.

## Where they come from

Scott Draves, an American digital artist, invented fractal flames in 1992 and gave the program away. It has since been built into other programs: Apophysis, an editor for flames, began as a translation of his code, and GIMP can draw them. The algorithm is set out in a paper he wrote with Erik Reckase, *The Fractal Flame Algorithm*. In 1999 he started [Electric Sheep](page:electric-sheep), in which many computers draw moving flames together.

The bends here are worked as his program, flam3, works them.

## On the web

- [Fractal flame, on Wikipedia](https://en.wikipedia.org/wiki/Fractal_flame)
- [Scott Draves, on Wikipedia](https://en.wikipedia.org/wiki/Scott_Draves)
- [Iterated function system, on Wikipedia](https://en.wikipedia.org/wiki/Iterated_function_system)
- [flam3, Scott Draves's program](https://github.com/scottdraves/flam3)

# Plants

Two more letters make a curve into a plant. An opening square bracket tells the turtle to remember where it is; a closing one sends it back there. So it can draw a side branch out to its tip, return, and carry on up the stem.

## A word that branches

This is the bush:

    start    F
    rule     F → FF+[+F-F-F]-[-F+F+F]
    angle    22.5 degrees

Every line becomes two lines of stem, then a twig of three lines curling one way, then a twig of three curling the other. The next generation does that to every line of the stem and of the twigs, and so the twigs grow twigs.

- [Show me: the bush](show:lsystems/05-bush). Pull **Generations** down to 1 and bring it up one at a time.
- **Draw it again** shows the turtle going out along each branch and jumping back.

## Letters that only grow

Some of the plants have a letter that draws nothing. This is the wild grass:

    start    X
    rules    X → F+[[X]-X]-F[-FX]+X
             F → FF
    angle    25 degrees

X is a bud. Each generation, every bud becomes a short stem with side shoots, each ending in a new bud, and every line already drawn doubles in length. Old wood gets longer while new growth appears at the tips, as it does in a living plant.

- [Show me: wild grass](show:lsystems/01-wild-grass)
- [Show me: a sapling](show:lsystems/07-sapling), [a fir](show:lsystems/06-fir), [a weed](show:lsystems/12-weed) and [a reed](show:lsystems/13-reed). The panel shows the word and rules of each.

## The same plant, another angle

**Angle** is how far the turtle turns at each plus and minus. It does to a plant what the wind or the light might.

- [Show me: the grass at 12 degrees](show:lsystems/16-ear-of-wheat). Its shoots lie close to the stem.
- [Show me: the bush at 10 degrees](show:lsystems/17-flame)

## The colours

**Colour by** starts on the branch: the trunk is one end of the palette, and each branch off a branch is a step further along. Lines are drawn thinner the further out they are.

## How real is it?

No plant grows from a rule as simple as these. But the idea behind them is a real one: a plant has no plan of its whole shape. Each growing tip follows the same small set of instructions, and the shape of the whole is what comes of that. The rules here are among the simplest that give something plant-like. Models of real plants are built on the same idea, with a good deal more in their rules.

The names of the plants here are this program's, given for what they look like.

One of the plants is [grown by chance](page:chance-plants). For how the word and the turtle work, see [plants and curves](page:lsystems).

## On the web

- [L-system, on Wikipedia, where the wild grass is the fractal plant](https://en.wikipedia.org/wiki/L-system)
- [Paul Bourke's L-system manual, with the rules of the bush, the sapling, the fir, the weed and the reed](https://paulbourke.net/fractals/lsys/)
- [The Algorithmic Beauty of Plants, on Wikipedia](https://en.wikipedia.org/wiki/The_Algorithmic_Beauty_of_Plants)

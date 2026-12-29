# A tree to bend

A trunk with a fork at its top, and every branch of the fork forks the same way, turned and shrunk as that branch is. Drag the tips of the first branches and every fork in the tree follows.

## Try it

- **Drag the tip of a branch** at the first fork (the marked points). Pull it out and the tree spreads. Push it in towards the top of the trunk and the tree shrinks into its fork.
- With **Both sides alike** ticked the two branches move together, as in a mirror. Untick it to bend one branch by itself: [show me a tree leaning over](show:tree/03-leaning-over).
- **Add a branch** gives every fork one more, up to four: [show me three at every fork](show:tree/05-three-at-every-fork). Right-click a tip to take its branch away. With one branch left the tree is a single line that [winds into a spiral](show:tree/04-a-spiral).
- [Show me the H tree](show:tree/02-the-h-tree): branches square to the trunk, each about 0.71 as long as what it grows from.
- **Grow it again** grows the tree from its trunk, a generation at a time.
- Zoom in on a branch part of the way up. What grows from it is the whole tree, smaller, less the forks already behind it.

## The rule

The trunk is one line. At its top stand the branches of the first fork. Each branch is the trunk again, shorter by some ratio and turned by some angle. And each has at its own top the same fork, shrunk by the same ratio and turned by the same angle as the branch itself.

So the part of the tree that grows from a branch is a copy of the whole tree, smaller and turned. That is all the handles set: where the copies go.

A tree like this with two branches alike is called a fractal canopy. It is among the easiest fractals to make.

Each generation has as many times more twigs as there are branches at a fork. With two, twelve generations make 8,191 lines.

## The tips of the twigs

Grown for ever, the tree would have tips without end, and they make a fractal of their own. As long as the tree's copies of itself do not overlap too much, the dimension of the tips can be worked out from the branches' lengths alone. It is the number D for which the lengths, each raised to the power D, add up to 1:

    r1^D + r2^D + ... = 1

Two branches each half as long as the trunk give 1/2 + 1/2 = 1, so D is 1: the tips have the dimension of a line. Longer branches give more, and the panel works it out for the tree in hand. See [what a fractal is](page:fractals).

In [the H tree](show:tree/02-the-h-tree) each branch is shorter by a factor of the square root of 2. Squared, that is a half, and two halves make 1: the dimension is 2. The H tree comes as close as you like to every point of a rectangle. Its shape is commonly used in microchips, to carry the clock's signal to every part of the chip.

## Where it comes from

Benoit Mandelbrot described trees of this kind with thickened branches. A tree built of squares in place of lines, the Pythagoras tree, was invented by the Dutch mathematics teacher Albert E. Bosman in 1942.

## On the web

- [Fractal canopy, on Wikipedia](https://en.wikipedia.org/wiki/Fractal_canopy)
- [H tree, on Wikipedia](https://en.wikipedia.org/wiki/H_tree)
- [Hausdorff dimension, on Wikipedia](https://en.wikipedia.org/wiki/Hausdorff_dimension)

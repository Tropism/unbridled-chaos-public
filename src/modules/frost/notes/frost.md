# Frost

Specks wander at random over a pane of squares. One that touches ice freezes where it is, and becomes ice for the next to touch. From a single frozen square this grows a tree with branches on its branches. Plant the ice yourself with the mouse.

## Try it

- [Show me: a seed in the middle](show:frost/01-a-seed-in-the-middle). Press **Start again** to watch it grow from one square. The colours are the order of freezing: the oldest ice is at the heart.
- **Click on the picture** to plant a square of ice, and drag to draw a line of it. Drag with the right button to melt ice away. [Show me: a pane to plant](show:frost/05-plant-your-own). Write your name and watch it grow whiskers.
- [Show me: a line along the bottom](show:frost/02-a-line-along-the-bottom). The frost grows up from the line like a row of trees, and the tall ones starve the short ones.
- [Show me: a frame all round](show:frost/03-a-frame-all-round) grows inwards, and [a dozen seeds](show:frost/04-a-dozen-seeds) grow until they have used up the mist between them.
- **Mist** is how many specks there are to begin with: [thin mist](show:frost/08-thin-mist) grows slow and wispy, [thick mist](show:frost/06-thick-mist) fast and bushy.
- **Stickiness** is the chance that a speck touching ice freezes at each step: [show me frost that is not very sticky](show:frost/07-not-very-sticky).

## The rule

At every step the specks shuffle: nearly every one moves one square, across or up or down, by chance. A speck that finds ice on any of the eight squares round it freezes, and is ice from then on. Ice never moves. Specks cannot leave the pane, and no new ones arrive: when the last has frozen, the frost is finished.

That is all. Nothing in the rule says "branch".

## Why it branches

A speck wandering in from far away is much more likely to meet the tip of a branch than to find its way down into the gap between two branches. So tips grow, and gaps stay empty. A bump that happens to get a little ahead catches more specks, gets further ahead, and becomes a branch; bumps on the branch do the same.

You can see the specks being used up. Round the frost there is a dark border where few are left, and the mist is still thick only far from any ice.

With less **Stickiness** a speck that touches ice may wander on, and get deeper in before it freezes. The gaps fill up, and the frost is thicker and mossier.

## How much of the pane it fills

Never much of it. Every speck that freezes is one square of ice, so when the frost is finished the ice covers just what the mist did at the start, and the panel says how much that is. What the frost does is spread that little as far as it will go.

That is what makes it a fractal: a shape with more to it than a line and less than a filled patch. A number, the dimension, says where between the two a shape falls: 1 for a line, 2 for a filled patch. For trees grown by particles free to go anywhere, not held to a grid, it is about 1.71. A grid of squares changes that slightly. See [what a fractal is](page:fractals).

## Where it comes from

T. A. Witten and L. M. Sander proposed this in 1981, and called it diffusion-limited aggregation: the growing is held back only by how slowly the specks wander in. The trees are called Brownian trees, after Brownian motion, the random wandering of small particles. The same shapes turn up where metal is deposited from a solution by an electric current, in mineral deposits, and in the tree-like burns that a high voltage leaves inside a block of plastic.

The picture looks like frost on a window, which is where its name here comes from. It is not a model of real frost.

The specks here all move at once, by a rule that turns blocks of four squares a quarter turn one way or the other. Rules on blocks like these are named after Norman Margolus.

## On the web

- [Diffusion-limited aggregation, on Wikipedia](https://en.wikipedia.org/wiki/Diffusion-limited_aggregation)
- [DLA, by Paul Bourke: seeds that are points, lines and circles, and what stickiness does](https://paulbourke.net/fractals/dla/)
- [Block cellular automaton, on Wikipedia](https://en.wikipedia.org/wiki/Block_cellular_automaton)

# Cyclic worlds

Colours in a circle, each eaten by the next. A cell stays as it is until one of its neighbours has the next colour round; then it takes that colour. Scattered at random, the colours sort themselves into spirals that turn for ever.

## Try it

- [Show me: from the start](show:universes/13-the-start-of-the-spirals). Watch it go through three stages. First, noise. Then blocks of one colour spread, eating the noise. Then spirals appear and take over, until every cell is turning through the colours in step with its neighbours.
- [Show me: the spirals](show:universes/12-spirals), some time later.
- **Colours** is how many there are in the circle. With few, spirals form everywhere at once. With more they are rarer and take longer to spread: with 20 it takes thousands of generations, and with 24 this world freezes before a single one has formed. Try **Another start**.
- **Draw with the mouse** draws in one colour, and each new stroke is of the next colour round the circle. Where a stroke crosses a patch of the colour it eats, it spreads into the patch; where it does not, it sits there until something eats it. Among spirals, where every cell is turning, a stroke is soon swallowed.
- **It takes** is how many neighbours of the next colour a cell needs before it is eaten, and **Neighbours** is whether the four cells beside it count, or all eight round it. [Show me: three colours, eight neighbours, and it takes three](show:universes/14-swirls). [Show me: four colours](show:universes/15-four-colours)

## The rule

    a cell of colour k becomes colour k + 1 if enough of its neighbours are colour k + 1
    (after the last colour comes the first)

The centre of a spiral is a small ring of cells holding every colour in order. Each cell of the ring is eaten by the next in turn, round and round, and nothing can stop it. Such a ring is called a demon. Once a world has demons their waves spread until they fill it.

## Where it comes from

The cyclic cellular automaton was developed by David Griffeath. Its spirals look like the rings and spirals that form in a dish of the Belousov-Zhabotinsky reaction, a chemical mixture that keeps swinging back and forth by itself, found by Boris Belousov in 1951.

## Read more

- [Cyclic cellular automaton](https://en.wikipedia.org/wiki/Cyclic_cellular_automaton), on Wikipedia.
- [The Belousov-Zhabotinsky reaction](https://en.wikipedia.org/wiki/Belousov%E2%80%93Zhabotinsky_reaction), on Wikipedia.

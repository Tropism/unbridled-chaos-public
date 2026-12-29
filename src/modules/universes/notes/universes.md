# Toy universes

A toy universe is a grid of cells with one law of nature. Every cell holds a number, and at every tick of the clock each cell takes a new number that depends only on its own and its neighbours'. That is all there is, and it is enough for things to be born, travel, collide and die.

## Try it

- **Kind of world** chooses the sort of law. [Life and its kin](page:life) have cells that are alive or dead. [Cyclic worlds](page:cyclic) have colours that eat each other in a circle. [Excitable worlds](page:excitable) carry waves.
- Untick **Running** and press **One generation** to go a tick at a time. Zoom in until you can see the cells: nothing ever happens to a cell that its eight neighbours did not cause.
- **Start again** runs the same world from its start: it does exactly the same thing again. **Another start** scatters the cells differently, and the story is a different one.
- **Speed** is in generations a second.

## The rules of the game

- Such a world is called a cellular automaton. Time goes in steps called generations, and every cell changes at once, each looking at how things stood the generation before.
- A cell's neighbours are the eight cells round it, or in some worlds only the four that share a side with it.
- The world here has edges that join up: what goes off the right comes back on the left, and the top joins the bottom. So no cell is on an edge, and something that sets off in one direction comes round again.
- Nothing is left to chance once a world has started. The start, the rule and the number of generations fix everything, which is how a bookmark can bring a world back: it runs it again from the start.

## Where it comes from

Cellular automata were thought of in the 1940s by Stanislaw Ulam and John von Neumann, at Los Alamos. The best known is John Conway's Game of Life, of 1970.

The original program had a part called Toy Universes, "that shows cellular automata". The worlds here are a choice of well-known ones, and each generation is worked out for every cell at once by the graphics card.

## Read more

- [Cellular automaton](https://en.wikipedia.org/wiki/Cellular_automaton), on Wikipedia.
- [The original program](https://github.com/rudyrucker/chaos), with its manual.

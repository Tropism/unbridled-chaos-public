# Life and its kin

Cells that are alive or dead. In Life a dead cell with exactly three live neighbours comes alive, a live cell with two or three stays alive, and every other cell dies or stays dead. From that come shapes that sit still, shapes that blink, and shapes that walk.

## Try it

- [Show me: Life](show:universes/01-life), from a scatter of cells. It boils, then settles into small still shapes and blinkers, with now and then a glider crossing.
- [Show me: Life, close up](show:universes/04-life-close-up), slowly. Count a cell's neighbours and say what it will do.
- [Show me: a glider gun](show:universes/02-a-glider-gun). Each glider is five cells that are the same shape again four generations later, one cell further on. The gun makes one every thirty generations. The gliders go round and round the world, a little further over each time, and at about generation 18,400 the first of them comes back to the gun and wrecks it. [Show me: the gun, much later](show:universes/18-the-glider-gun-much-later)
- [Show me: the R-pentomino](show:universes/03-the-r-pentomino), which starts as five cells. Press **Start again** to see it from the beginning.
- **Afterglow** leaves a fading mark where a cell has died, so that you can see where things have been. The rule does not see it.
- **Draw with the mouse**: tick it, then drag on the picture to draw live cells, and drag with the right button to rub them out. [Show me: a gun to meddle with](show:universes/19-a-gun-to-meddle-with). Draw across the stream of gliders, or on the gun.
- [Show me: a blank page](show:universes/20-a-blank-page). Draw something and tick **Running**, or press **One generation** to go a step at a time. The five cells below are a glider.

    . o .
    . . o
    o o o

What you draw is in the world on the screen and nowhere else. A saved picture shows it. A bookmark does not keep it, and **Start again** brings back the world as it began.

## Life

John Conway devised Life in 1970, and it was first published that October in Martin Gardner's column in *Scientific American*. The neighbours are the eight cells round a cell.

    born with 3 live neighbours; survives with 2 or 3

- A **still life** does not change from one generation to the next. An **oscillator** comes back to where it started after some generations. A **glider** travels.
- The **R-pentomino** is five cells that take 1103 generations to settle down, into 116 cells, six of them gliders that have left. Here the world's edges join, so those gliders come round again and later hit what was left behind.
- Conway offered fifty dollars to the first person to settle whether any pattern can grow for ever. A team at MIT led by Bill Gosper won it in November 1970 with the **glider gun**, which sends out its first glider in its 15th generation and another every 30th from then on.
- Life can compute anything a computer can: patterns in it can be built to work as one.

## Its kin

Each of these differs from Life only in how many live neighbours bring a cell to life (B) and keep it alive (S). Life is B3/S23.

- **HighLife**, B36/S23. Like Life, and it has a small pattern that makes copies of itself. [Show me](show:universes/05-highlife)
- **Day & Night**, B3678/S34678. Swap alive and dead everywhere and it does the same thing. [Show me](show:universes/06-day-and-night)
- **Seeds**, B2/S. Every live cell dies at once, and still most patterns explode. [Show me](show:universes/07-seeds)
- **Replicator**, B1357/S1357. Every pattern is replaced by copies of itself, again and again. [Show me](show:universes/08-replicator)
- **Life without Death**, B3/S012345678. No cell ever dies, and patterns grow like ink blots. [Show me](show:universes/09-life-without-death)
- **Anneal**, B4678/S35678. A scatter of cells draws itself together into smooth blobs, and the blobs' edges slowly shorten. [Show me](show:universes/10-anneal)
- **Diamoeba**, B35678/S5678. Large diamonds with restless edges. Start it half full.
- **2x2**, B36/S125. A pattern made of blocks of four stays made of blocks of four.
- **Morley**, B368/S245. Named after Stephen Morley. It has very slow spaceships.
- **34 Life**, B34/S34. It has many small oscillators and spaceships, but large patterns tend to explode.

## Brian's Brain

Brian Silverman's rule has three states: on, dying and off. An off cell turns on if exactly two of its neighbours are on. Every on cell is dying a generation later, and off the generation after that; a dying cell does not count as on, and cannot be turned on. Almost everything in it travels. [Show me](show:universes/11-brians-brain)

## Read more

- [Conway's Game of Life](https://en.wikipedia.org/wiki/Conway%27s_Game_of_Life), on Wikipedia.
- [Life-like cellular automaton](https://en.wikipedia.org/wiki/Life-like_cellular_automaton), on Wikipedia: these rules and more.
- [Brian's Brain](https://en.wikipedia.org/wiki/Brian%27s_Brain), on Wikipedia.

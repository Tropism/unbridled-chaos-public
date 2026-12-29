# How a flame is lit and coloured

A flame is a tally of where one point has landed. Two ideas of Draves's turn the tally into something like smoke: brightness that goes by how many times over a place was visited, and a colour that remembers the way the point came.

## Brightness

The busiest places in a flame are visited thousands of times more often than the wisps round them. Shown plainly, the wisps would be black beside a few white specks. So the brightness goes by the logarithm of the count: each step brighter stands for so many times more visits, not so many more. It is the kind of scale the eye uses for light, and it is why a flame looks lit from within.

**Brightness** in the panel lifts the wisps; the busiest places are bright whatever it is set to. The wisps are also why a flame takes longer to finish than the chaos game: the program throws several times as many points at it, so that the faint parts are smooth too.

## Colour by the moves it took

Each move has a colour of its own, a place along the palette: **Its colour** in the panel. The point carries a colour with it, and every move pulls that colour half-way to its own. So the colour a point arrives with says which moves brought it there: the last counts for half, the one before for a quarter, the one before that for an eighth.

    colour after a move = (colour before + the move's colour) / 2

A pixel is given the palette's colour at the average place of the points that landed in it (so where points from the two ends of the palette meet, the pixel has the colour of its middle). Parts of the picture that are reached the same way come out the same colour, which is what picks the separate sheets and ribbons apart. [Show me: smoke](show:flames/04-smoke)

It is the idea behind colouring [the chaos game](page:chaosgame) by the corner last jumped to, made smooth.

## Colour by how often

The other choice under **Colour by** runs the palette from the places seldom visited to the busiest, as the [attractor pictures](page:density) do. The sheets are no longer told apart, but the folds where the point lingers stand out. [Show me: the same smoke, coloured by how often](show:flames/29-smoke-by-how-often)

The palette itself, and letting the colours drift round it, are as for every picture here: see [how the pictures are coloured](page:colour).

## On the web

- [Fractal flame, on Wikipedia](https://en.wikipedia.org/wiki/Fractal_flame)
- [Tone mapping, on Wikipedia](https://en.wikipedia.org/wiki/Tone_mapping)

# How the pictures are coloured

The colours are not part of the mathematics. The sums give every point a number, and a palette turns numbers into colours. Change the palette and the same numbers make a different picture.

## What the number is

- **The Mandelbrot family**: how many goes of the rule it took for the point to run away. Points that never run away are black. See [the Mandelbrot set](page:mandelbrot).
- **Newton fractals**: which solution the point ended up at, shaded by how long it took. See [Newton fractals](page:newton).
- **Strange attractors**: how fast each point is moving.
- **Attractor pictures**: how often the point landed there, or how far it had just jumped. See [attractor pictures](page:density).
- **The chaos game**: how often the point landed there, or which move brought it. See [pictures made of small copies of themselves](page:small-copies).
- **Magnets and pendulum**: which magnet the bob ended over, shaded by how long it took to be caught. See [basins of attraction](page:basins).
- **Fractal forgeries**: how high the land stands above the sea, or how deep the sea bed lies below it. The shore is where the palette begins. See [fractal forgeries](page:forgeries).

## The colour controls

- **The palette strip**, with an arrow at each end, steps through the palettes. P is the next one, Shift+P the one before.
- **Edit** (E) opens the palette for changing: click its bar to add a colour, drag the markers, pick each one's colour. Colours you make stay with the picture, and can be saved as a palette of your own.
- **Offset** slides the palette along, so different numbers get different colours.
- **Stretch** spreads the palette over more of the numbers, or packs it into fewer.
- **Smoothness**, for the Mandelbrot family, blends from one count to the next. Turned right down, each count is one flat band of colour, which is how these pictures looked in the 1980s.
- **Light it from one side**, for the pictures that are a number at every point (the Mandelbrot family, Newton's roots, the magnets, the mirror circles, Lyapunov fractals), treats the numbers as heights and lights the ground they make from one side, the way a map shades its hills. Slopes that face the light are brightened and slopes that face away are darkened; the colours stay what they were. Hold L and move the mouse to carry the light about: it comes from where the pointer is, and stands lower the further the pointer is from the middle of the picture. A low light picks out every ripple. See [elephants in relief](show:mandelbrot/22-elephants-in-relief).
- **Cycle the colours** (C) slides the palette along continuously. Nothing is worked out again, which is why it stays quick however deep the zoom.

## Iterations

For the Mandelbrot family there is one more number that changes the picture: how many goes the program allows before it gives up and calls a point black. More goes show finer detail at the edge and take longer. It is chosen automatically as you zoom; the keys [ and ] change it by hand and A hands it back.

## On the web

- [Plotting algorithms for the Mandelbrot set, on Wikipedia](https://en.wikipedia.org/wiki/Plotting_algorithms_for_the_Mandelbrot_set)

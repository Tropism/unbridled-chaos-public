# Fractal forgeries

Land that was never anywhere: a made-up surface, rough in the way real land is rough, seen as a landscape, a map, a planet or clouds. It is a forgery in the plain sense. Nothing was measured or copied, and yet it passes for the real thing.

## Try it

- **Seen as** shows the land four ways. The map, the landscape and the clouds are one surface; the planet is made the same way, but wrapped round a ball, so its coasts are its own. The landscape is the piece of the map that was on screen: choose Map, fly somewhere, then choose Landscape, and it is that land. Choose Map again and you are back where you left it.
- Turn **Layers** down to 1 and bring it back up a step at a time, and watch the land being made. [Show me: three layers](show:forgeries/08-three-layers).
- **Dimension** is how rough it is. [Show me: smooth hills](show:forgeries/07-smooth-hills), and [a rougher land](show:forgeries/06-a-rougher-land).
- The map can be zoomed a hundred thousand million times, and there are always smaller bays in the bays. (It stops there only because the computer's numbers run out of digits.) [Show me: a small piece of the coast](show:forgeries/10-a-small-piece-of-the-coast).
- A landscape can be made of a piece of any size. [Show me: a hundredth of the map](show:forgeries/14-a-hundredth-of-the-map).
- **Another world** makes a new one, and shows the whole of it. Every number on the World slider is a different world, and the same number is always the same one.
- Bring **Sun height** down for long shadows. [Show me: a low sun](show:forgeries/05-a-low-sun).

## How the land is made

Start with one smooth, rolling sheet: hills and hollows of about the same width, placed at random. Add a second sheet with bumps half as wide and a little over half as tall. Then a third, half as wide again, and so on. The first sheets give the continents and the mountain ranges; the later ones the foothills, the gullies and the wiggles of the shore.

    height = sheet 1 + s x sheet 2 + s^2 x sheet 3 + ...

- Every sheet is the same kind of thing at a different size, so the land has the same kind of roughness whether you look at a thousand miles of it or one. That is what makes it a fractal: see [rough the same at every size](page:roughness).
- The number s says how much shorter each sheet's bumps are than the last's. **Dimension** sets it. With s small the later sheets hardly matter and the land is smooth; with s near 1 they matter as much as the first and the land is all spikes.
- Each sheet is made from random slopes set at the corners of a grid and blended smoothly between them. This kind of sheet was devised by Ken Perlin in 1983, after he had worked on the film *Tron*, and is called Perlin noise.
- The picture shows as many sheets as its pixels can: bumps finer than a couple of pixels would only be speckle. Zoom in and finer ones are added, for as far as the map can be zoomed. A saved picture, having more pixels, shows more sheets than the window does.

## The four pictures

- **Landscape**: a square block of the land, with the sea filling it to **Sea level**. For every pixel the program follows a line from your eye until it meets the land or the water, then works out which way the ground faces there, whether a hill stands between it and the sun, and so how bright it is. The heights are scaled to suit the piece, so that a small piece of the map makes as good a block as a large one.
- **Map**: the same land from straight above, shaded as if lit from one side.
- **Planet**: a globe made the same way, with the sheets filling space and the globe's surface cut through them. Snow comes lower towards the poles.
- **Clouds**: the map again, read as a sky. The high ground is cloud, and **Cloud cover** is where it begins.

## The colours

The colours go by height. The shore is where the palette begins: the land climbs through the first half of the palette, and the sea bed sinks through the second half, starting from the far end. The Atlas palette is made for this: sand, green, rock and snow one way, and shallows down to the deep the other. Any palette will do, and gives some other world.

In a small piece of the map the heights differ too little for colours to tell them apart: a real map of one field is all one green. So there the small rises and dips are coloured as if they were taller and deeper than they are, and every piece has its lowlands and its peaks. Land still never takes the sea's colours, nor the sea the land's, so a shore is always where it truly is.

**Stretch** spreads the colours over more or less height, and with **Smoothness** turned down each band of height is one flat colour, as on a contour map. See [colour](page:colour).

## Where it comes from

Benoit Mandelbrot was the first to propose that the Earth's rough surfaces could be imitated this way. In July 1980 Loren Carpenter showed a two-minute computer film, *Vol Libre*, of landscapes made by such a method, and in 1982 a landscape of the kind first appeared in a cinema film, *Star Trek II*.

The original program had a part called Fractal Forgeries, which showed "clouds, maps, mountain ranges, and planets". Here they are drawn afresh many times a second, which is why you can fly over them.

## Read more

- [Fractal landscape](https://en.wikipedia.org/wiki/Fractal_landscape), on Wikipedia.
- [Perlin noise](https://en.wikipedia.org/wiki/Perlin_noise), on Wikipedia.
- [Loren Carpenter](https://en.wikipedia.org/wiki/Loren_Carpenter), on Wikipedia.
- [Landscapes and clouds made from noise](https://paulbourke.net/fractals/noise/), by Paul Bourke: other ways of making them.
- [The original program](https://github.com/rudyrucker/chaos), with its manual.

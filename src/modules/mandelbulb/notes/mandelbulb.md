# The Mandelbulb

The Mandelbrot set's rule, tried in space. Every point of a solid block is put through "raise it to a power, then add the point you began with", over and over, and the points that never run away make a bulb covered in bulbs. Turn it over, and fly down to its surface.

## Try it

- Drag to turn the bulb. The wheel, or the + key, brings you closer.
- **Click a place on the bulb** to look at it closely. The view turns about one place, and to begin with that is the middle of the bulb, which is inside it. A click makes it the place you clicked: you stay where you are and turn to face it, and from then on the wheel takes you down to it and dragging looks round it. Click again whenever something new has caught your eye. **Circle what is in the middle** does the same for whatever is in the middle of the picture, and **Circle the whole bulb** puts things back. [Show me: the crown, from above](show:mandelbulb/02-the-crown).
- **Power** is the power in the rule. [Show me: power 2](show:mandelbulb/11-power-2), [power 3](show:mandelbulb/13-power-3), [power 5](show:mandelbulb/16-power-5) and [power 12](show:mandelbulb/18-power-12). It need not be a whole number: [show me: power 2.5](show:mandelbulb/20-between-powers).
- **Goes** is how many times the rule is tried before a point is taken to have stayed. With few the bulb is a smooth lump; each one more carves it finer. Left alone, the program gives it more as you come closer. [Show me: four goes](show:mandelbulb/four-goes).
- **Light from** and **Light angle** move the lamp, which is carried with you as you turn. [Show me: raking light](show:mandelbulb/09-raking-light).
- **Colour by** chooses what picks a place's colour. [Show me: coloured by how far out it is](show:mandelbulb/10-by-how-far-out).
- Some places to start from: [under the bulb](show:mandelbulb/03-under-the-bulb), [a field of bulbs](show:mandelbulb/05-a-field-of-bulbs), [honeycomb](show:mandelbulb/07-honeycomb).

## The rule

The [Mandelbrot set](page:mandelbrot) comes from squaring the points of a flat sheet. To square such a point, square its distance from the middle and double its angle round the middle. Then add the point you began with, and do it again; the set is the points that never run away.

Nothing quite like that squaring exists for the points of space. The numbers of the flat sheet, the complex numbers, have no counterpart in three dimensions, so there is no one true Mandelbrot set there. (There are counterparts in four dimensions, and Mandelbrot sets made with them.)

The Mandelbulb is a made-up answer. A point of space has a distance from the middle and two angles, as a place on the Earth has its latitude and its longitude. To raise the point to the power n, raise its distance to the power n and multiply both of its angles by n.

    r = the distance from the middle
    a = the angle down from the pole
    b = the angle round the pole
    v^n = r^n x (sin(n a) cos(n b),  sin(n a) sin(n b),  cos(n a))

Then, as before:

    v -> v^n + c,   starting with v at the middle

and the bulb is every point c for which v never runs away.

## Things to look for

- With the power 2, which is the plain rule, the result is a stretched and stringy thing, not much like the Mandelbrot set. With powers above 3 it becomes a bulb with a worked surface, and the higher the power the more lobes it has. Many pictures of it are made with the power 8, which is why it opens there.
- Look down on the bulb from above. Round the pole it is the same n - 1 times over: seven times for the power 8, eight for the power 9. (Turn a point a seventh of the way round, and the power 8 turns it eight sevenths: once round and a seventh more.) [Show me: power 9, from above](show:mandelbulb/17-power-9-crown).
- On the pole itself, with a whole power, the rule comes to the ordinary one for plain numbers: a point there stays there, and its height is raised to the power and added to. So the bulb with the power 2 reaches from -2 up to 1/4 on the pole, exactly as the Mandelbrot set does along its middle line.
- No point of the bulb is further from the middle than 2 for the power 2, and less for the higher powers: about 1.1 for the power 8.
- Some of the surface is as finely worked as anything in the Mandelbrot set. Other parts are pulled out smooth, like toffee, however close you come.
- Between two whole powers the bulb has a seam down one side, where the angle round the pole starts again from nothing and the multiplied angle does not meet itself.

## Where it came from

The Mandelbulb was developed in 2009 by Daniel White and Paul Nylander. Shapes of its kind have since been used in films, among them *Big Hero 6* (2014), *Doctor Strange* (2016) and *Annihilation* (2018).

The bulb has no outline that can be drawn directly, only a test of whether a point belongs to it. How a picture is made from that is on its own page: [how a solid fractal is drawn](page:bulb-drawing).

## Read more

- [How a solid fractal is drawn](page:bulb-drawing)
- [The Mandelbrot set](page:mandelbrot), and [higher powers of it](page:multibrot) in the flat.
- [Mandelbulb](https://en.wikipedia.org/wiki/Mandelbulb), on Wikipedia.

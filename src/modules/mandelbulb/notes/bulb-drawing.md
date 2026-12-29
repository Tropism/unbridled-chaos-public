# How a solid fractal is drawn

The bulb has no formula for its surface, only a test of whether a point belongs to it. So for every pixel the program walks out along the line of sight in strides, each as long as is safe, until it comes to the bulb.

## Walking the line of sight

A flat fractal is easy to draw: every pixel is a point, and the point is tested. A solid one is seen from outside, and what matters is the first of it that each line of sight meets. Testing every point along the line would take for ever, and would still miss anything thinner than the steps.

The way out is a number that the test gives for nothing. When a point runs away, how quickly it ran tells roughly how far it is from the bulb:

    distance to the bulb is about   0.5 x r x ln(r) / r'

Here r is how far the point had got when it was given up, and r' is how fast that would change if the point were nudged, which is kept track of as the rule is worked.

- Within about that distance there is nothing to hit, so the walk can take a stride of nearly that length in one go. Far from the bulb the strides are long; close to it they shorten.
- It is an estimate and now and then too long, so the program takes seven tenths of it.
- The walk ends when the bulb is nearer than half the width of what one pixel shows there. That is the surface, as far as this picture can tell.
- So the bulb you see is the true one made a little fatter, by half a pixel. Come closer, and a pixel shows less, the fattening shrinks, and finer bumps come out of it. [Show me: a field of bulbs](show:mandelbulb/05-a-field-of-bulbs).

This way of drawing is called sphere tracing: around each point of the walk there is a ball known to be empty, and the next stride goes to its edge. It was used for solid fractals in a paper of 1989 by Hart, Sandin and Kauffman, *Ray Tracing Deterministic 3-D Fractals*, and set out in general by John Hart in 1995.

## Light

Where the walk ends, the program works out how that place is lit.

- **Which way it faces.** The estimate of distance is asked for at four places close by. It grows fastest straight out of the surface, and that gives the direction the surface faces. The more squarely it faces the lamp, the brighter it is.
- **Shadow.** A second walk is taken from the place towards the lamp. If it meets the bulb, the place is in shadow; if it only passes close to it, the place is in the soft edge of one. **Shadows** turns this off.
- **Hollows.** A few steps are taken straight out from the surface. If the bulb is still close by all the way, the place is at the bottom of a pit or a crack and little light from around can reach it, so it is darkened. This is what makes the surface look carved.
- **Shine.** A place that faces half way between you and the lamp gets a small bright glint.

The lamp is carried with you: **Light from** and **Light angle** say where it is held, measured from the direction you are looking in. Turn the bulb and it stays lit.

## Colour

Light gives the brightness; the palette gives the colour. With **Colour by** set to how near the middle it came, a place is coloured by the closest its point came to the middle while the rule was being worked, which follows the bulb's own structure and lays the colours in bands and whorls. Set to how far out it is, the colour goes by the place's distance from the middle of the bulb: the tips one colour, the pits another. See [colour](page:colour).

## How far it goes

- A still picture is the average of eight drawings, each with its lines of sight shifted a little within their pixels. That is what smooths the edges. While you are steering, one is drawn.
- The graphics card does this work with numbers of about seven digits, and they run out when a pixel shows a few millionths of the bulb's width: about a thousand times closer than the opening view. The wheel stops there.
- If you fly inside the bulb there is nothing to see, and the picture is one dim colour. Turn back, or move away.
- A saved picture has more pixels than the window, so each shows less of the bulb and the surface is drawn finer.

## Read more

- [The Mandelbulb](page:mandelbulb)
- [Ray marching](https://en.wikipedia.org/wiki/Ray_marching), on Wikipedia: sphere tracing is described there.
- [Mandelbulb](https://en.wikipedia.org/wiki/Mandelbulb), on Wikipedia.

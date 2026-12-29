# The bends

What makes a flame of the chaos game: each move bends the plane after shrinking it. Draves called the bends variations. Each is a simple sum that takes every point of the plane somewhere else: 23 of his are here.

## Seeing one at work

Each link below shows the same three moves, the ones that give Sierpinski's triangle, all bent the same way. Drag **Bend** down to 0 to see the triangle they came from, and back up to watch it go.

A flame bends again with every move, so these are not the triangle bent once: they are what is left when shrinking and bending have been done for ever. Some bends on their own squash everything nearly flat, or scatter it. They earn their keep mixed with a plainer one, which is what **And like** and **Mix** are for.

## Folding the plane up

- **Straight** is no bend at all (Draves's name for it is linear). [Show me](show:flames/bent-straight)
- **Sinusoidal** takes the sine of each coordinate. The whole plane, however far out, is folded into one square, wave upon wave. [Show me](show:flames/bent-sinusoidal)
- **Cylinder** does that across and leaves up and down alone. [Show me](show:flames/bent-cylinder)
- **Bent** stretches the left half of the plane to twice its width and squashes the lower half to half its height. [Show me](show:flames/bent-bent)
- **Cosine**, **Exponential** and **Tangent** fold with waves one way and let the other way grow fast, which throws wisps far out. [Show me: cosine](show:flames/bent-cosine). [Show me: exponential](show:flames/bent-exponential). [Show me: tangent](show:flames/bent-tangent)

## Turning it inside out

- **Spherical** turns the plane inside out about the circle 1 from the middle: what was near the middle goes far away, and what was far comes near. [Show me](show:flames/bent-spherical)
- **Bubble** draws the whole plane inside that circle. [Show me](show:flames/bent-bubble)
- **Eyefish** and **Fisheye** draw it inside a circle twice as big; the fisheye changes across for up as it does so. [Show me: eyefish](show:flames/bent-eyefish). [Show me: fisheye](show:flames/bent-fisheye)
- **Hyperbolic** and **Cross** send points near the middle, or near the diagonals, flying outwards. [Show me: hyperbolic](show:flames/bent-hyperbolic). [Show me: cross](show:flames/bent-cross)

## Winding it round

These go by how far a point is from the middle and which way it lies.

- **Swirl** turns each point round the middle, the further out the further round. [Show me](show:flames/bent-swirl)
- **Horseshoe** doubles every point's angle, wrapping the plane twice round the middle. [Show me](show:flames/bent-horseshoe)
- **Julia** does the opposite: it halves the angle and takes the square root of the distance, as finding a [Julia set](page:julia) backwards does. A square root has two answers, so it tosses a coin for which. [Show me](show:flames/bent-julia)
- **Polar** unrolls the plane: the angle goes across and the distance up. [Show me](show:flames/bent-polar)
- **Disc** changes them over: the angle becomes the distance and the distance the angle. [Show me](show:flames/bent-disc)
- **Heart**, **Handkerchief**, **Spiral**, **Diamond** and **Ex** each mix the angle and the distance in a way of their own. [Show me: heart](show:flames/bent-heart). [Show me: handkerchief](show:flames/bent-handkerchief). [Show me: spiral](show:flames/bent-spiral). [Show me: diamond](show:flames/bent-diamond). [Show me: ex](show:flames/bent-ex)

## The sums

The point is (x, y). It is r from the middle, and t is its angle, which Draves's program measures from the y axis round towards the x axis: so x = r sin t and y = r cos t.

    sinusoidal    (sin x, sin y)
    spherical     (x, y) / r^2
    swirl         (x sin r^2 - y cos r^2, x cos r^2 + y sin r^2)
    horseshoe     ((x - y)(x + y), 2 x y) / r
    polar         (t / pi, r - 1)
    handkerchief  r (sin(t + r), cos(t - r))
    heart         r (sin(t r), -cos(t r))
    disc          (t / pi) (sin(pi r), cos(pi r))
    spiral        (cos t + sin r, sin t - cos r) / r
    hyperbolic    (sin t / r, r cos t)
    diamond       (sin t cos r, cos t sin r)
    ex            (p^3 + q^3, p^3 - q^3) r, with p = sin(t + r), q = cos(t - r)
    julia         sqrt(r) (cos(t / 2 + w), sin(t / 2 + w)), with w either 0 or pi
    bent          (x or 2 x if x < 0, y or y / 2 if y < 0)
    fisheye       (y, x) 2 / (r + 1)
    exponential   exp(x - 1) (cos(pi y), sin(pi y))
    cosine        (cos(pi x) cosh y, -sin(pi x) sinh y)
    eyefish       (x, y) 2 / (r + 1)
    bubble        (x, y) / (r^2 / 4 + 1)
    cylinder      (sin x, y)
    tangent       (sin x / cos y, tan y)
    cross         (x, y) / |x^2 - y^2|

A move takes the point to where its plain part sends it, bends that place both of its two ways, and mixes the two. With **Bend** below 1, the point goes only part of the way from the plain place to the bent one.

## On the web

- [Fractal flame, on Wikipedia](https://en.wikipedia.org/wiki/Fractal_flame)
- [flam3, Scott Draves's program, where the sums come from](https://github.com/scottdraves/flam3)

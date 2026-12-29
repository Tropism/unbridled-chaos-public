# Rough the same at every size

A coast seen from space is all bays and headlands. Walk along it and it is all bays and headlands still, only smaller. A made-up surface that is rough in the same way at every size has a name, fractional Brownian motion, and one number, its dimension, says how rough it is.

## One number for roughness

A flat sheet has dimension 2, and a solid block 3. A crumpled sheet is something between: the more crumpled, the more of the block it gets into. The **Dimension** slider is that number for the land here.

- [Show me: smooth hills](show:forgeries/07-smooth-hills), at dimension 2.
- [Show me: the island](show:forgeries/01-the-island), at 2.15.
- [Show me: a rougher land](show:forgeries/06-a-rougher-land), at 2.45.

Coasts can be measured the same way, on a scale where a smooth line is 1 and a filled-in area is 2. The west coast of Britain comes out at about 1.25, and the smoother coast of South Africa at about 1.02.

## Heights and widths do not shrink together

Take a piece of the land a tenth as wide. Its hills are not a tenth as tall: they are taller than that, by an amount that depends on the roughness.

    a piece 1/10 as wide has heights (1/10)^H as tall
    dimension = 3 - H

- H is called the Hurst exponent, after Harold Edwin Hurst, who led studies of the Nile made to work out how large a dam it needed.
- With H at 1 (dimension 2) heights shrink as fast as widths: a small piece, enlarged, is nearly flat, and the surface is smooth.
- With H near 0 (dimension near 3) heights hardly shrink at all: a small piece is as tall as a large one, and the surface is a mass of spikes.

So a small piece, enlarged evenly, does not look like the whole. Enlarge its width ten times and its height by 10^H, and it does: not the same hills, but land of the same kind. A shape that repeats when stretched by different amounts in different directions is called self-affine. This program stretches every landscape to the same proportions, which is why a piece of the map a millionth as wide makes a block of land that looks as natural as the first.

## The mathematics behind it

Brownian motion is the path of something jostled at random, each step forgetting the last. In 1968 Benoit Mandelbrot and Van Ness described a family of such motions with a memory, fractional Brownian motion, in which the steps are not independent and H sets how each leans on the ones before. The graph of one against time is a jagged line of dimension 2 - H; the same thing over a plane instead of a line is a surface of dimension 3 - H.

The land here is an imitation of that, built from a pile of sheets each half as wide as the last ([how the land is made](page:forgeries)). It has the right roughness at every size the picture can show, which is all a picture needs.

## Read more

- [Fractional Brownian motion](https://en.wikipedia.org/wiki/Fractional_Brownian_motion), on Wikipedia.
- [The Hurst exponent](https://en.wikipedia.org/wiki/Hurst_exponent), on Wikipedia.
- [The coastline paradox](https://en.wikipedia.org/wiki/Coastline_paradox), on Wikipedia: why a coast has no one length.
- [A paper that sets out how dimension and H are tied](https://arxiv.org/abs/physics/0109031), and when they need not be, by Tilmann Gneiting and Martin Schlather.

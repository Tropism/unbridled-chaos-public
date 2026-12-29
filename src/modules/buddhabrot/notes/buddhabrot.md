# The Buddhabrot

The Mandelbrot set's rule, drawn another way. Pick a number, follow its run, and if the run flies away, light every place it visited on the way. This is millions of runs: a picture of where they go.

## What it shows

The rule is the [Mandelbrot set](page:mandelbrot)'s. Pick a number c, start at c, and go on by

    next z = z² + c

The Mandelbrot set asks one thing of each run: does it fly away? It colours c by the answer, and by how long the run took.

Here c is not coloured at all. Every place the run visits on its way out is lit a little. Then another c is picked, and another, millions of them, all over the plane. The picture is a count of where the runs have been: the brighter, the more often. Runs that never fly away are left out.

[Show me: the Buddhabrot](show:buddhabrot/01-the-buddhabrot)

## Try it

- **Longest run** is how many goes a run is given to fly away. More lets in the long, looping runs from close to the Mandelbrot set's edge, which draw the finest threads. [Show me: long runs only](show:buddhabrot/05-long-runs-only)
- **Shortest run** leaves out the runs that fly away sooner than this. Most runs are short, and their glow fills the picture. [Show me: every run, short ones too](show:buddhabrot/02-every-run)
- **Colour by**, set to how long the runs are, colours each place by the runs that pass through it. [Show me: short runs blue, long runs amber](show:buddhabrot/03-short-blue-long-amber)
- **Runs shown** swaps to the runs that were left out: [the runs that stay](page:anti-buddhabrot).
- **Turned upright** turns the picture a quarter. Off, it lies the way the Mandelbrot set does. [Show me: lying down](show:buddhabrot/10-lying-down)
- Zoom in. [Show me: the crown](show:buddhabrot/06-the-crown)

## Things to notice

- **The seated figure.** Turned upright the picture looks like a figure sitting with crossed legs, which is where its name comes from.
- **It builds up**, like a long exposure. Each run adds a few specks of light, and it takes hundreds of millions to make a smooth picture.
- **Closer views take longer.** A place in a close view can be lit by runs that began far outside it, so no run can be left out, and fewer of their places land in the picture.
- **With a short longest run the Mandelbrot set shows as a dark shape.** No run that counts starts inside it, and the short runs have not gone far from where they began. [Show me: given only twenty goes](show:buddhabrot/04-twenty-goes)

## How the picture is made

The graphics card keeps about a million runs going at once. At every go each run is moved on by one place and its place is counted into the picture. When a run is over, its point picks a new c at random and tries it: if the run from there is of the kind wanted, it starts on it.

A run is followed until it is 10 away from the middle. Once it is more than 2 away it never comes back, so this changes nothing inside: it lets the last of each run trail off beyond the picture.

## Where it comes from

The technique was discovered by Melinda Green, who described it in a post to the Usenet group sci.fractals in 1993. She first called the pattern Ganesh, after a co-worker saw the god Ganesha in it. The name Buddhabrot was coined later by Lori Gardi, for its likeness to classical pictures of the Buddha.

Green also found a way to colour it: make three pictures with three different longest runs, and use them as red, green and blue, as astronomers do for pictures of nebulas. Those are sometimes called Nebulabrots. Colouring by how long the runs are, as here, is a cousin of that and not the same thing.

## Read more

- [Buddhabrot](https://en.wikipedia.org/wiki/Buddhabrot), on Wikipedia.
- [Mandelbrot set](https://en.wikipedia.org/wiki/Mandelbrot_set), on Wikipedia.

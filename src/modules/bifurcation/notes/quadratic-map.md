# The spine of the Mandelbrot set

The rule behind the Mandelbrot set, kept to ordinary numbers: square, and add c. Its diagram is the logistic map's, back to front. Every fork and every window in it is a place on the line through the middle of the Mandelbrot set.

## The rule

    next x = x x + c

c runs from −2 to a quarter: the stretch of the number line that lies inside the Mandelbrot set.

## The same diagram

This rule and the [logistic map](page:logistic-map) are one rule written two ways. Put

    c = (r / 2) (1 − r / 2)

and a run of one is a run of the other, turned over and rescaled. r = 1 is c = 1/4, r = 3 is c = −3/4, and r = 4 is c = −2. So the diagram is the same one, running from right to left. [Show me: the spine of the Mandelbrot set](show:bifurcation/14-the-spine-of-the-mandelbrot-set)

## Reading the Mandelbrot set off it

Go along the [Mandelbrot set](page:mandelbrot) from right to left, on the line through its middle.

- **From 1/4 to −3/4** is the heart-shaped body: one value.
- **At −3/4** the big disc joins on, and the diagram forks: two values. Each smaller disc further left is another fork.
- **At about −1.401** the discs have piled up without end. To the left is the spike, and chaos.
- **Near −1.75** is the largest of the small copies of the set that sit on the spike. In the diagram it is the window of three.
- **At −2** the spike ends, and so does the diagram.

Every window of order in the diagram is one of the small copies of the set along the spike.

## Read more

- [Mandelbrot set](https://en.wikipedia.org/wiki/Mandelbrot_set), on Wikipedia.
- [Logistic map](https://en.wikipedia.org/wiki/Logistic_map), on Wikipedia.

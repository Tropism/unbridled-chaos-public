# The bifurcation diagram

Take a number, put it through a simple rule, and put the answer through again, for ever. The rule has a dial. Across this picture goes the dial; above each setting are the values the number keeps coming back to once it has settled. One value, then two, then four, and then no pattern at all.

## How to read it

- Pick a place across the picture. That is one setting of the rule's own number (r, for most of the rules here).
- Straight above it are the values the rule ends up giving at that setting, time after time. One line overhead: it settles on one value. Two: it hops between two for ever. A smear: it never repeats, which is chaos.
- A place where one line becomes two is a fork, or bifurcation, and the diagram is named after them.

[Show me: the whole diagram](show:bifurcation/01-the-whole-diagram)

## Try it

- Move the pointer over the picture. The small picture is the [cobweb](page:cobweb) of the setting under it, and its caption says what the rule does there. Press Space to swap the two.
- Tick **Where it settles here** to ring the values of the cycle under the pointer.
- **Colour by**, set to order and chaos, colours every run by whether it settles or not. The number that says which is the [Lyapunov exponent](page:lyapunov-exponent). [Show me: order and chaos](show:bifurcation/02-order-and-chaos)
- **Rule** chooses another rule. The [sine map](page:sine-map) gives the same forks, the [tent map](page:tent-map) none at all, [Mandelbrot's rule](page:quadratic-map) the same diagram back to front, and the [cubic map](page:cubic-map) two diagrams at once.
- Zoom in on the dark stripes in the chaos. Each is a window of order, and in each is the whole diagram again, small. [Show me: a small copy of the whole](show:bifurcation/06-a-small-copy)
- **Widened** pulls the picture out sideways. The small copies are much narrower than they are tall; widened, one fills the picture as the whole does. [Show me: a copy of the copy](show:bifurcation/07-a-copy-of-the-copy)

## Slow to make up its mind

- **Goes before counting** is how long every run is given to settle before its values count. Set it to 1 and the picture shows the runs still on their way in. [Show me: on the way in](show:bifurcation/10-on-the-way-in)
- Close to a fork the runs take longer and longer to settle, and at the fork itself they never quite do. That is why the very point of a fork stays a little blurred however long it is given: the blur is true.

## How the picture is made

Every pixel across the picture has 64 separate runs of the rule, each started from a different value and each at a slightly different setting within the pixel. They are all moved on a go at a time on the graphics card, in double precision (or by the processor, on a PC whose graphics cannot do that), and every go each run brightens the pixel its value is in. The picture is the count: brighter, the more often a value comes up.

That is why it can be looked into so deeply. A view hundreds of millions of times closer has runs of its own, at settings that close together.

## Where it comes from

The rule the diagram opens on is the [logistic map](page:logistic-map), which the biologist Robert May made famous in 1976 as a warning that very simple rules can behave in very complicated ways. The numbers hidden in its forks were found by Mitchell Feigenbaum: see [Feigenbaum's number](page:feigenbaum).

The original program's strange attractors part showed "the Logistic Map" among its pictures. This one adds four more rules, the cobwebs and the deep views.

## Read more

- [Bifurcation diagram](https://en.wikipedia.org/wiki/Bifurcation_diagram), on Wikipedia.
- [Period-doubling bifurcation](https://en.wikipedia.org/wiki/Period-doubling_bifurcation), on Wikipedia.
- [The original program](https://github.com/rudyrucker/chaos), with its manual.

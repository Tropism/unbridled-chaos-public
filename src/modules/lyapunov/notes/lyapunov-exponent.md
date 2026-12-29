# The Lyapunov exponent

One number that says whether a rule is orderly or chaotic. Start two runs a hair apart. If the gap between them shrinks, the exponent is below 0, and the rule is settling down. If the gap grows, it is above 0: chaos.

## What it measures

Every go of a rule stretches a small difference or shrinks it. For the logistic map, a go at x multiplies a small difference by r (1 − 2x). Take the logarithm of the size of that, for each go of a long run, and average:

    exponent = average of log | r (1 − 2x) |

- **Below 0**: differences shrink, on average. Two runs that start close end up together, on the same cycle: the small difference between them is forgotten.
- **Above 0**: differences grow, on average. Two runs that start close are soon nowhere near each other. That is the [butterfly effect](page:butterfly-effect), with a number put on it.
- **At 0**: the border. A fork in the [bifurcation diagram](page:bifurcation) is a place where the exponent comes up to 0 and goes down again.

The size matters too. An exponent of −0.69 means the gap halves at every go; +0.69 means it doubles.

## Where it is used here

- [Lyapunov fractals](page:lyapunov) are maps of this one number. [Show me: Lyapunov fractals](show:lyapunov)
- The bifurcation diagram can be coloured by it. [Show me: order and chaos](show:bifurcation/02-order-and-chaos)
- A [cobweb](page:cobweb)'s panel gives it for the run on show.

## Where it comes from

It is named after Aleksandr Lyapunov (1857 to 1918), a Russian mathematician. His doctoral thesis of 1892, "The general problem of the stability of motion", founded the study of when a moving system keeps to its course and when a small push sends it somewhere else.

## Read more

- [Lyapunov exponent](https://en.wikipedia.org/wiki/Lyapunov_exponent), on Wikipedia.
- [Aleksandr Lyapunov](https://en.wikipedia.org/wiki/Aleksandr_Lyapunov), on Wikipedia.

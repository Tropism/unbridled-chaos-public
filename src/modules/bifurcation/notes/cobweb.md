# Cobwebs

A cobweb is a drawing of one run of a rule, go by go. It shows at a glance why a setting settles on one value, or hops between a few, or never settles at all.

## How to read it

Across is x; up is the next x. Two lines are always there.

- **The curve** is the rule: above each x, the value the rule gives next.
- **The straight line** is where the next x is the same as x.

The run is drawn between them. From the starting value, go straight up or down to the curve: that is one go of the rule. Then go across to the straight line: the answer becomes the next question. Then up or down to the curve again, and so on. The later goes are drawn brighter.

## What the shapes mean

- **A spiral or a staircase closing in** on the place where the curve crosses the line: the run settles on one value. [Show me: settling](show:bifurcation/17-cobweb-settling)
- **A box gone round for ever**: a cycle. One box is a cycle of two; a box within a box is a cycle of four. [Show me: a cycle of four](show:bifurcation/18-cobweb-a-cycle-of-four)
- **A tangle that fills a square**: chaos. [Show me: chaos](show:bifurcation/19-cobweb-chaos)
- **Long stretches of near order, broken by bursts**: a setting just short of a window of order. [Show me: almost a cycle of three](show:bifurcation/20-cobweb-almost-three)

Whether a run settles on a crossing place goes by how steep the curve is there. Less steep than the straight line, and each go lands closer: it settles. Steeper, and each go lands further off. A fork in the [bifurcation diagram](page:bifurcation) is the setting at which the curve at the crossing has just become too steep.

## Try it

- Slide the rule's number and watch the web change its mind.
- **Goes left out** hides the way in: with a few hundred left out, only what the run settles to is drawn.
- **Starts from** moves the start. For most settings the end is the same whatever the start.
- The small picture is the diagram, with this setting ringed. Press Space to go back to it.
- The tent map's web is all straight lines. [Show me: the tent](show:bifurcation/21-cobweb-the-tent)

## Read more

- [Cobweb plot](https://en.wikipedia.org/wiki/Cobweb_plot), on Wikipedia.

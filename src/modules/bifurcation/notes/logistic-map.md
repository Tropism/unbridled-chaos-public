# The logistic map

The best known rule of all: the next value is r times x times (1 − x). It began as a model of a population of animals from one year to the next. Turn r up from 2.5 to 4 and it goes from perfect steadiness to chaos by forking, again and again.

## The rule

    next x = r x (1 − x)

Think of x as how full the land is, from 0 (no animals) to 1 (as many as it could ever feed). The r x part is breeding: the more animals, the more young. The (1 − x) part is hunger: the fuller the land, the fewer survive. r is how fast they breed.

## What r does

- **Below 1** the population dies away to nothing.
- **From 1 to 3** it settles on one value, 1 − 1/r, whatever it started from.
- **At 3** that value stops holding. The population hops between two values, a good year and a bad year, for ever.
- **At about 3.449** (1 + √6) each of the two splits, and it takes four years to come round. Then eight, sixteen, and so on, each fork coming sooner than the last. [Show me: the forks](show:bifurcation/03-the-forks)
- **At about 3.56995** the forks have piled up without end, and beyond is chaos: the population never repeats. [Show me: forks within forks](show:bifurcation/04-forks-within-forks)
- **In the chaos there are windows** where order comes back. The widest opens at about 3.828 (1 + √8), with a cycle of three. [Show me: the window of three](show:bifurcation/05-the-window-of-three)
- **There are windows without end**, narrower and narrower, for cycles of every length. [Show me: a window of five](show:bifurcation/08-a-window-of-five)
- **At 4** the values fill the whole range from 0 to 1. Beyond 4 they fly away.

How fast the forks pile up is a number that turns out to belong to far more than this rule: see [Feigenbaum's number](page:feigenbaum).

## Period three

In 1975 Tien-Yien Li and James Yorke published a paper called "Period Three Implies Chaos". A rule of this kind that has a cycle of three has cycles of every other length as well. Oleksandr Sharkovsky had proved as much, and more, in 1964.

Yet the window of three shows only three lines. The other cycles are all there, but none of them holds: a run that is the least bit off one drifts away from it. The diagram shows only what runs settle to.

## Left of zero

The rule can be followed for r from −2 to 4. Below −1 there is a second set of forks, running the other way. [Show me: left of zero](show:bifurcation/09-left-of-zero)

## Where it comes from

The biologist Robert May (1936 to 2020) wrote about the rule in the journal Nature in 1976, under the title "Simple mathematical models with very complicated dynamics". The title is the point: a population that jumps about wildly from year to year may be following a rule as simple as this one.

See also [the bifurcation diagram](page:bifurcation), which says how to read the picture, and the [cobweb](page:cobweb), which shows why a setting settles or does not.

## Read more

- [Logistic map](https://en.wikipedia.org/wiki/Logistic_map), on Wikipedia.
- [Sharkovskii's theorem](https://en.wikipedia.org/wiki/Sharkovskii%27s_theorem), on Wikipedia.

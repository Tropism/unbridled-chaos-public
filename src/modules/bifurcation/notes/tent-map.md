# The tent map

A hump with a corner in place of a curve: two straight slopes meeting in a point. That one change does away with the forks altogether. As soon as r passes 1 the tent map is chaotic, and it never settles into a cycle again.

## The rule

    next x = r x          where x is below a half
    next x = r (1 − x)    where x is above

x runs from 0 to 1 and r from 0 to 2.

## What to look for

- **Below r = 1** every run dies away to nothing.
- **Above 1 there is chaos at once**, with no forks on the way. The slope is r everywhere, up or down, so two runs that start close together are r times further apart after every go. Nothing can settle. [Show me: the tent map](show:bifurcation/12-the-tent-map)
- **Bands that merge.** Just above 1 the values keep to narrow bands and hop between them in turn. As r grows the bands join in pairs: eight into four, four into two, and the last two into one at r = √2. It is the forking of the other rules run backwards, in chaos. [Show me: bands that merge](show:bifurcation/13-bands-that-merge)
- **At r = 2** the tent map and the [logistic map](page:logistic-map) at r = 4 are the same rule in different clothes: stretch the scale from 0 to 1 unevenly, in the right way, and one turns into the other.
- **The cobweb's r stops just short of 2.** At 2 exactly a computer's run dies away to nothing within a few dozen goes. Doubling a number written in binary only moves its digits along, so every go throws one digit away, and a computer's number has only so many. The fault is the arithmetic's: the rule itself is as chaotic there as anywhere.

Colour the picture by order and chaos and it is all one colour above 1, growing steadily: the tent map's measure of chaos is simply the logarithm of r.

## Read more

- [Tent map](https://en.wikipedia.org/wiki/Tent_map), on Wikipedia.
- [Lyapunov exponent](https://en.wikipedia.org/wiki/Lyapunov_exponent), on Wikipedia.

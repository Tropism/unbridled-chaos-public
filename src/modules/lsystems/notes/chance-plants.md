# Grown by chance

The other plants come out the same every time: the same word, the same picture, to the last twig. Real plants of one kind are alike but never the same. Here a letter has three rules, and chance picks which one is used, afresh for every letter of every generation.

## The word

    start    F
    rules    F → F[+F]F[-F]F
             F → F[+F]F
             F → F[-F]F
    angle    25.7 degrees

The first rule puts a shoot on each side of the stem; the second only on the left; the third only on the right. Each is as likely as the others.

- [Show me: a plant grown by chance](show:lsystems/14-grown-by-chance)
- [Show me: the same rules, grown again](show:lsystems/15-grown-again)
- **Grow another** throws the dice again. No two are alike, and all of them are plainly the same kind of plant.

## What stays the same

**Generations** carries the same plant on, or takes it back: the throws already made are kept, and only the new generation is thrown for. A plant, once grown, can be kept too. A bookmark brings back the very same one, because the dice are not really thrown: the numbers come from a sum that only looks like chance, and the bookmark keeps where the sum started.

A system whose rules are picked by chance is called a stochastic L-system. With it a few lines of rules can fill a field with plants and no two of them the same.

See also [plants](page:branching), and [plants and curves](page:lsystems) for how the word and the turtle work.

## On the web

- [L-system, on Wikipedia, which describes stochastic systems](https://en.wikipedia.org/wiki/L-system)

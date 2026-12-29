# Sandpiles

Grains of sand on a table of squares. A square that holds four grains topples, and gives one to each square beside it, which may topple in turn. Pour sand on with the mouse and watch the avalanches leave a carpet behind.

## Try it

- [Show me: a heap](show:sandpiles/01-a-heap). Fifty thousand grains start on one square. Press **Start again** to watch them topple outwards until every square holds three or fewer.
- **Click on the picture** to pour more sand, and drag to pour a line of it. Drag with the right button to sweep sand away. [Show me: an empty table](show:sandpiles/04-an-empty-table). Pour a heap, then another a little way off, and watch the two carpets meet.
- [Show me: on the brink](show:sandpiles/05-on-the-brink). Every square already holds three grains, one short of toppling, and a touch pours a single grain. Click once.
- **Grains a touch** is how much each click pours. **Sand everywhere** is how many grains every square has to begin with.
- **One round** topples every square that can, so that you can follow an avalanche a step at a time.

## The rule

A square with fewer than four grains does nothing. A square with four or more gives away four: one to the square on each side of it. If that brings a neighbour up to four, the neighbour topples in the next round, and so on. A grain given past the table's edge is lost.

That is all. Here every square that can topple does so at once, round after round, until the table is at rest. A square piled high gives away all the fours it has in one round, not one four at a time: by the next section that changes nothing but how soon the table comes to rest.

## The order does not matter

You could topple the squares one at a time instead, in any order you like, and the table would come to rest looking exactly the same. Deepak Dhar showed this in 1990. It is why the model is called the abelian sandpile, after the word mathematicians use for operations whose order makes no difference.

It also means that two heaps poured one after the other leave the same carpet as the same two heaps poured together.

## The carpet

A big heap on an empty table comes to rest as a pattern with patterns inside it: bands and triangles of squares holding two and three grains, in an arrangement that has the same look at every size. The more grains, the bigger the carpet and the finer its detail.

## Where it comes from

The model was introduced by Per Bak, Chao Tang and Kurt Wiesenfeld in 1987, as the first example of what they called self-organized criticality: a system that brings itself, with nobody tuning it, to the state where one more grain may do nothing or may set off an avalanche of any size.

## On the web

- [Abelian sandpile model, on Wikipedia](https://en.wikipedia.org/wiki/Abelian_sandpile_model)
- [Self-organized criticality, on Wikipedia](https://en.wikipedia.org/wiki/Self-organized_criticality)

# Magnets and pendulum

A pendulum hangs over a few magnets. Let go, it swings about and comes to rest over one of them. The picture is a map of the table: each place has the colour of the magnet a bob let go from there ends over, and is darker the longer the bob takes to be caught.

## Try it

- **Take hold of a magnet and drag it.** The small discs on the picture are the magnets. The picture is drawn again as you go, roughly while the magnet is moving and sharply when you let go, so you can watch one magnet's land swallow another's. [Show me: four, put by hand](show:magnets/14-four-put-by-hand).
- **Click a magnet** to turn it over, so that it pushes the bob away. It is then marked with a bar, and nothing can come to rest over it. Click it again to turn it back. [Show me: two that push](show:magnets/17-two-that-push).
- **Right-click a magnet** to take it off the table, and press **Add a magnet** for another: there can be up to eight. [Show me: eight magnets](show:magnets/18-eight-magnets). **Back in a ring** stands them in a ring again, with the settings that say how many.
- Bring two magnets close together and they come to act as one: the hollow each makes in the land joins the other's, and a bob rests between them. The line under the settings says how many places there are to rest.
- **Path of the bob** (or the O key) draws the whole path of a bob let go under the pointer, to where it stops. The ring is the start. Move the pointer slowly across an edge between two colours and watch the path change its mind.
- With the path showing, click the picture to hold the point where it is. **Let it go** then swings one bob from there in its own time.
- [Show me: tongues within tongues](show:magnets/03-tongues-within-tongues). Closer in, each tongue of colour has thinner ones beside it.
- **Let pendulums go yourself.** Set **Show** to Pendulums, or go to [pendulums: click to let one go](show:magnets/20-pendulums). Every click on the table lets a bob go from there, and up to a dozen swing at once, each drawing its path behind it. **Let twelve go** lets a dozen go at once, scattered over the table.
- [Show me: twelve from one spot](show:magnets/21-twelve-from-one-spot). Here every click lets twelve bobs go from almost the same spot. Click well inside a colour and they stay together all the way. Click out among the stripes and they swing as one for a while, then part company and end over different magnets. **Let go together** sets how many a click lets go.

## Pendulums by hand

In the Pendulums view the map is kept back, and the bobs are what you watch. A bob is pale while it is loose. At the moment a magnet's hollow has it for good, the bob and its whole path take that magnet's colour: from then on it only circles in. When it has stopped, the path fades and a dot is left where the bob was let go, in the colour of the magnet that got it.

The dots are the map, made one bob at a time. Let a few go close together near a magnet and their dots agree. Let a few go close together out among the stripes and they scatter between the magnets, each after a quite different journey: that is the map's fine mixing, seen as it happens. With **Map behind** at 0 the table is dark, and the dots are all you have of the map; at 1 the map is there in full, and you can see each dot sitting on its own colour.

With **Let go together** above 1, a click lets that many go from a spot a few pixels across, and the panel says how far apart they were let go, how far apart they are now, and in how many places they came to rest. Starts too close to tell apart can end over different magnets: that is what it means for the end to depend sensitively on the start, and here you watch it happen.

The bobs feel the table as it is at each moment. Drag a magnet while they swing and they change course. The dots are then taken away, since they told of the table as it was, and a bob that was in the air when the table changed leaves none.

Nothing here is in a saved picture or a film, which are of the map.

## What the picture shows

Close to a magnet the colour is plain: a bob let go there has too little energy to get away. Further out it starts with more, and swings past the magnets several times before friction has slowed it enough for one to keep it. Which one turns on the detail of every pass, and so the colours come in tongues and stripes, some very thin.

The shade is how long the bob stays loose. It counts as caught when it has too little energy left to get out of the hollow it is in, which is some time before it stops moving.

Each patch of one colour is a basin: see [basins of attraction](page:basins).

## The sums

Seen from above the bob is a point at (x, y), pulled three ways:

    x'' = - g x - f x' + the sum, over the magnets, of p (mx - x) / d^3
    d^2 = (mx - x)^2 + (my - y)^2 + h^2

and the same for y.

- **Gravity** (g) pulls it back towards the middle, where it would hang straight down: in proportion to how far out it is, which is nearly true of a pendulum that is long beside the size of its swings.
- **Each magnet** at (mx, my) pulls with strength p (**Pull**), falling off as the square of the distance d. The bob swings at a height h (**Height**) above the table, so d is never nothing.
- **Friction** (f) pulls against its motion, in proportion to its speed.

Lengths are measured against the ring the magnets stand on, whose radius is 1.

## What to try

- **Friction.** With a lot, the bob hardly swings at all before it is caught, and the map is a few plain patches: [Show me: treacle](show:magnets/12-treacle). With little, it wanders for a long time and the colours are mixed finer than the picture can show until you go close: [Show me: little friction](show:magnets/09-little-friction).
- **Height.** Low over the table each magnet's hold is tight. High up, the magnets' pulls merge: with three magnets and nothing in the middle, the top of the slider leaves only one place to end.
- **Pull.** Weak magnets leave room for gravity: a bob can come to rest in the middle, over no magnet, and the map has a colour for that too. [Show me: weak magnets](show:magnets/10-weak-magnets)
- **In the middle.** A magnet there that pushes keeps bobs out of the middle: [Show me: a magnet that pushes](show:magnets/06-a-magnet-that-pushes). One that pulls is another place to end: [Show me: a fourth in the middle](show:magnets/07-a-fourth-in-the-middle).
- **Magnets.** [Show me: six magnets](show:magnets/05-six-magnets)

## Where it comes from

A pendulum and magnets was one of the six parts of the program this one is made in the spirit of (see [about this program](page:about)). Rudy Rucker, one of its authors, describes that part as showing chaotic physical motion and fractal basins of attraction.

The sums here are the usual ones for this toy. They are the ones Adilson Motter, Márton Gruiz, György Károlyi and Tamás Tél used in 2013 to study how its chaos differs from the lasting kind: see [basins of attraction](page:basins).

## On the web

- [The magnetic pendulum, at beltoforion.de: the sums and how to draw the map](https://beltoforion.de/en/magnetic_pendulum/)
- [Doubly Transient Chaos, by Motter, Gruiz, Károlyi and Tél, on arXiv](https://arxiv.org/abs/1310.4209)
- [The original program's source, kept by Rudy Rucker](https://github.com/rudyrucker/chaos)
- [Pendulum (mechanics), on Wikipedia](https://en.wikipedia.org/wiki/Pendulum_%28mechanics%29)

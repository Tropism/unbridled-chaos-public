# Reaction and diffusion

Two chemicals spread through a dish and react where they meet, and between them they make spots, stripes and mazes out of almost nothing. Paint with the mouse and the pattern takes up what you painted.

## Try it

- **Drag on the picture** to paint, and drag with the right button to rub out. The pattern grows from what you paint and closes over what you rub out.
- **Pattern** picks a recipe. The world carries on from where it is, so you can watch one pattern turn into another. [Show me: spots that divide](show:reaction/01-spots-that-divide) [Show me: a maze](show:reaction/03-a-maze)
- [Show me: a dish to paint](show:reaction/10-a-dish-to-paint). This one starts empty. A dot you paint opens into a ring, and a line grows into coral that goes on until it has filled the dish.
- [Show me: threads to draw](show:reaction/05-threads-to-draw). Empty too, with a recipe that keeps what you draw: a line stays a line, and slowly lengthens from its ends. A small dot is too little to last.
- **Feed** and **Kill** are the recipe itself. Move either a little and the pattern changes; move it far and the pattern dies out or floods the world.
- **Relief** lights the pattern from one side. At 0 it is flat colour.

## What is going on

There are two chemicals, U and V. U is everywhere to begin with. Two reactions go on:

    U + 2V → 3V
    V → P

The first says V makes more of itself out of U, and the more V there is the faster it goes. The second says V turns steadily into something inert and is lost. Meanwhile fresh U is fed in everywhere. **Feed** is how fast U is fed in, and everything in the dish is washed out at the same rate; **Kill** is how much faster than that V is lost.

Both chemicals also spread into the cells next door, and here U spreads twice as fast as V. That difference is what makes patterns. A patch of V uses up the U around it, and because U moves faster than V does, the shortage reaches further out than the patch itself. Nothing can grow in that ring of shortage, so each patch keeps its distance from the next, and the distance is what you see as the spacing of the spots or the width of the stripes.

The picture shows how much V there is.

## Where it comes from

Alan Turing proposed in 1952, in a paper called "The Chemical Basis of Morphogenesis", that chemicals which react and spread at different rates could make stripes and spots arise by themselves from a state that is the same everywhere. Patterns of that kind are now called Turing patterns, and are thought to lie behind some of the markings on animals' skins. (In the model here an empty dish stays empty, whatever the recipe: a pattern has to grow from something, which is what the seeds and your brush are for.)

These two reactions were studied by P. Gray and S. K. Scott in 1984, in a stirred tank, where there is no pattern to see. What they do when they are left to spread across a dish is the model shown here, known as the Gray-Scott model. In 1994 spots that divide, like the ones here, were seen in a real chemical reaction.

## On the web

- [Reaction–diffusion system, on Wikipedia](https://en.wikipedia.org/wiki/Reaction%E2%80%93diffusion_system)
- [Turing pattern, on Wikipedia](https://en.wikipedia.org/wiki/Turing_pattern)
- [The Chemical Basis of Morphogenesis, on Wikipedia](https://en.wikipedia.org/wiki/The_Chemical_Basis_of_Morphogenesis)

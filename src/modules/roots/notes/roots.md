# Newton's method, with roots to move

An equation's answers are discs on the picture, yours to drag. Newton's method starts from a guess and homes in on one of the answers, and each point is coloured by the answer reached from there. Move an answer and the borders between the colours writhe.

## Try it

- **Drag a root.** The picture is drawn again as you go. Pull one root through the gap between two others, or bring two close together.
- **Add a root** puts in another (there can be up to eight), and a **right-click** on a root takes it away (down to two). [Show me: two roots](show:roots/02-two-roots). With two plain roots the border is a straight line half way between them. With three it is already endless.
- **Path of the guesses** (or the O key) draws the guesses made from the point under the pointer. Near a root they go straight in. From a border they are thrown about the plane before they settle.
- **Click a root** to make it a double root: an answer twice over, marked with a bar. [Show me: a double root](show:roots/05-a-double-root)
- **Stride** is how much of each step is taken. [Show me: a long stride](show:roots/06-a-long-stride)
- [Show me: guesses that never arrive](show:roots/04-never-arriving)

## The rule

The equation is

    (z − r₁)(z − r₂) … (z − rₙ) = 0

where r₁ to rₙ are the roots: the discs. Call its left side p(z), and call how steeply p is changing at z its slope, p′(z). From a guess z, Newton's method goes to

    z − p(z) / p′(z)

That is where p would come to nought if it went on changing as steeply as it does at z. It does not, quite, so the new place is only a better guess, and the method goes again from there.

For an equation written as a product like this one, p′(z) / p(z) is simply 1 / (z − r) added up over the roots. So the program needs no powers of z, and the roots can be anywhere.

## What the picture shows

Each colour is all the guesses that end at one root. Within a colour, the shading is how many goes it took to get there.

Close to a root everything goes to it. The borders are where the method cannot choose, and they are stranger than they look: every point of a border has every colour as near to it as you like. With three roots or more no plain line can do that, and the border is not one. Zoom in on it anywhere and all the colours are there, in strings of beads that never end. [Show me: beads on a border](show:roots/09-beads-on-a-border)

## Guesses that never arrive

Not every guess reaches a root. On the borders none does. And for some equations whole patches of the plane never do, because the guesses there fall into going round and round. The best known is

    z³ − 2z + 2 = 0

where a guess of 0 goes to 1, and 1 goes back to 0, for ever, and guesses near either are drawn into the same round. Those patches are left dark. [Show me](show:roots/04-never-arriving), then tick Path of the guesses and put the pointer in a dark patch.

## Double roots, and the stride

At a plain root the method closes in faster and faster: each go leaves roughly the square of the distance there was. At a double root it only creeps, each go halving the distance and no better. That is why a double root's colour is shaded so much more deeply than the others.

The cure is to take the step twice over. [Show me: twice the step](show:roots/10-twice-the-step). With Stride at 2 the double root is reached fast again. The plain roots are the ones crept up on now, too slowly to arrive in the goes that are tried: a guess that was short of one is thrown very nearly as far past it.

Near a plain root, a stride under 1 makes the guesses creep in without overshooting, and one over 1 makes them overshoot and swing back. The roots are the same and the borders are not.

## Where it comes from

Isaac Newton wrote the method down in 1669, and Joseph Raphson published a simpler description of it in 1690. Arthur Cayley, in 1879, was the first to notice how hard it is to say which guess goes to which root. See [Newton fractals](page:newton) for the same picture with the roots fixed in a ring.

## On the web

- [Newton fractal, on Wikipedia](https://en.wikipedia.org/wiki/Newton_fractal)
- [Newton's method, on Wikipedia](https://en.wikipedia.org/wiki/Newton%27s_method)

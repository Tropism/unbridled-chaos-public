# Unbridled Chaos

A free Windows program for playing with fractals and chaos, in the spirit of *James Gleick's
CHAOS: The Software*, which Autodesk published at the start of the 1990s.

There are twenty kinds of picture in it, and most of them you can get your hands on. Fly into the
Mandelbrot set, or the Julia set of any point, to a zoom of about 10²⁹⁷, and around the Mandelbulb
and the strange attractors in three dimensions. Drag the magnets under a pendulum, the roots of an
equation or the branches of a tree, and watch the whole picture change to suit. Let double
pendulums go side by side, paint with chemicals, pour sand, plant frost, draw in the Game of Life,
and make up a chaos game or a fractal flame of your own. Every picture has a short note on screen
and longer pages behind it. Save what you find as a wallpaper, a poster, a video or a bookmark, or
sit back and let the program wander by itself.

![Eight of its pictures: spirals in the Mandelbrot set, the Lorenz attractor, a fractal flame, the Mandelbulb, Barnsley's fern, two more flames and a map of magnets](docs/pictures/hero.png)

> **This is a beta.** It has been tried on one PC. If it misbehaves on yours, please
> [tell me](#if-something-goes-wrong).

## Get it

1. Go to the [releases page](https://github.com/Tropism/unbridled-chaos-public/releases) and, under
   the newest one, download `UnbridledChaos-Beta-0.zip`. (Not "Source code": that is for
   building the program yourself.)
2. Right-click the zip, choose **Extract All**, and click **Extract**.
3. In the folder that opens, double-click **UnbridledChaos.exe**. (Windows may show its name
   as just "UnbridledChaos", with a picture of an orange and black swirl.)

![The program's window: the picture, with panels over it](docs/pictures/window.png)

There is nothing to install. The program changes nothing on your PC apart from what you
choose to save (pictures, videos, bookmarks) and a small log file it keeps beside itself.

**Windows will probably warn you** the first time ("Windows protected your PC"). That is what it
says about any program that has not paid for a certificate. Click **More info**, then **Run
anyway**. If you would sooner not take my word for it, the whole source is here, and you can
[build the program yourself](BUILDING.md): the guide assumes you have never done that before.

## What you need

- Windows 10 or 11, 64-bit.
- A mouse.

That is all. The program draws with DirectX 11, which comes with Windows, and whatever your
PC's graphics cannot do, its processor does instead. The program tells you when that is
happening. Everything still works, and the pictures are the same; they take longer to come.

## Recommended specs

- A graphics adapter that supports DirectX 11: either an iGPU or a discrete video card.
  Intel's built-in graphics from 2012 on have it, AMD's cards from 2009 on and NVIDIA's from
  2010 on. If your PC has both kinds, the program uses the faster one.
- A mouse with a wheel. (Without one, the + and - keys zoom in and out, and so does holding
  both mouse buttons down and dragging up or down.)

### The same picture on every PC?

Almost. Different makes of graphics and processor round off their sums in slightly different ways, and
chaos is exactly the business of small differences growing large. So the very finest details
can differ from one PC to the next: a pixel here and there along a ragged edge, or the grain
of a picture built up from millions of random points.

You will not see it by looking. Drawn on an NVIDIA graphics card and on AMD integrated graphics, the program's hundred or so
test pictures came out the same to within one shade in 255 on average, and side by side they
cannot be told apart. The shapes, the colours and the places are the same everywhere.

## What is in it

Twenty things to explore, chosen from the list at the top of the left panel:

| | |
|---|---|
| **The Mandelbrot family** | The Mandelbrot set and its relatives, with the Julia set of any point. Zoom in by a factor of about 10²⁹⁷. |
| **Strange attractors** | Lorenz, Rössler and others, as glowing trails to turn round and look into. |
| **Attractor pictures** | One point moved millions of times, building up like a long exposure. |
| **The chaos game** | Dice and corners make Sierpinski's triangle, ferns and dragons. Make a game of your own. |
| **Magnets and pendulum** | A map of which magnet catches the pendulum. Drag the magnets; let pendulums go. |
| **Fractal forgeries** | Made-up landscapes, maps, planets and clouds. |
| **Toy universes** | The Game of Life and its cousins, to draw on. |
| **Bifurcation diagram** | Order doubling its way into chaos. |
| **Lyapunov fractals** | Where a population settles and where it never does. |
| **The Buddhabrot** | The Mandelbrot set's ghost. |
| **Plants and curves** | Shapes grown from rewriting rules. |
| **Fractal flames** | Shaped by hand, or made up for you. |
| **The Mandelbulb** | A fractal you can fly around, in three dimensions. |
| **Newton's roots** | Drag the roots of an equation and watch the map change. |
| **Reaction and diffusion** | Two chemicals making spots, stripes and coral. Paint with them. |
| **Sandpiles** | Pour sand and watch it topple into patterns. |
| **Mirror circles** | Reflections of reflections. |
| **Frost** | Crystals growing from drifting specks. |
| **A tree to bend** | Bend one branch and every branch follows. |
| **The double pendulum** | The smallest machine that cannot be predicted. |

Every one has a short note on screen and a longer page behind it (press **Shift+N**), with
"Show me" links that take you to the place being talked about.

## Getting around

| Do this | To |
|---|---|
| Roll the mouse wheel | Zoom in and out, at the pointer |
| + and - | Zoom in and out, if your mouse has no wheel |
| Hold both mouse buttons and drag up or down | The same, at the place you began |
| Drag | Move the picture (or turn it, for things in space) |
| Click a place on the right | Go there |
| Backspace | Go back to the last view |
| Home | Start this picture again |
| P | Try the next set of colours |
| W | Sit back: the program wanders by itself |
| Ctrl+S | Save what you see as a wallpaper |
| Tab | Hide the panels |
| F11 | Fullscreen |
| F1 | Every key there is |

## Saving what you find

- **Wallpaper** (Ctrl+S): the picture at the size of your screen.
- **Poster** (Ctrl+Shift+S): any size up to 100,000 pixels a side, for printing.
- **Video** (V): a journey from the opening view to where you are.
- **Bookmark** (B): keep a place to come back to.

Pictures go to `Pictures\Unbridled Chaos`, videos to `Videos\Unbridled Chaos`, and bookmarks to
`Documents\Unbridled Chaos`.

## If something goes wrong

Please [open an issue](https://github.com/Tropism/unbridled-chaos-public/issues/new/choose) and say what
you did and what happened. Two things make a report far more useful:

- the file **UnbridledChaos.log**, which sits beside the program ("Show the log file", next
  to "Report a problem" on the F1 card, finds it). The program begins it afresh each time it
  starts and keeps the one before as **UnbridledChaos.previous.log**: if the trouble
  happened the time before, send that one too;
- the name of your PC's graphics (the log's first lines say it).

Ideas and questions are welcome in the same place. Opening an issue needs a GitHub account,
which is free.

**Pull requests are not being taken yet.** While this is a beta, a fix or an improvement is
best described in an issue; if it comes with code, paste or attach it there.

## Build it yourself

[BUILDING.md](BUILDING.md) goes through it one step at a time, starting from a PC with nothing
installed. It takes about half an hour, most of it waiting for a download.

## Licence and thanks

Copyright (C) 2026 Tropism.

Unbridled Chaos is free software: you can redistribute it and/or modify it under the terms of
version 3 of the GNU General Public License, as published by the Free Software Foundation
(that version only). It is
distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the
implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See
[LICENSE](LICENSE) for the whole of it.

It uses [Dear ImGui](https://github.com/ocornut/imgui) for its panels and
[doctest](https://github.com/doctest/doctest) for its tests, both under the MIT licence, and
its fractal flames follow the sums of Scott Draves's
[flam3](https://github.com/scottdraves/flam3). [THIRD-PARTY-NOTICES.md](THIRD-PARTY-NOTICES.md)
has the details.

It owes its idea to *James Gleick's CHAOS: The Software*, written at Autodesk by Josh Gordon,
Rudy Rucker and John Walker around 1990. None of that program's code or pictures is used here.

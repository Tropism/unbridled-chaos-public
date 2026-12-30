The first beta of Unbridled Chaos: a free Windows program for playing with fractals and chaos. There are twenty kinds of picture in it, and most of them you can get your hands on. Fly into the Mandelbrot set, or the Julia set of any point, to a zoom of about 10²⁹⁷, and around the Mandelbulb and the strange attractors in three dimensions. Drag the magnets under a pendulum, the roots of an equation or the branches of a tree, and watch the whole picture change to suit. Let double pendulums go side by side, paint with chemicals, pour sand, plant frost, draw in the Game of Life, and make up a chaos game or a fractal flame of your own. Every picture has a short note on screen and longer pages behind it. Save what you find as a wallpaper, a poster, a video or a bookmark, or sit back and let the program wander by itself.

![The program's window, showing the Julia set that its icon is drawn from](https://github.com/Tropism/unbridled-chaos-public/raw/main/docs/pictures/whirlpools.png)

## Get it

1. Below, under **Assets**, download **UnbridledChaos-Beta-0.zip**. (Not "Source code": that is for building the program yourself.)
2. Right-click the zip, choose **Extract All**, and click **Extract**.
3. In the folder that opens, double-click **UnbridledChaos.exe**.

There is nothing to install. To remove the program, delete its folder.

**Windows will probably warn you** the first time ("Windows protected your PC"). It says that about any program whose maker has not paid for a certificate. Click **More info**, then **Run anyway**.

## What you need

- Windows 10 or 11, 64-bit.
- A mouse.

A graphics adapter that supports DirectX 11 (either an iGPU or a discrete video card) makes it far faster, and a mouse wheel makes zooming easier. It runs without either: whatever your PC's graphics cannot do, its processor does instead, and the program tells you when that is happening.

## What is in it

Twenty things to explore:

- the Mandelbrot family, with the Julia set of any point, to a zoom of about 10²⁹⁷
- strange attractors, as glowing trails to turn round and look into
- attractor pictures, built up from one point moved millions of times
- the chaos game
- magnets and a pendulum
- fractal forgeries: landscapes, maps, planets and clouds
- toy universes: the Game of Life and its cousins
- the bifurcation diagram
- Lyapunov fractals
- the Buddhabrot
- plants and curves grown from rewriting rules
- fractal flames
- the Mandelbulb
- Newton's roots
- reaction and diffusion
- sandpiles
- mirror circles
- frost
- a tree to bend
- the double pendulum

Each has a short note on screen and longer pages behind it (**Shift+N**). **F1** shows every key. What you find can be saved as a wallpaper (**Ctrl+S**), a poster of any size (**Ctrl+Shift+S**), a video (**V**) or a bookmark (**B**).

## This is a beta

- It has been tried on one PC, running Windows 11, on an NVIDIA graphics card and on AMD integrated graphics. It has not been tried on Windows 10 or on Intel graphics. Reports from other PCs are very welcome.
- Without a graphics adapter everything works, but the heavier kinds (the Buddhabrot, the sandpiles, frost, reaction and diffusion, the bifurcation diagram) can take a minute or more to draw a picture.
- The zip below was built from this repository's source by GitHub's own machines, not on anybody's PC.

## If something goes wrong

In the program, press **F1** and click **Report a problem**, or [open an issue](https://github.com/Tropism/unbridled-chaos-public/issues/new/choose). Say what you did and what happened, and attach the file **UnbridledChaos.log**, which sits beside the program. Opening an issue needs a GitHub account, which is free.

## The small print

Unbridled Chaos is free software under the GNU General Public License, version 3. The source is in this repository, and [BUILDING.md](https://github.com/Tropism/unbridled-chaos-public/blob/main/BUILDING.md) goes through building it yourself, one step at a time.

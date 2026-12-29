# Other people's work in Unbridled Chaos

Unbridled Chaos is free software under the GNU General Public License, version 3 (see
`LICENSE`). This page lists what in it was written by others, and on what terms.

## In the program

### Dear ImGui 1.93.1

The panels are drawn with [Dear ImGui](https://github.com/ocornut/imgui), by Omar Cornut and
contributors. Its source is in `third_party/imgui`, unchanged. MIT licence:

    The MIT License (MIT)

    Copyright (c) 2014-2026 Omar Cornut

    Permission is hereby granted, free of charge, to any person obtaining a copy
    of this software and associated documentation files (the "Software"), to deal
    in the Software without restriction, including without limitation the rights
    to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
    copies of the Software, and to permit persons to whom the Software is
    furnished to do so, subject to the following conditions:

    The above copyright notice and this permission notice shall be included in all
    copies or substantial portions of the Software.

    THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
    IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
    FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
    AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
    LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
    OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
    SOFTWARE.

Dear ImGui carries three small libraries by Sean Barrett (`stb_rect_pack`, `stb_textedit` and
`stb_truetype`, in the files named `imstb_*.h`, and a decompressor of his in
`imgui_draw.cpp`), each offered as public domain or under the MIT licence, as the files set
out. It also carries two small fonts as data,
ProggyClean (copyright 2004, 2005 Tristan Grimmer) and ProggyForever (copyright 2026 Disco
Hello; 2019, 2023 Tristan Grimmer), both under the MIT licence. The program uses one of them
only if Windows' own Segoe UI font cannot be found.

## In the source only

### doctest 2.5.3

The tests are written with [doctest](https://github.com/doctest/doctest), by Viktor Kirilov
and contributors. It is in `third_party/doctest`, unchanged, and is not part of
`UnbridledChaos.exe`. MIT licence:

    The MIT License (MIT)

    Copyright (c) 2016-2023 Viktor Kirilov

    Permission is hereby granted, free of charge, to any person obtaining a copy
    of this software and associated documentation files (the "Software"), to deal
    in the Software without restriction, including without limitation the rights
    to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
    copies of the Software, and to permit persons to whom the Software is
    furnished to do so, subject to the following conditions:

    The above copyright notice and this permission notice shall be included in all
    copies or substantial portions of the Software.

    THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
    IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
    FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
    AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
    LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
    OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
    SOFTWARE.

## Ideas and formulas

- **Fractal flames** are Scott Draves's invention. The sums for the bends ("variations") in
  `src/modules/flames` follow the ones in his program
  [flam3](https://github.com/scottdraves/flam3), which is free software under the GNU General
  Public License, version 3 or later. Nothing else of flam3 is used: the code here that plays
  the game, counts, colours and makes flames up was written for this program.
- **The program's idea** comes from *James Gleick's CHAOS: The Software*, written at Autodesk
  by Josh Gordon, Rudy Rucker and John Walker. None of that program's code, text or pictures
  is used here.
- **Scrambling whole numbers** into random-looking ones is done with Chris Wellons's
  "lowbias32" (public domain), in several of the modules and their shaders.
- **The journey a video takes** from one view to another follows van Wijk and Nuij's paper
  "Smooth and efficient zooming and panning" (2003).
- **The palette "Deep blue to amber"** is the five-colour gradient widely passed round as the
  default of the program Ultra Fractal.
- The notes pages name the people whose mathematics each picture shows, with links.

## Not included

The program uses parts of Windows that it does not carry with it: Direct3D 11 and its shader
compiler, Media Foundation (for saving videos), and the Segoe UI font.

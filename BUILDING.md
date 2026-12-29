# Building Unbridled Chaos yourself

> These steps have been followed on one PC, which already had the tools. If a step does not
> match what you see, please say so in an issue: that is exactly what a beta is for.

You do not need to know how to program. You will install one free tool from Microsoft, then
double-click one file. Allow about half an hour, most of it waiting for a download.

**You need:** Windows 10 or 11, about 8 GB of free disk space, and an internet connection.

## Step 1: get the source

1. On the project's page on GitHub, click the green **Code** button, then **Download ZIP**.
2. Find the zip in your Downloads folder. Right-click it and choose **Extract All**.
3. Extract it somewhere easy to find, such as your Documents folder.

You now have a folder called `unbridled-chaos-public-main`, and inside it another with the same
name. The inner one is the project: it holds a file called **Build and run**. Everything below
happens in that folder.

(Windows usually hides the last part of a file's name, so `Build and run.cmd` shows as "Build
and run", with a picture of a window with gears on it.)

## Step 2: install Microsoft's build tools

This is the program that turns source code into something Windows can run. It is free.

1. Go to <https://visualstudio.microsoft.com/downloads/>.
2. Scroll down to **Tools for Visual Studio** and open it.
3. Beside **Build Tools for Visual Studio**, click **Download**.
4. Run the file you downloaded. Say **Yes** if Windows asks whether it may make changes.
5. After a minute a window with large tick-boxes appears. Tick **Desktop development with C++**
   and nothing else. Leave the list on the right as it is.
6. Click **Install** in the bottom right corner, and wait. This is the long part.
7. When it says it has finished, close the window. You do not need to open anything it installed.

## Step 3: build

1. Open the project folder (the inner `unbridled-chaos-public-main`).
2. Double-click **Build and run.cmd**.
3. If Windows shows "Windows protected your PC", click **More info**, then **Run anyway**.
4. A black window fills with text. That is normal. The first build takes a few minutes.
5. When it has finished, Unbridled Chaos starts by itself.

From now on you can start it without building: the program is
`build\Release\UnbridledChaos.exe` inside the same folder. Right-click it and choose **Send to**,
then **Desktop (create shortcut)**, if you want it on your desktop.

## If it does not work

The black window stays open when something goes wrong, and the last few lines say what. The
usual causes:

| It says | What to do |
|---|---|
| `vswhere.exe not found` or `No Visual Studio ... was found` | Step 2 has not finished, or **Desktop development with C++** was not ticked. Run the installer again, choose **Modify**, and tick it. |
| `CMake not found` | The same: run the installer again, choose **Modify**, and make sure **C++ CMake tools for Windows** is ticked in the list on the right. |
| `The rest of the project is not beside this file` | You started it from inside the zip. Go back to step 1 and extract the zip first. |
| `running scripts is disabled on this system` | Whoever looks after this PC has forbidden it, and only they can allow it. |
| Anything else | Copy the text from the black window (select it with the mouse, then press Enter) and [open an issue](https://github.com/Tropism/unbridled-chaos-public/issues/new/choose) with it. |

## For people who do this often

- Visual Studio 2019, 2022 or 2026 (or their Build Tools) with the C++ workload, and CMake.
- `build.cmd` builds; `build.cmd -Run` builds and starts it; `build.cmd -Test` runs the tests.
  The tests of the pictures compare against ones made on an NVIDIA card, and other graphics
  differ from those in the last digit, so that one test is expected to fail elsewhere.
- `build.cmd -Package` makes the zip that a release carries, and tries it from an empty folder.
- `UC_ADAPTER` in the environment chooses the graphics (`software`, or part of a card's name);
  `build.cmd -Test` then leaves the comparison with saved pictures out. `UC_TESTS=quick`, with
  `UC_ADAPTER=software`, passes over the few tests that take minutes without a graphics card.
  GitHub builds every push that way: `.github/workflows/build.yml`.
- Sources are found by glob: after adding a file, touch `CMakeLists.txt`.
- `docs/ARCHITECTURE.md` describes the layers and how to add a fractal of your own.

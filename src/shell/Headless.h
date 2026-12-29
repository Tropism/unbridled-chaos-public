#pragma once
#include <filesystem>

// Jobs done without opening a window. Each returns the program's exit code: 0 for success.

// Draws a scene file to a PNG at full sharpness, at any size: it is drawn a tile at a time and written
// as it goes, so a poster does not have to fit in memory. `samples` above 1 smooths it: every pixel is
// the average of samples x samples points. With a thumbnail size, the picture is drawn at `width` x
// `height` and then shrunk to that size by averaging (the middle of it, if the shapes differ), which is
// how a bookmark's small picture is made smooth.
int renderSceneToFile(const std::filesystem::path& sceneFile, const std::filesystem::path& pngFile, int width, int height,
                      int thumbnailWidth = 0, int thumbnailHeight = 0, int samples = 1);

// Compares two PNGs. 0 if they are the same size and differ, on average, by no more than `tolerance`
// (on the 0 to 255 scale of a colour channel); 1 if they differ by more; 2 if one cannot be read.
// Makes a video of a scene file without opening a window: the journey to its view from the opening
// view, or whatever else filmOf (VideoSaver.h) finds to film in it. `seconds` of 0 is the length that
// suits it. Returns the program's exit code.
int renderVideoToFile(const std::filesystem::path& sceneFile, const std::filesystem::path& videoFile, int width, int height, int samples,
                      double seconds, int framesASecond);

int comparePictures(const std::filesystem::path& a, const std::filesystem::path& b, double tolerance);

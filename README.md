# PROJEKT_AI

A Windows desktop app that turns sketches and reference images into 2:1 isometric
pixel art sprites: characters, buildings, world objects and ground tiles.
There is no prompting: the reference image is the concept.

**Status:** early development. The geometry code works; there is no user interface yet.

## Build

Needs Visual Studio 2022 C++ build tools, CMake 3.25+ and vcpkg, with `VCPKG_ROOT` set.

    cmake --preset default
    cmake --build --preset default
    ctest --preset default

## Try it

    isotool tile <texture> <out.png> <32|64>
    isotool facade <front view> <out.png> <left|right> <door height px> <reference size> <door size>
    isotool sprite <transparent image> <out.png> <height px> <colours>
    isotool restore <art> <original> <out.png> <radius px> <texture 0-1>

Example: a door 100 px tall in the photo, a 64 px character and a 1.3x door:
`isotool facade house.png out.png left 100 64 1.3`

## Layout

- `src/core`: projection, scaling, tiles and pixel art conversion. No UI or AI code.
- `src/tool`: command line access to the core.
- `tests`: unit tests.

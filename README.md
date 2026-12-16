# PROJEKT_AI

A Windows desktop app that turns sketches and reference images into 2:1 isometric
pixel art sprites: characters, buildings, world objects and ground tiles.
There is no prompting: the reference image is the concept.

**Status:** early development. All four sprite types work from start to finish. Characters
get 8 directions from one picture.

## Build

Needs Visual Studio 2022 C++ build tools, CMake 3.25+ and vcpkg, with `VCPKG_ROOT` set.

Not in this repository, because of their size:

- [stable-diffusion.cpp](https://github.com/leejet/stable-diffusion.cpp) CUDA build in `runtime/sdcpp`
- [ONNX Runtime](https://github.com/microsoft/onnxruntime) win-x64 in `runtime/onnxruntime`
- BiRefNet lite (ONNX) in `models/birefnet`
- Qwen-Image-Edit 2511 with its text encoder, VAE, 4-step Lightning LoRA and multiple-angles LoRA

Copy `settings.example.json` to `settings.json` and fill in the model paths.

    cmake --preset default
    cmake --build --preset default
    ctest --preset default

## Run

    build\Release\projekt_ai.exe

## Command line

    isotool building <front view> <out.png> <door x y width height> <reference size> <door size> <depth> <left|right> [tile width]
    isotool object <front view> <out.png> <reference size> <height> <round|left|right>

    isotool character <front view> <out.png> <32|64> [folder for the large views]
    isotool sheet <folder with the large views> <out.png> <32|64>
    isotool tile <texture> <out.png> <32|64>
    isotool facade <front view> <out.png> <left|right> <door height px> <reference size> <door size>
    isotool sprite <transparent image> <out.png> <height px> <colours>
    isotool restore <art> <original> <out.png> <radius px> <texture 0-1>

Example: a door 100 px tall in the photo, a 64 px character and a 1.3x door:
`isotool facade house.png out.png left 100 64 1.3`

## Layout

- `src/core`: projection, scaling, tiles and pixel art conversion. No UI or AI code.
- `src/pipeline`: the AI side: background removal, Qwen and the building, object and character recipes.
- `src/project`: project folders, sprite library and export.
- `src/app`: the desktop app.
- `src/tool`: command line access for testing.
- `tests`: unit tests.

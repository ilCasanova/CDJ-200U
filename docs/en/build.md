# Building from source

*[Italiano](../it/build.md)*

You need this only if you want to change something. To use the project, the Patcher in the release is enough.

## 1. Player patch

You need Python 3 and nothing else. You also need your own copy of the original CDJ-200 firmware **1.40** (`CDJ_200.HEX`, 1,276,557 bytes), which is not in this repository. You can take it from `CDJ-200_original_1.40_restore.iso`, in the release.

```sh
cp /path/to/CDJ_200.HEX firmware/cdj-patch/original/
cd firmware/cdj-patch
python build.py
```

| Output | Use |
|---|---|
| `CDJ_200_patch.HEX` | For the CD: rename it to `CDJ_200.HEX` and burn it in the root of an ISO 9660 disc |
| `CDJ_200_patch_rp.HEX` | Goes inside the board firmware |
| `CDJ_200_patch.map` | Symbol addresses |

If an address moves or a zone is full, the script stops with an error instead of producing a broken file. Do not remove those checks. When you change the patch, raise `BUILDLO` in `build.py`.

## 2. RP2350 firmware

You need the [Raspberry Pi Pico SDK](https://github.com/raspberrypi/pico-sdk) 2.x with TinyUSB (built with 2.3.1), the Arm GNU toolchain (14.2), CMake and Ninja.

You also need a C++ compiler for your computer, because the SDK builds its own tools. If picotool is missing, the SDK downloads it.

From the main folder of the repository:

```sh
cp firmware/cdj-patch/CDJ_200_patch_rp.HEX firmware/rp2350/src/CDJ_200.HEX
cd firmware/rp2350
export PICO_SDK_PATH=/path/to/pico-sdk
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
ninja -C build
```

The result is `build/cdj200u.uf2`. The libraries in `lib/` contain changes made for this project: do not replace them with the upstream versions.

## 3. Before you use your build

- Run the player patch in the [emulator](../../emulator/README.md) first. It finds many mistakes, but not audio glitches or update problems.
- Always install the board firmware and the player patch **as a pair**.
- Try it from a cold start: player just switched on, no CD inside.
- Keep the official release files and a recovery CD within reach.

## The tool of the release (Patcher)

The Patcher is a single HTML page. It holds only the bytes that differ from the original firmware, the empty disc image and the UF2 without the player's firmware. Python 3 builds it from the two finished files:

```sh
python patcher/make_patcher.py --original CDJ_200.HEX --build 1.00 CD-update.iso cdj200u.uf2 --out Patcher.html
```

`--build` takes the version, an ISO 9660 image with your `CDJ_200.HEX` in its root, and the UF2. Repeat it to offer more versions in the menu of the page, latest first. The script stops if the ISO and the UF2 do not contain the same firmware. Texts and graphics are in `patcher/template.html`.

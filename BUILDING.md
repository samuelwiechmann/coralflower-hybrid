# Building CoralFlower Hybrid

The build was tested on Ubuntu 24.04, 64-bit x86. The compiler of the chip's maker runs only there.

## What you need

- Python 3 with Pillow 11.1.0 (with Raqm) and fontTools 4.66.1. Other versions can change the letters on the screen by a few points.
- A C compiler, `cc`, for the tests
- The JieLi compiler for the chip. `sh tools/get_toolchain.sh` downloads it from the maker into `~/.jieli`.

The three files that the build needs from the maker's SDK are in `tools/sdk`.

## The firmware

```sh
export TZ=UTC
sh build.sh
```

The package is `build/coralflower.fwsc`. The build repeats byte by byte. Compare its checksum with the file `SHA256SUMS` of the release.

## The tests

```sh
sh build.sh smk37 --release 0.9.3
cp build/coral37-0.9.3.fwsc build/coral37.fwsc
sh tests/smk_run.sh
```

The tests of the FM-1 and of the old SMK-37 code run together, therefore they need the SMK-37 build. They run on the computer. They do not replace a test on a real FM-1. Some checks compare with an older version (Hybrid 3), which is not in this repository. The test leaves them out and says so in its log.

# fdk-aac_drm

DRM fork of Fraunhofer FDK AAC (`fdk-aac`), maintained under the Drm-tools organisation.

- **Synced with upstream fdk-aac** (https://github.com/mstorsjo/fdk-aac, `master` at `ec82feb`) on **18 December 2026**; 19 DRM-specific commits on top.
- Adds **DRM AAC (AOT 143)**, **HE-AAC (AOT 144)** and **HE-AAC v2 / parametric stereo (AOT 145)** encoding (ETSI ES 201 980 clause 5.4), plus xHE-AAC low-bit-rate tuning and stereo down to 10 kbit/s.
- See [`README.DRM.md`](README.DRM.md) for the DRM AAC encoder details.
- Used by [Dream](https://github.com/Drm-tools/dream) (vendored in `libs/fdk-aac`, optional `CONFIG+=vendored-fdk` build).

## Live Icecast player

The optional `aac-play` command opens an HTTP or HTTPS stream and plays it
through SDL2. It supports mono and stereo xHE-AAC (USAC in LOAS/LATM)
and ADTS streams including AAC-LC, HE-AAC and HE-AAC v2.

Install the libcurl and SDL2 development packages. On Debian and Ubuntu
these are `libcurl4-openssl-dev` and `libsdl2-dev`. Build with CMake and
replace the example URL with your station.

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DBUILD_PLAYER=ON
cmake --build build --target aac-play --parallel
./build/aac-play http://127.0.0.1:8090/radio.loas
```

The player selects LOAS for `audio/usac` and `audio/mp4a-latm`. Other
content types default to ADTS. Pass `--loas` or `--adts` before the URL
to override detection. A live LOAS stream must repeat its configuration
for listeners who join midstream. Press Ctrl+C to stop playback.

Use `--pcm` to send interleaved native-endian signed 16-bit PCM to
standard output. The sample rate and channel count go to standard error.
To run the loopback tests, enable `BUILD_PROGRAMS` as well, build all
targets, and run `python3 ../test/test-player.py` from the build directory.

## Licence

The Fraunhofer FDK AAC Codec licence in `NOTICE` applies to the whole library including the DRM additions; it is not GPL-compatible and no patent licence is granted.

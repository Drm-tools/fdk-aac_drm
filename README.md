# fdk-aac_drm

DRM fork of Fraunhofer FDK AAC (`fdk-aac`), maintained under the Drm-tools organisation.

- **Synced with upstream fdk-aac** (https://github.com/mstorsjo/fdk-aac, `master` at `ec82feb`) on **18 December 2026**; 19 DRM-specific commits on top.
- Adds **DRM AAC (AOT 143)**, **HE-AAC (AOT 144)** and **HE-AAC v2 / parametric stereo (AOT 145)** encoding (ETSI ES 201 980 clause 5.4), plus xHE-AAC low-bit-rate tuning and stereo down to 10 kbit/s.
- See [`README.DRM.md`](README.DRM.md) for the DRM AAC encoder details.
- Used by [Dream](https://github.com/Drm-tools/dream) (vendored in `libs/fdk-aac`, optional `CONFIG+=vendored-fdk` build).

## Licence

The Fraunhofer FDK AAC Codec licence in `NOTICE` applies to the whole library including the DRM additions; it is not GPL-compatible and no patent licence is granted.

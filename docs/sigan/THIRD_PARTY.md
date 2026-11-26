# Third-party components

Check this table before you distribute binaries or sell SigAn. It is an engineering summary, **not legal advice**; have a lawyer review it before commercial release.

| Component | Used for | Licence (as far as known) | Effect on a closed-source product |
|---|---|---|---|
| Qt 6 (Widgets, OpenGL) | GUI | LGPL-3.0 / GPL / commercial | Dynamic linking under LGPL is allowed for closed-source apps if you meet LGPL terms (ship notices, allow relinking, no static link). Otherwise buy a Qt commercial licence |
| FFTW 3 | FFT | **GPL-2.0-or-later** (commercial licence sold by MIT) | Linking makes the combined work GPL. A closed-source product needs a commercial FFTW licence **or** a different FFT |
| VOLK | SIMD kernels | **GPL-3.0-or-later** | Same problem. Replace, or open-source the product |
| HDF5 | RadarSim file format | BSD-style (HDF Group) | Allowed; keep the notice |
| GoogleTest | Tests only | BSD-3-Clause | Not shipped |

## Recommended before selling

1. Replace FFTW and VOLK in RadarSim's core with permissively licensed code (for example PocketFFT, BSD-3, and plain loops the compiler vectorises), or buy the FFTW commercial licence.
2. Ship Qt as shared libraries and include the LGPL notice and a link to the Qt sources, or buy Qt commercial.
3. Add a notices file to every release with each component's licence text.

Until then, treat binaries as internal-use only.

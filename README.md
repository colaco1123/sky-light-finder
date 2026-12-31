# What was that light in the sky?

Saw something odd overhead? Say where you were, when, and which way you looked. You get the satellites, Starlink trains, planets and stars that fit, best match first, on a sky map you can share. It runs in the browser with nothing to install and no account.

**[Open it](https://colaco1123.github.io/sky-light-finder/)**

![The page naming the International Space Station](docs/screenshot.png)

Real orbits from 27 December 2026. This pass was over the South Pacific.

## How it works

- Orbits come from [CelesTrak](https://celestrak.org) once a day. The last ten days are kept, so an older sighting is checked against orbits from its own day.
- Each object is moved with SGP4, checked against the Earth's shadow, given an estimated brightness, and scored against your description.
- Recently launched Starlinks that still fly together are reported as one train. Working Starlinks are only counted, since they are normally too dim to notice.
- "Strong match" is used only when one object fits clearly better than the rest.

## What it cannot do

- A match means the object was there. It does not prove it is what you saw.
- Planes, meteors, drones and balloons are not in any orbit list, so they can only be suggested.
- Brightness is an estimate, and a new launch can take a day or two to appear.

## Privacy

There is no server, no tracking and no cookies. Your location is used only inside the page. A shared link contains the place, rounded to about 10 km, and the time.

## Run it yourself

There is no build step.

```bash
npm start   # serves the folder at http://localhost:8080
npm test    # needs Node 20 or later
```

To get orbits locally, run `node scripts/fetch-orbits.mjs data`. CelesTrak asks people not to download the same data more than once every two hours, and the script waits at least six.

The tests check the orbit maths against the published SGP4 verification case, the Sun against astronomy-engine, and the ranking against made up passes with known answers.

## The WebAssembly orbit core

A search moves every object in the orbit list (about ten thousand) to the time of the sighting, then follows the nearby ones across the whole pass at 15 second steps. That propagation is most of the work, so it runs in C++ compiled to WebAssembly.

- `native/src/sgp4.cpp` is SGP4 and its deep space extension SDP4, following Vallado, Crawford, Hujsak and Kelso, "Revisiting Spacetrack Report #3" (AIAA 2006-6753), with WGS-72 constants. It follows satellite.js term by term, so both give the same positions.
- The module is freestanding: no libc and no imports. `native/src/fmath.cpp` has the sine, cosine, arctangent, log, exp, cube root and fmod it needs, after the fdlibm algorithms that V8 also uses for `Math`. A small allocator (`heap.cpp`) hands out WebAssembly memory.
- `readSatellites` sets the whole list up in WebAssembly memory once. `identify` then makes two calls: one moves every object to the asked time and works out where each appears in the sky, the second follows the nearby ones over every step of the pass. Each call crosses into WebAssembly once rather than once per object.
- If the module cannot load, satellite.js does the work as before. The JavaScript tests run every search both ways and require the same ranked answers.

Measured with `npm run bench` (Node 22.24, a 4 core 2.6 GHz Xeon, a synthetic list of 10,000 objects shaped like the CelesTrak groups the page downloads, median of 7 runs, four sample searches):

| | total for 4 searches | one time step, all objects | setting up the list |
|---|---|---|---|
| satellite.js | 693 ms | 10.4 ms | 108 ms |
| WebAssembly | 290 ms | 4.6 ms | 55 ms |
| WebAssembly with `Math.sin` etc. imported from JavaScript | 431 ms | 7.8 ms | 61 ms |

Searches ran 2.2 to 2.4 times faster across runs. The trigonometry is now most of the remaining time, and V8 already uses the same algorithms for it, which limits the gain. Importing JavaScript's `Math` functions instead of compiling them in costs a call out of WebAssembly for each one and was slower, so the module carries its own. The same script compares positions: the largest difference from satellite.js was 0.004 mm over 489,814 positions three days either side of the epoch.

Build and test it (needs clang and wasm-ld 18 for the module, CMake and any C++20 compiler for the native tests):

```bash
npm run build:wasm   # native/build-wasm.sh, writes shared/sgp4.wasm
npm run test:native  # CMake + CTest: maths against libm, SGP4 against recorded satellite.js states
npm test             # includes WebAssembly against satellite.js, and identify both ways
```

`node scripts/make-sgp4-vectors.mjs` records the satellite.js states the native tests check against, for 13 element sets covering near earth, low perigee, 12 and 24 hour resonant, transfer, low inclination and decayed orbits. The built module is committed so the page works straight from the repository. CI rebuilds it with clang 18 and checks it is byte for byte the same.

## Related tools

- [Will solar work on my roof?](https://github.com/colaco1123/roof-solar-check)
- [Is my machine wearing out?](https://github.com/colaco1123/machine-sound-check)
- [Which cable is the slow one?](https://github.com/colaco1123/slow-cable-finder)

## Credits

[satellite.js](https://github.com/shashwatak/satellite-js) and [astronomy-engine](https://github.com/cosinekitty/astronomy) (MIT), city list from [city-timezones](https://github.com/kevinroberts/city-timezones) (MIT), [Atkinson Hyperlegible Next](https://www.brailleinstitute.org/freefont/) by the Braille Institute (OFL). Orbits from CelesTrak.

MIT licence. Built by Shay Colaco.

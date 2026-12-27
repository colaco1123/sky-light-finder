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

## Related tools

- [Will solar work on my roof?](https://github.com/colaco1123/roof-solar-check)
- [Is my machine wearing out?](https://github.com/colaco1123/machine-sound-check)
- [Which cable is the slow one?](https://github.com/colaco1123/slow-cable-finder)

## Credits

[satellite.js](https://github.com/shashwatak/satellite-js) and [astronomy-engine](https://github.com/cosinekitty/astronomy) (MIT), city list from [city-timezones](https://github.com/kevinroberts/city-timezones) (MIT), [Atkinson Hyperlegible Next](https://www.brailleinstitute.org/freefont/) by the Braille Institute (OFL). Orbits from CelesTrak.

MIT licence. Built by Shay Colaco.

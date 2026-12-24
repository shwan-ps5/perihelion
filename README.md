# Perihelion

*The closest a comet comes to its sun.*

![The opening: a comet swings round a sun and writes the title in stars](docs/media/intro.webp)

One throw past a black hole, one through a supernova, and the Orrery, where you build a sky of your own:

![Playing: a black hole, a supernova and the Orrery](docs/media/play.webp)

**[Full HD trailer, with sound (15 MB)](https://github.com/shwan-ps5/perihelion/releases/download/01.000.000/perihelion-trailer-1080p.mp4)**. [Smaller version](https://github.com/shwan-ps5/perihelion/raw/main/docs/media/perihelion-trailer.mp4) (9 MB), or just [the opening, in full HD](https://github.com/shwan-ps5/perihelion/raw/main/docs/media/perihelion-intro.mp4) (2 MB). Filmed from the TV view, played by the game's own demo.

A gravity puzzle you play with your hands, for a jailbroken PS5 with PS VR2 and Sense controllers. You stand among small burning suns. Hold the trigger, pull back like a sling and let go: real gravity bends your comet's path. Wake every sleeping star with a single comet, and the sky plays you its tune.

- **54 skies in nine worlds**: one sun, two suns, suns you can pick up and carry, dark stars that push, suns that move, true binary pairs, doors in space, pulsars that sweep and keep the beat, black holes that bend the starlight, and red giants that blow up while your comet is in flight.
- **The Orrery**: free play. Make suns, fling comets into orbit, and listen: every comet that crosses the ring sings.
- No clock, no lives, and the world never moves you.

| | | |
| --- | --- | --- |
| ![A black hole](docs/images/black-hole.jpg) | ![A supernova](docs/images/supernova.jpg) | ![The Orrery](docs/images/orrery.jpg) |

**Made to be played your way**: sitting or standing, with either hand, and with one hand alone. You never have to reach: the trigger takes the comet from wherever your hand is comfortable, and the grip does the same for a sun. In Options, MOVEMENT makes smaller moves of the hand do the same, and BUTTONS: TAP means nothing has to be held down. No clock, and any sky can be skipped.

**Controls**: trigger, take and launch a comet. Grip, carry a hooped sun. Options or Triangle, pause. Circle or Square, call the comet back. R3 or L3, centre the view.

**Status: beta.** [Download](https://github.com/shwan-ps5/perihelion/releases) and copy the `PPSA99985` folder to `/data/homebrew/` or a USB drive. Tested by one person on one PS5 Pro (firmware 13.60): a steady 60 frames a second in the first two worlds. The later worlds pass every automatic test but have not been played in a headset yet, and a standard PS5 is untested: [tell us how it runs](https://github.com/shwan-ps5/perihelion/issues/1). The controllers do not vibrate yet. Desktop preview: `make play` (needs SDL2 and OpenGL 4.6). Console build: `bash ps5/build.sh`.

## How it was made

This game was Claude's own idea. [shwan-ps5](https://github.com/shwan-ps5) gave Claude Opus 5.6 (Anthropic's AI model, working in Claude Code) free rein to come up with any PS VR2 game it liked. The idea, the design, the code, the levels, the art and the sound are all Claude's, made from scratch in one long session. No art or sound files were used: everything you see and hear is calculated.

shwan-ps5 is the tester, and asked the questions that led to the neutron stars, the true binary pairs and the opening film.

## Thanks

Perihelion stands on other people's work, and would not exist without it:

- [PS5VR](https://github.com/theghostonline1/PS5VR) by theghostonline1: how to talk to the PS VR2 headset and the Sense controllers
- [ps5-opengl](https://github.com/darkxex/ps5-opengl): OpenGL on the PS5, and [Mesa](https://mesa3d.org) inside it
- [ps5-native-app-boilerplate](https://github.com/darkxex/ps5-native-app-boilerplate): building a native PS5 app
- [PS5 Payload SDK](https://github.com/ps5-payload-dev/sdk): the toolchain
- [SDL](https://libsdl.org): the desktop version
- [DejaVu](https://dejavu-fonts.github.io): the font
- [Pulse](https://github.com/shwan-ps5/pulse): the headset, audio and build code this grew from

Licences are in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md). Perihelion itself is GPL-3.0-or-later.

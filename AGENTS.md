# AGENTS.md: how Perihelion works (for AI assistants extending it)

Perihelion = gravity puzzle and music toy for PS5 (jailbroken) + PS VR2 + Sense controllers. Pull a comet back like a sling, let go, real gravity bends it; wake every
star with ONE comet. Suns in brass hoops can be carried. Each star rings a note: a solution is a tune. Free play (the Orrery): orbits that cross a ring sing.
Idea, design, code, art, sound: Claude. Testing: shwan-ps5. C++17, OpenGL 4.6, SDL2 on desktop. Title ID PPSA99985. GPL-3.0-or-later.
Built on Pulse's platform/ layer. Comments are dense, contract-style, for AI readers: `!` hazard, `W:` why, `U:` units, `CS:` space, `T:` threads.

## commands
- `make play` desktop: mouse = right hand (left button trigger, right button grip), Q/E away/nearer. `./build/perihelion [--start N|intro|title|levels|options|help|credits|pause|orrery]
  [--shot SECONDS out.ppm] [--vr] [--size W H] [--bare] [--cover] [--video out.mp4]`. a number for --start = that level (0..53) played by the Bot.
- `make test`: physics, all 54 levels (solvable, forgiving, need gravity), the whole hands->launch->solve loop at 60 and 47 Hz, the Orrery. must pass before any push.
- levels: `make forge && ./build/forge SECONDS [seed] [first slot] [end slot] > file`, then put it in core/levels.inc and `make test`. first slot keeps the levels before it (36-47 `25 4 36`; 27-29 `35 9 27 30`; 48-53 `35 5 48 54`). art: `bash tools/art.sh`.
- console: `bash ps5/build.sh` (dev, logs to this PC over UDP 9023: not for sharing), `bash ps5/release.sh` (shareable zip, no network code).
- ! never copy to a console, push or publish without the user's explicit go, each time. FTP target when told: `/mnt/usb0/PPSA99985/`, game closed.

## map
- core/orbit.{h,cpp}: physics and rules, deterministic, fixed kDt, kick-drift-kick (orbits stay closed). core/levels.inc GENERATED.
- tools/forge.cpp: invents levels: random sky -> random throw -> stars hung on its path -> kept only if near misses work often enough and the world's idea is needed.
- game/intro.h: the opening film's timetable and the comet's way.
- game/play.{h,cpp}: hands -> comets, suns, events (class Play); class Bot = scripted hands that solve any level (tests, WATCH, pictures).
- game/synth.{h,cpp}: all sound, no samples: bells, plucks, pad, reverb. lock-free ring from the main thread.
- game/main.cpp: screens, input, options, save.txt, event -> sound/haptics, headset and flat loops, --shot/--video.
- render/render.cpp: everything drawn; render/post.cpp: TV bloom + FXAA (never in VR). platform/: headset, pad, audio (see docs/PS5-VR2-NOTES.md).

## numbers that make the feel
kGravity .35, kSlow .6 (comets run at 0.6 real time), kPullGain 6 /s, kMaxSpeed 2.2 m/s, kStarReach .075 m, kGrabCradle .17, kGrabSun .16, preview .75 s.
levels are centred in x and y when loaded (centre() in orbit.cpp), so levels.inc holds them where the forge made them.
changing the first, kMaxSpeed or kStarReach => forge new levels. A hand's error is modelled as 2.3 deg and 4 % (forge shaky(), test 3): UNVERIFIED on hardware.

## pulsars and black holes (Body::Kind)
Pulsar: 2 cm, a sun's pull, two opposite beams turning in the xy plane by the SKY's time (Play::sky, Flight::sky), which never waits: when to let go matters. The known
solution leaves at a whole number of beats (half turns); the forge rejects levels where a quarter, half or three-quarter beat late also works, or where a beamless one does.
Hole: swallows (Event::Swallowed); levels need a pass within 0.20 m. drawHoles traces light in 64 steps on a ball of 5.6 radii at the far plane: covers sky only.
! the ray march is the dearest shader in the game when a face is close to a hole: watch the frame rate in world 8 on the console first.
Orrery grip makes: small sun, pulsar, hole (whichever is missing), then small suns.

## pairs and supergiants
Pair (slots 27-29): two bodies with the same pos and orbitW, circles from pairUp(): the real Kepler speed for their masses. They start when the comet flies, like all moving suns.
Giant (world 9): soft gravity, gas that slows (drag), burns only in its heart; at `fuse` s of FLIGHT time it blows: a shell (kShell*) shoves the comet, a neutron star with
kRemnant of the mass stays; whole again for the next comet (Play::quietAt eases it back). Event::Nova. drawGas = additive hull, front faces only.
The forge rejects a pair level that works with the suns still, and a giant level that works without the blast. use massAt/burnRadius(b, t), not mass/bodyRadius, for physics.

## the opening (game/intro.h)
18 s, a pure function of t: main.cpp introSound (sound, haptics), render.cpp drawIntro (picture) and test 7 read the same times. Plays at the first start only ("i 1" in save.txt),
any button ends it, Options > SEE THE OPENING AGAIN. In VR it waits up to 12 s for 3.4 s of tracking, because vr_ps5.cpp centres the view at 3 s.
! kSun, kTitle* must stay equal to the title screen's layout (compose): the film dissolves into it. Light wave = uniform `front` in the sky and star shaders (99 = all lit).

## rendering rules
order: solid -> baked sky at the far plane -> stars -> net -> one additive batch -> text. GL on the console does not clip at the eye plane: short pieces, drop near ones.
no bloom in the headset: glows are sprites. nebula baked per world into a 1536^2 octahedral map (bakeSky). Both eyes ~2-3 ms on a laptop Iris Xe.

## first console test (2026-12-23, PS5 Pro, player seated)
Ran first time: 60 fps, 5.5-6.2 ms a frame, tracking fine. Player stuck on The Heron: the pull went to 0.93 m, into the lap. => kLap (centre() lifts such skies), and a preview that
grows with the misses, stars that glow when the aimed path touches them (Play::previewTime, aimLit, Event::Aimed).

Second report, same evening: the chair's arm was in the way, and R3 cannot help (sky and chair both follow the head). => nobody reaches: trigger/grip work from anywhere, only the
movement counts (Play::lend, held(), sunFor()); Options MOVEMENT (Play::pull 1/1.5/2) and BUTTONS (Play::tap). test 4b plays every sky with hands at the sides. keep it so: no new
feature may need a reach, two hands at once, or a held button without a tap way. Play::settle() in menus, or the press that chose BEGIN takes a comet.

Third session: 395 s, 60.00 fps, no missed frame in play, slowest 9.5 ms. The Heron took 11+ throws, The Kite 3+ => switched (order since changed again: names[] in forge.cpp has it).
"forgives" says how near the known throw is good enough, not how hard it is to FIND: tools/find.cpp estimates that (g++ -std=c++17 -O2 tools/find.cpp core/orbit.cpp). Share of rough
throws that light all: slots 0-3 3-5 %, 4 (Sickle) and 5 0.3 %: a steep step, watch it in tests.
Fourth session, every sky so far 60 fps: throws Sickle 5, Open Door 12, Twins 2, Scales 2, Bridge 1, Knot 7: they follow find.cpp's numbers. Open Door forged again (forge 40 41 5 6;
Want::find, 0.3 % -> 1.4 %). ask for `find` when forging any early sky.
Fifth: Moth 8, Two Sisters 10. "You overestimate 3d recognition even with a headset": players see THAT they missed, not on which side in depth. => Play::findGaps: a line from the
way to each star it passes within 0.35 m (aimGaps while aiming, missGaps after a miss; SHOW THE WAY turns them off); 1 s of dots from the start; worlds in the order of the tester's throws,
then of tools/find.cpp; the six skies under 0.2 % forged again (Want::find >= 0.35 % everywhere). Any new kind of level needs a depth cue that works without judging distance by eye.
Sixth (2026-12-25): stuck on Crook (9), Lost Lamb (3), Fold (3): the log shows only triggers, never a grip: they did not know the sun moves (it was said once, small, on the Crook only). With the suns
left alone 0 of 12000 throws win any sky of world 3. => Play::sunWaits: said big on every such sky until the sun has moved; Play::showsPlace: after kPlaceAfter misses an empty hoop marks its place, and a
sun let go within kPlaceSnap settles there. rule: whatever a sky cannot be won without must be said on every sky, until it is done. pictures: --start play12, --start stuck12.
Known: scePadSetVibration on the Sense pads answers 0x80920003 (invalid handle): no buzz is felt. nothing may depend on it.

## unverified on hardware (not reported yet)
frame rate and any picture at all on the console; baking to a texture in VR; haptics felt or not; reach of cradle and suns for a real arm; sling accuracy; text size;
grip = L1/R1 bits; whether losing tracking mid-pull behaves. ideas waiting for that: 4x MSAA in the headset, a gentler or longer preview, more worlds.

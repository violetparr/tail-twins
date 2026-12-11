# Tail Twins 🧜‍♀️🧜‍♀️

A 3D homebrew game for the Nintendo 3DS about two mermaid princess sisters, Coral and Pearl.

**Build 0.3: better mermaids, more styles, paint everything**
- **New sculpted models.** Smooth torso and shoulders, a waist, arms with hands and fingers, a long tapered tail, side fins and frills.
  - **Head shapes:** Oval, Heart, Round, Elfin, Regal.
  - **Ears:** Human, Elf, Fin, Hidden.
  - **Figures:** Slender, Classic, Curvy.
- **Fuller hair** made from many layered locks of different widths, lengths and curves, so they weave over each other instead of lining up.
  - Locks drape over the head instead of sticking out, and they stream behind her when she swims.
  - **Back styles:** Long, Swept, Pony, Pigtails, Bun, Braid.
  - **Fringes:** Side, Blunt, Curtain, Wispy, Framing, Back (pulled back).
  - **Lock designs:** Silk, Waves, Curls, Braids, or your own painting. Sliders set length, volume, wildness and shine.
- **Paint five parts** with the stylus, each with its own starting designs:
  - **Face:** Doll, Glam, Sweet, Blank.
  - **Top (front and back):** Shells, Bandeau, Halter, Scales, Pearls, Blank.
  - **Tail:** Scales, Ombre, Chevron, Glitter, Blank.
  - **Fins:** Fan, Fluke, Veil, Butterfly, Spiky, Blank. Fins are drawn freely on the whole canvas, so you can paint any fin shape you like.
  - **Locks:** paint your own hair texture.
- **Colour wheel** with a brightness bar, recent colours and an eyedropper (replaces the fixed palette).
- **Finishes:** Matte, Satin, Gloss, Pearl (iridescent), Metal and Glitter, set separately for skin, tail, top, fins and crown.
- **Water sliders:** Ripple, Flutter, Float, Hair flow, Fin flow, Sway, and a *Make a wave* button.
- Saves from build 0.2 carry over: names, styles, colours, and your face and tail paintings. Fins start fresh because they are now drawn freely.

**Build 1.1: faster**
- **Real-speed movement:** the game used to advance a fixed 1/60 s each frame, so whenever the 3DS dropped below 60 fps everything played in slow motion. It now catches up with extra steps, so walking, swimming and cutscenes move at real speed even when the frame rate dips.
- **Much less drawing:**
  - The castle island is split into 64 pieces, and only the pieces on screen are drawn.
  - From further than 22 m away, a light 3,900-triangle copy of the castle island is drawn instead of the full 14,000-triangle one.
  - Characters, ground and anything else off screen or behind the camera are skipped before they're lit or sent to the GPU.
  - The island folk only move when you're near them, and at half rate when they're a little way off.
  - In the test harness, the number of triangles drawn in the opening fell by about 60%, and CPU time per frame by about 30%.
- **SELECT** now shows the frame rate, CPU and GPU time per frame, and the triangle count. If something feels slow, those numbers show where the time goes.

**Build 1.0: Chapter 1, The Storm**
- **A story begins.** On a new game, pressing A to head out plays the opening cutscene (START skips it):
  - Two princesses, our heroine and her friend Marigold, spend a sunny day on the castle island. There are sweeping aerial shots, a stroll along the castle walk, a slow look at the castle and a walk on the beach.
  - Morwenna the sea witch rises from the waves, drops gold cages on them, drinks Marigold's magic and throws our heroine's magic far out to sea (with a twinkle).
  - She whips up a typhoon with rain and lightning. There are close-ups in the flashes, then a lightning blast sends our heroine flying. The witch remembers that Marigold can't breathe underwater, turns her into a mermaid and drags her into the deep.
  - Our heroine lands on **Coralbloom Atoll**, where the island folk live.
  - The cutscene uses letterboxing, typed-out dialogue (A skips ahead), fades and camera shake.
- **The castle island** is now the imported fantasy castle model and is much bigger, about 72 m across. You can walk its paths, stairs and lawns, and it shows on the map as Rosewater Castle.
- **Coralbloom Atoll** is the merfolk's island. Walk up to anyone and press A to talk:
  - Four mer-ladies in tail-dresses, each in her own colours. They gesture with open arms as they speak.
  - **Auntie Coralie** tells you about the Clam in the grotto.
  - **Finnegan**, the blue merman, strikes bodybuilding poses. He tells you how many pearls you've found and gives you a tip each time you chat.
- **No tail yet:** until the story gives her magic back, she can't wade out of her depth. Talking to Auntie Coralie unlocks free swimming for now, until Chapter 2 arrives.
- **The sea witch** is a stand-in built from the sculpted mermaid body, with tentacles and glowing eyes. She'll be replaced if a model is uploaded.

**Build 0.9: new controls**
- The Circle Pad now moves her relative to the camera. Push up and she swims away from it; push down and she turns round to face you. A gentle push turns her on the spot.
- **A** swims up and **B** dives, even when she's still.
- **Y** dashes. **X** (or the Home button) goes back to the studio.
- The **C-Stick** turns the camera around her and tilts it up and down. **L / R** turn the camera too, if you'd rather not use the C-Stick.
- When she swims toward the camera, she lifts her head so you can see her face.
- On land, the princess walks the same way, relative to the camera.

**Build 0.8: prettier swimming**
- A wave now rolls through her whole body as she swims: her chest and hips rise and dip, then the kick runs down the tail. That moves her hair and fluke more.
- The kick starts higher up the tail, so the upper tail flicks as well as the fluke.
- She leans into her turns.
- Her arms sweep in strokes, in time with her kicks, and drift more when she floats.

**Build 0.7: islands, and a princess on land**
- There are four islands above the waves:
  - **Rosewater Isle**, with a little castle, near home.
  - **Kelpwhisper Key** to the north.
  - **Coralbloom Atoll** to the east.
  - **Gull Rock** to the west.
- Swim up to a beach and she rises out of the sea as a princess in her gown (`data/princess_model.bin`). Walk into deep water and her tail returns.
- On land:
  - The Circle Pad walks her, and Y makes her run.
  - Her gown sways as she walks and her arms swing.
  - Her hair has weight out of the water, with a light sea breeze through it.
- Above water there's a blue sky and sun. The sea is clear turquoise over the sand, with foam along the beaches and palm trees on the islands.
- She can now surface. When the camera rises above the waves, the view switches to the sky above.

**Build 0.6: one mermaid, free-flowing hair**
- The game now has a single mermaid: the imported model with the yellow hair. The two built-in twins, the Paint tabs and the hairstyle options are hidden while a model is bundled in `data/custom_model.bin`.
- Her hair is fully physics-driven and almost weightless. A slow, sweeping ocean current carries it from side to side, and waves ripple down each lock.
  - Past the roots it has no shape to spring back to.
  - It collides with her head, torso and tail, so it doesn't pass through her body.
  - Bends are kept smooth, and the sections move together as one sheet, so the hair mesh never folds or tears.
- Her shoulders and arms are rigged by distance to each bone, so they bend naturally and keep her proportions.
- The studio's **Hair & water** sliders: Ripple, Flutter, Float (sink to weightless to drift up), Hair flow, Current and Sway.

**Build 0.5: the open ocean**
- Press **Swim** (or A in the studio) to leave the grotto through its arch into a big open ocean:
  - **Home Shallows** around the arch.
  - The **Kelp Forest** to the north.
  - The **Coral Reef** to the east.
  - **The Drop**, deep water with glowing jellyfish, to the south.
  - **Shell Canyon** to the west.
- 121 pearls are hidden around the ocean. Swim through one to collect it. Your pearls are saved.
- Fish swim in schools and dart away from you.
- The bottom screen shows a map, your pearls, the depth and the controls. Pearls near you twinkle on the map.
- Hold Y while swimming to dash. Press L or R to swap twins mid-swim. Press B to go home.
- Your own model: the arms now hang down from the shoulders, the jaw and neck no longer warp, a piece of her top no longer sticks out, and her hair moves as one connected sheet.

**Build 0.4**
- **Your own model:** Style → Body → Model → *Your model* swaps a twin to the imported mermaid in `data/custom_model.bin`. Her arms, tail and head move like the built-in twins. Her hair is split into 7 soft sections that float and swing.
- **Built-in hair:** about 25 broad locks instead of about 60 thin ones. Past the roots they're nearly free, so they drift and swing in the water.
- **Faster:** each built-in mermaid is about 5,000 triangles instead of 8,500.

To use a different model, export a textured `.glb` (T-pose, Y up, facing +Z, tail at the bottom). Then run:

```sh
python3 tools/import_model.py mermaid  your_mermaid.glb data/custom_model.bin
python3 tools/import_model.py princess your_princess.obj data/princess_model.bin
```

The script needs numpy and Pillow.

## Controls
| | |
|---|---|
| Circle Pad | Studio: orbit the camera · Ocean: swim (or walk) relative to the camera |
| C-Stick | Ocean: turn the camera and tilt it up and down |
| L / R | Ocean: turn the camera · Studio: switch twin |
| D-Pad up/down | Zoom |
| A | Studio → out into the ocean · Ocean: swim up · On land: talk · Story: next line |
| B | Ocean: dive |
| Y | Hold to dash (or run on land) |
| X | Ocean: home to the studio · Studio: undo the last paint stroke |
| SELECT | Show / hide the frame rate and CPU / GPU timings |
| Tap the selected twin's name | Rename her |
| START | Skip a cutscene · otherwise save and quit |

The touch screen has two groups:
- **Paint:** Face, Top, Tail, Fins, Locks.
- **Style:** Hair, Body, Shine, Water.

The camera frames the part you are working on. When you paint the back of the top, it turns around.

## Install with a QR code (FBI)
Every push to `main` builds the game on GitHub and publishes a release with `TailTwins.cia`, `TailTwins.3dsx` and `qr.png`.
On the 3DS, open **FBI → Remote Install → Scan QR Code** and scan `qr.png` from the latest release.
The QR code always installs the newest build.

## Install with FTPD (quick playtesting)
Copy `TailTwins.3dsx` to `sdmc:/3ds/` and launch it from the Homebrew Launcher.

## How it's built
- All game logic is plain C in `source/`. Only `source/main.c` and `source/vshader.v.pica` are 3DS-specific.
- The CPU lights every vertex: sun, ambient, animated caustics, rim light, specular and underwater fog.
- The GPU projects the vertices, applies textures, alpha-tests the hair, and adds the shine from a second texture unit (a white ramp, or an iridescent one for Pearl).
- Painted parts use the texture combiner: `mix(base colour, paint, paint alpha) × light + shine`. Erasing reveals the base colour, and changing a colour keeps your painting.
- Hair, tail, fins and frills use Verlet physics with rest-shape springs. Collisions with the head (an ellipsoid) and body (spheres) stop hair poking through.
- `host/` runs the same game on a PC with a software renderer that mimics the 3DS GPU. It writes preview images:

```sh
gcc -std=gnu11 -O2 -o host/tt_host host/host_main.c $(ls source/*.c | grep -v main.c) -lm
mkdir -p frames && ./host/tt_host frames && python3 host/compose.py frames
```

## Layout
| File | What it does |
|---|---|
| `source/mermaid.c` | Body, heads, hair locks, tail, fins, frills, crowns, poses and physics setup |
| `source/look.c` | The customisation settings, defaults, and save/load (including old saves) |
| `source/paint.c` | Brushes, flood fill, undo, and the starting designs for every paintable part |
| `source/tex.c` | Procedural textures (hair designs, scalp, sand, bubbles, pearls, shine ramp) |
| `source/r3d.c` | 3D triangle lists, materials, finishes, sorting, lighting |
| `source/physics.c` | Verlet chains with springs, flutter and collisions |
| `source/world.c` | The grotto |
| `source/ocean.c` | The open ocean: terrain, regions, kelp, coral, fish, pearls, map |
| `source/game.c` | Modes, camera and the touch-screen studio |
| `source/custom.c` | Loads and skins the imported model, and runs its hair chains |
| `tools/import_model.py` | Converts a .glb into `data/custom_model.bin` |
| `source/main.c` | 3DS renderer (citro3d + citro2d), input, keyboard |
| `meta/` | Icon, banner, banner jingle and CIA settings |

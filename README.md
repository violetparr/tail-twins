# Tail Twins 🧜‍♀️🧜‍♀️

A 3D homebrew game for the Nintendo 3DS about two mermaid princess sisters, Coral and Pearl.

**Build 0.2: the dressing grotto and painting studio**
- **3D mermaids with doll-like proportions:** slim waist, long neck, shell top.
- **Painted heads:** the face is a painted texture, and a painted scalp forms the hair base.
- **Hair as flat textured hair cards** that grow from the scalp and sway with real-time physics.
  - **Styles:** Loose, Ponytail, Pigtails, Swept.
  - **Hair textures:** Silk, Waves, Curls, Braids.
  - You can also set colour, tip colour, length and how much it floats.
- **Painting studio on the touch screen.** Paint the **face**, the **tail** and the **fins** with the stylus. Every stroke appears live on the 3D model.
  - **Tools:** Pen, Airbrush, Fill, Erase (back to the base colour), Pick, Mirror (symmetry), Undo, Clear, and a *Design* button that cycles starting designs.
  - **Face designs:** Doll, Glam, Sweet, Blank.
  - **Tail designs:** Scales, Ombre, Chevron, Glitter.
  - **Fin designs:** Rays, Lace, Ombre.
- **Style tab:** skin tone, tail / accent / fin colours, fin shape and size, and a crown (tiara, pearls, starfish clip) in six metals.
- **Grotto:** a giant clam vanity, coral, kelp, light shafts, caustics, bubbles, and stereoscopic 3D.
- **Swim test:** take her for a swim around the grotto. The open ocean comes in the next build.
- Everything saves automatically to `sdmc:/3ds/TailTwins/`.

## Controls
| | |
|---|---|
| Circle Pad | Studio: orbit the camera · Swimming: steer and dive |
| D-Pad up/down | Zoom |
| L / R | Switch twin |
| A | Studio → swim test · while swimming, hold to swim |
| B | Back to the studio |
| X | Undo the last paint stroke |
| Tap the selected twin's name | Rename her |
| START | Save and quit |

The camera frames whatever you are painting: the face, the tail or the fin.

## Install with a QR code (FBI)
Every push to `main` builds the game on GitHub and publishes a release with `TailTwins.cia`, `TailTwins.3dsx` and `qr.png`.
On the 3DS, open **FBI → Remote Install → Scan QR Code** and scan `qr.png` from the latest release.
The QR code always installs the newest build.

## Install with FTPD (quick playtesting)
Copy `TailTwins.3dsx` to `sdmc:/3ds/` and launch it from the Homebrew Launcher.

## How it's built
- All game logic is plain C in `source/`. Only `source/main.c` and `source/vshader.v.pica` are 3DS-specific.
- The CPU lights every vertex: sun, ambient, animated caustics and underwater fog.
- The GPU then projects the vertices, applies textures and alpha-tests the hair cards.
- Painted parts use a two-stage texture combiner: `mix(base colour, paint, paint alpha) × light`. Erasing therefore reveals the base colour, and changing the tail colour keeps your painting.
- `host/` runs the same game on a PC with a software renderer that mimics the 3DS GPU. It writes preview images:

```sh
gcc -std=gnu11 -O2 -o host/tt_host host/host_main.c $(ls source/*.c | grep -v main.c) -lm
mkdir -p frames && ./host/tt_host frames && python3 host/compose.py frames
```

## Layout
| File | What it does |
|---|---|
| `source/mermaid.c` | Body, painted head, scalp, hair cards, tail, fins, crowns, poses |
| `source/paint.c` | Brushes, flood fill, undo, and the face/tail/fin starting designs |
| `source/tex.c` | Procedural textures (hair card designs, scalp, sand, bubbles, pearls) |
| `source/r3d.c` | 3D triangle lists, materials, sorting, lighting |
| `source/physics.c` | 3D Verlet chains (hair, tail, fins, kelp) |
| `source/world.c` | The grotto |
| `source/game.c` | Modes, camera and the touch-screen studio |
| `source/main.c` | 3DS renderer (citro3d + citro2d), input, keyboard |
| `meta/` | Icon, banner, banner jingle and CIA settings |

<p align="center"><img src="docs/banner.png" alt="Surfadelic"></p>

# Surfadelic

A sunset surfing game for the Shanling Q2 running [Q2 Pod](https://github.com/DiamondBond/q2-pod).

Carve a glassy wave with the click wheel, launch off the lip, spin, grab, and get barrelled. Ride for points or for distance, catch the golden wave at the end of each set, and fill the stoke meter for a rainbow boost.

<p align="center">
  <img src="docs/golden-wave.png" width="375" alt="Surfing the golden wave at the pier with a full boost meter">
  <img src="docs/new-best.png" width="375" alt="A 405 spin over palm bay as the wave pulses rainbow for a new best score">
</p>

- Two events, score attack and distance: three minutes, then earn extra time by beating the goal
- Four beaches: a pier with a ferris wheel, open water, a palm bay and cliffs
- Pick a babe or a dude, swimwear colours and a board
- Airs, spins, grabs, floaters, cutbacks, barrels and combos
- A top 10 for each event, saved on the card

## Install

1. Turn on USB storage, or put the microSD card in your computer.
2. Download `q2-surfadelic.zip` from the [latest release](../../releases/latest) and unzip it onto the top level of the card, so the card holds a folder called `.surfadelic`. The dot makes it a hidden folder: on Windows it shows as normal, on a Mac press Cmd+Shift+. to see it.
3. Eject the card, go back to the Q2 and open **Library > Games > Surfadelic**.

To update, unzip the new version over the old one. Your scores are in `.surfadelic/userdata` and are kept.

## Play

- **Wheel**: carves on the wave and spins the board in the air. Run down the face and climb again to build speed, then climb steeply off the lip to fly. Stop turning in the air to grab the board.
- **Centre** during a run: boost, when the stoke meter at the bottom is full. Clean tricks, combos and barrels fill it. Press it inside a barrel for the slingshot.
- **Centre** in the menus picks. **Return** or **Play/Pause** pauses a run. On the pause screen, **Previous** and **Next** change the volume.
- **Return** on the main menu leaves the game, and so does holding Return anywhere.

The pause screen also shows the frame rate, which is handy if the game ever feels jerky.

## Build

Needs clang, lld, make, zip, node, ffmpeg, and Debian or Ubuntu's `libc6-dev-mipsel-cross libasound2-dev squashfs-tools`.

    sh tools/sysroot.sh     # once: the Q2's own libraries, from a Q2 Pod release
    make                    # dist/q2-surfadelic.zip
    make check              # compares the game with the browser mockup, frame by frame

The game began as a browser mockup, kept in `tools/mockup.html`. `tools/bake.mjs` makes `assets/art.bin` and `src/art.h` from its code. The surfing is in `src/sim.c`, the picture in `src/scene.c`, the screens in `src/ui.c` and the sound in `src/synth.c`. `tests/play.py` runs the Q2 program under qemu with the pretend panel from `make shim`.

## Licences

The game's code is GPL-3.0 (see `LICENSE`); the start-up code and the way the sound output is opened come from q2-groovebox by way of q2-flappybird. `src/minimp3.h` is CC0. The music, logo and "Wipeout!" lettering belong to the game's owner.

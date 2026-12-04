# Kaats

A ping pong delay that is a ball in a box. *Kaatsen* is Dutch for bouncing a ball off a wall; *weerkaatsen* is what an echo does.

![Kaats](docs/kaats.png)

There are no knobs. The box is the delay:

| | |
|---|---|
| **width of the box** | How far apart the walls are: the stereo spread of the echoes (wide = hard left / right, narrow = nearly mono) and, with the ball's speed, the time between them. The ball crosses the box once per echo, so pushing the walls together makes the echoes come faster, and they slide up in pitch while you do it, like tape. |
| **height of the box** | The feedback. A tall box rings for a long time and the ball bounces high off its floor; a flat one gives a single slap. |
| **the ball's height** | The brightness of the echoes. Sound throws the ball up (every onset is a hit, loud sound holds it in the air) and gravity brings it back, so a tail grows darker as it dies away. |
| **the ball's size** | The mix. |
| **shaking the box** | Knocks the ball off its pace: the echo time wobbles and settles again. |

## Playing it

- **Drag a side wall**: width.
- **Drag the ceiling**: height. A top corner does both.
- **Click inside the box**: a knock. The ball goes towards the click: above it to throw it up (brighter), beside it to push it on or hold it back (the time bends, then recovers).
- **Scroll**: the size of the ball.
- **Drag the plug-in window around**: the ball stays behind, as it would. Jerk the window sideways and the echoes warble; jerk it down and the ball flies up.
- **The four numbers** (width, time, feedback, mix) can be dragged up and down for exact values; shift for fine steps, double-click to put one back.

Each echo leaves one side as the ball reaches that wall: left first, then right. After a hit the ball lines itself up with the echoes it is making.

Four parameters for automation: Width, Height, Speed (crossings of a full-width box per second, 0.5 to 16) and Mix. The time between echoes is width ÷ speed, from 4 ms to 2 s.

## Install

**macOS** (VST3 + Audio Unit, universal):

```sh
brew tap femifleming/tap
brew trust --tap femifleming/tap     # Homebrew 7 and newer
brew install --cask femifleming/tap/kaats
```

Or by hand from the [latest release](https://github.com/femifleming/kaats/releases/latest):

| | file | goes in |
|---|---|---|
| macOS | `Kaats.vst3`, `Kaats.component` | `~/Library/Audio/Plug-Ins/VST3`, `~/Library/Audio/Plug-Ins/Components` |
| Windows | `Kaats.vst3` | `C:\Program Files\Common Files\VST3` |
| Linux | `Kaats.vst3` | `~/.vst3` |

The macOS build is signed ad hoc, not notarised. The cask clears the download quarantine for you; by hand it is `xattr -dr com.apple.quarantine <file>`.

## Build

```sh
git clone --recursive https://github.com/femifleming/kaats
cd kaats
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --target Kaats_All KaatsTest
./build/KaatsTest_artefacts/Release/KaatsTest        # the offline tests
```

Needs CMake 3.22 and a C++20 compiler; on Linux also the usual JUCE packages (see `.github/workflows/build.yml`). Every push is built and tested on macOS, Windows and Linux, and each build is run through [pluginval](https://github.com/Tracktion/pluginval) at its strictest level (the Audio Unit also through `auval`).

The source is small: `Source/Engine.h` is the delay and the ball (plain C++), `PluginProcessor` the plug-in around it, `PluginEditor` the box.

## Licence

AGPL-3.0 (see LICENSE). Built with [JUCE](https://juce.com), used under the AGPL.

What was asked for while it was made: [REQUESTS.md](REQUESTS.md).

<p align="center">
  <img src="docs/images/fallout-pencil-hero.png" alt="Fallout Pencil, beta. The classics on iPad Pro, made for Apple Pencil Pro.">
</p>

<p align="center">
  Play <b>Fallout</b> and <b>Fallout 2</b> on an iPad Pro, with controls designed around <b>Apple Pencil Pro</b>.
</p>

<h3 align="center">
  <a href="https://github.com/mateolutze/fallout2-ce-ipad/releases">Download the beta</a>
  &nbsp;·&nbsp;
  <a href="#installation">Install it</a>
  &nbsp;·&nbsp;
  <a href="#controls">Controls</a>
  &nbsp;·&nbsp;
  <a href="#reporting-problems">Report a problem</a>
</h3>

> [!IMPORTANT]
> **You need your own copy of the games.** This free fan project does not come with them, and has nothing to do with the companies that own them.
>
> It is a **modified version** of [Fallout 2 Community Edition](https://github.com/fallout2-ce/fallout2-ce). The original project did not make these changes and does not support them, so please report problems here and not there.

## Why Pencil

Fallout was made for a mouse, and shows a lot when the cursor rests on something. A finger cannot do that. Pencil can, by hovering above the screen.

- **Hover to look first.** See hit chances, move costs and what you can do before you touch anything.
- **The cursor knows what you mean.** Tap the ground to walk, tap a person to talk, tap a thing to use it.
- **Squeeze for everything else.** A wheel opens around the tip with attacks, skills, your inventory and more.
- **For either hand.** The wheel is mirrored for left-handed players, and information shows up where your hand does not cover it.
- **Sharp on both sizes.** The 11-inch and the 13-inch iPad Pro each get resolutions that fit their pixels.
- **Easy to set up.** Choose the folder of your game on the iPad, and the app copies what it needs. For the first Fallout, it also gets the mod that makes it run.

## Controls

<p align="center">
  <img src="docs/images/fallout-pencil-controls.png" width="800" alt="Hover to see what you can do, tap to walk, talk and use, hold to open the menu, squeeze for the action wheel, double tap to swap hands, and drag the map with your fingers.">
</p>

| Pencil | What it does |
| --- | --- |
| Hover | Moves the cursor. Rest it on something to see hit chances, move costs, and what you can do with it |
| Tap the ground | Walks there |
| Tap a person or a thing | Talks to them, picks it up, opens it, uses it |
| Hold and slide | Opens the menu of a person or a thing. Slide to what you want and let go |
| Squeeze | Opens the action wheel around the tip. Tap an action, or keep squeezing, slide over it and let go |
| Double tap | Switches between the items in your hands |

| Fingers | What they do |
| --- | --- |
| Drag | Moves the map, also the one of the world |
| Tap | Presses buttons |
| Tap with two fingers | Gets back to your character |

A hand that rests on the screen next to Pencil does nothing.

**In the inventory**, drag an item to move it, tap it to look at it, and hold it for its menu.

**In combat** every tap can cost action points, so there you choose on the action wheel whether to move, attack, or use something.

## Settings

Tap **PENCIL** in the corner of the main menu, or in the options of a running game.

| Setting | Choices |
| --- | --- |
| Pencil hand | Left or right |
| iPad Pro | Automatic, 11-inch or 13-inch |
| Picture | Large and easy to read, or smaller with more of the map |
| Cursor | *Smart* finds out from what you tap whether to walk or to use it. With *classic* you choose between the two yourself, like with the right mouse button in the original |
| Squeeze | Opens the action wheel, or switches to the next cursor |
| Steady hand | How much the cursor makes up for a hand that is not perfectly still |
| Haptics | On or off |

## Installation

**You need**

- an iPad Pro with M4 or M5, and Apple Pencil Pro
- iPadOS 17.5 or later
- your own copy of [Fallout 2](https://www.gog.com/game/fallout_2), even if you only want to play the first Fallout
- a computer, to put the app and the games on the iPad

**1. Install the app**

1. Download `FalloutPencil.ipa` from the [releases](https://github.com/mateolutze/fallout2-ce-ipad/releases).
2. Connect the iPad to your computer, and install the file with [Sideloadly](https://sideloadly.io/) or [AltStore](https://altstore.io/). They ask for an Apple Account, and a free one is enough.
3. On the iPad, open Settings, *General*, *VPN & Device Management*, tap your account and trust it.
4. Open Settings, *Privacy & Security*, scroll all the way down, and turn on *Developer Mode*. The iPad restarts. The switch is only there once the app is installed.

**2. Add Fallout 2**

1. Install the game on a computer, and copy its folder to a USB-C drive or to iCloud Drive. If you compress it for that, open the zip file in the Files app first.
2. Start Fallout Pencil, tap **Choose Fallout 2 folder**, and choose the folder that has `master.dat` in it.

**3. Add the first Fallout, if you have it**

1. Copy the folder of [the first Fallout](https://www.gog.com/game/fallout) to the drive too.
2. In the app, tap **Add the first Fallout** and choose that folder.

It runs inside Fallout 2 with the help of [Fallout Et Tu](https://github.com/rotators/Fo1in2), a mod by Rotators. The app downloads it from its official page, which is about 410 MB, and sets it up. If you already have it set up on your computer, inside the Fallout 2 folder, the app brings it over together with Fallout 2.

### Updating, and the 7 days

With a free Apple Account, the app stops opening after 7 days. That is a rule of Apple for all apps that are installed this way.

Install the app again to get another 7 days, or a newer version. **Do not delete the old one first**, and use the same Apple Account. Your games and saves stay that way. Deleting the app deletes them too.

## If something goes wrong

| Problem | What to do |
| --- | --- |
| There is no *Developer Mode* in Settings | Install the app first, then close Settings and open it again |
| Pencil takes a screenshot or opens a Quick Note near the bottom corners | Turn off both corners in Settings, *Apple Pencil* |
| Nothing happens when you squeeze | In Settings, *Apple Pencil*, the squeeze must not be off or set to a shortcut |
| The app says that files are still in iCloud | In the Files app, touch and hold the folder of the game, and choose *Download Now* |
| The app does not open anymore | The 7 days are over. Install it again on top of the old one |

## About the beta

The app has been played on a real 13-inch iPad Pro with Apple Pencil Pro. The 11-inch version has only been tried in a simulator so far, so reports from its owners are very welcome.

Trading, long conversations and the later parts of the games have not been tested much with Pencil. Save often, and in more than one slot.

### Reporting problems

Please open an [issue](https://github.com/mateolutze/fallout2-ce-ipad/issues) and tell us which iPad you have, which of the two games you were playing, and what happened.

Attach the file `debug.log` if you can. It is in the Files app under *On My iPad*, *Fallout Pencil*, next to the game files. For the first Fallout, it is in the folder `fallout1in2`. Do not attach files of the games themselves.

## Trying it without an iPad

The Pencil controls also work with a mouse, if you [build the project](CONTRIBUTING.md) for your computer. Start the game with `"[pencil]simulate_with_mouse=1"` to make moving the mouse hover, the left button the tip, the right button a squeeze, and the middle button a double tap. On Windows, [Try Pencil controls.bat](os/windows/pencil) does this, and finds Fallout 2 by itself if it comes from GOG or Steam.

## Credits and license

- Fallout Pencil is made by [mateolutze](https://github.com/mateolutze) with the help of Claude, an AI by Anthropic.
- [Fallout 2 Community Edition](https://github.com/fallout2-ce/fallout2-ce) is the engine that all of this stands on, by Alexander Batalov and its many contributors. Its own documentation is [here](docs/fallout2-ce.md).
- [Fallout Et Tu](https://github.com/rotators/Fo1in2) by Rotators brings the first Fallout to the engine of the second.
- [Third-party licenses](THIRD_PARTY_LICENSES.txt)

The code is available under the [Sustainable Use License](LICENSE.md), like the original project. In short, you can use, change and share it for free, but not sell it.

Fallout is a trademark of its owner. This project is not affiliated with or endorsed by Bethesda, Interplay, Apple, or anyone else named here.

# Vice City Casino for GTA VI

![Vice City Casino: blackjack, roulette and slots you really sit down at](media/banner.jpg)

The Vice City Casino has no rooms of its own. This story mode mod opens its doors: inside is a hall built from scratch, with
a lit dome, a car on a podium, a bar, dealers and guests, and games you play **at the table**. Cards, chips, reels, the
wheel and the ball are real objects in the world, not a menu.

*The pictures on this page are 3D renders of the hall's own model, not in-game screenshots. In the game the light looks
different, and the car on the podium is one of the game's.*

> **Test build.** Version 0.6 passes its tests outside the game. Its newest parts (seats, light, wind, sharper pictures)
> have not been checked in the real game yet.

## The games

| | |
|---|---|
| ![Blackjack table](media/blackjack.jpg) | ![Roulette table](media/roulette.jpg) |
| **Blackjack**, two tables. One deck, shuffled before every hand. The dealer stands on 17, blackjack pays 3 to 2. | **Roulette**, single zero: numbers, dozens, red or black, odd or even, low or high. |
| ![Slot machines](media/slots.jpg) | ![The bar](media/bar.jpg) |
| **Slots**, ten machines, two of them taken by guests. Pull the lever, three reels turn. | **The hall**: a bar with a bartender, up to eight guests, 30 lamps. |

| Game | Comes back over time |
|---|---|
| Slots | 94.75% |
| Blackjack | about 99% with sound play |
| Roulette | 97.30% |

You bet play money, unless you switch that off: then it is your character's own in-game cash. It never has anything to do
with real money.

## Keys

| | Keyboard | Pad |
|---|---|---|
| Enter, leave, sit down | U | RB + A |
| Blackjack | Enter deal or card, Space stand, C double, Up / Down bet, Q other view, Backspace stand up | A, Y, X, D-pad, LB, B |
| Roulette | Arrows choose, Enter lay a chip, Space spin, C clear, Q / E value of a chip, Backspace leave | D-pad, A, Y, X, LB / RB, B |
| Slots | Enter pull, Up / Down bet, Q other view, Backspace leave | A, D-pad, LB, B |

Everything else is in the [Kerosene](https://github.com/ACDevkit/Kerosene) menu, under **F4 > Addons > Casino**: go to the
casino, bet limits, lighting, brightness, lamp strength, colour, guests on or off, and seat height.

## What you need

- Your own copy of GTA VI, Xbox Series build 1.0.2.1, **offline story mode only**, on a layer such as VODKA (the only one tried)
- [ViceHook](https://github.com/0x000NULL/vicehook) 0.27.0 or newer, and Kerosene 0.13.5 or newer

## There is no ready-made download

You build the casino yourself, from your own game. The playing cards are drawn from the game's own card sheet, and the hall
is packed with the help of another maker's map, so the finished files are not for sharing. This repository holds the code only.

You also need Windows, the Visual Studio 2022 Build Tools for C++, Python 3, and:

- [vicerpf](https://github.com/0x000NULL/vicerpf) 0.17.0, and the `names.txt` it makes (`vicerpf names build`)
- [Ace King Interior](https://www.gta5-mods.com/maps/mlo-ace-king-interior-sp-fivem) by MrBrown1999: the `stream` folder of its FiveM version. It is only used as a container and as a pattern; none of its rooms are in the casino
- From [vinish.dev](https://vinish.dev/free-3d-models/), as `.glb` in one folder: `blackjack-table`, `roulette-table`, `slot-machine`, `casino-cashier-cage`

Then, in PowerShell, with your own paths:

```powershell
$v = 'C:\tools\vicerpf.exe'; $n = 'C:\tools\names.txt'; $game = 'C:\Games\GTA6'; $a = 'C:\tools\aceking\stream'; $m = 'C:\tools\models'
.\build.cmd                                                   # the mod, and all its tests
python hall\make_textures.py $m                               # the pictures of the hall
python hall\build_hall.py $v $game $n $a $m out\hall          # the hall
& $v gta5 addon-map $a --game $game --name aceking --at=-120,3107,400 -o out\template
python props\build_pack.py $v $game $n out\template\own\rpf\pack\v\v.rpf $m out\pieces   # cards, wheel, reels
```

None of this changes the game. To install, close the game first:

```powershell
powershell -ExecutionPolicy Bypass -File .\install.ps1 -Mods 'C:\VODKA\mods' -Game $game -Vicerpf $v -NameList $n
```

It also puts vicerpf's mod loader in your mods folder if it isn't there. The loader turns off the game's check on changed game
files. `uninstall.ps1`, with the same parameters, takes the casino out again; your other mods stay.

## Good to know

- **Leave the casino before you save or uninstall.** The hall hangs 400 metres above the real casino, out of sight. The mod catches you if you load a save made inside, but without the mod you would fall.
- When you go in, it takes a few seconds until everything stands in its place.
- The first time somebody sits down they may shift once or twice: the mod measures where they really sit and corrects it.
- Only one map with the pack name `v` can be installed at a time. The installer stops if another one is there.

## How it is made

| Folder | What is in it |
|---|---|
| `src/` | The mod. `games.h` has the rules and odds, `live.h` the blackjack table, `machines.h` slots and roulette, `arms.h` hands that reach for the cards, `room.h` everything that stands in the hall |
| `hall/` | The hall: `hall.py` is its shape, `surfaces.ps1` draws carpet, marble and walls, `build_hall.py` turns it into a building of the game |
| `props/`, `cards/` | The loose objects: cards, wheel, ball, reels, levers |

`build.cmd` also plays the whole mod in a stand-in world: hundreds of rounds, loading a save in the middle of a spin, falling
out of the hall. It doesn't need the game.

## Credits and licence

- Code: MIT, see [LICENSE](LICENSE). Parts by others: [THIRD-PARTY-NOTICES.txt](THIRD-PARTY-NOTICES.txt).
- The tables, slot machine and cashier cage in the pictures: by [vinish.dev](https://vinish.dev/free-3d-models/), CC BY 4.0, changed.
- The code was written with [Claude Code](https://claude.com/claude-code).

Not affiliated with Rockstar Games or Take-Two.

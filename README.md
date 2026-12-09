# Qounters Qounts

Extra qounters for [Qounters++](https://github.com/Metalit/Qounters) on Beat Saber **1.40.8** (Quest).

| Qounter | Kind | What it shows |
| --- | --- | --- |
| **BeatLeader Map Rank** | Text source | Your projected leaderboard rank on the current map (BeatLeader **ranked** maps only, blank otherwise). Updates every 10 hits, misses or bad cuts (configurable). A green ▲ means you are above your best rank on that map, a red ▼ means you are below it. Set your BeatLeader player ID in the source options to get the arrows. |
| **Session Play Time** | Text source | Time spent inside levels since the game was launched. Pauses and menus are not counted. |
| **Map Object Graph** | Premade | Smoothed stacked graph of the map's objects over time: walls (light grey), blue notes, red notes, bombs (black). Colours, size, time buckets, smoothing and line width are configurable. |

All three are available as templates under **Qounters Qounts** in the Qounters++ editor, or you can pick the sources and premade on any component.

## How the rank is worked out

When a ranked map starts, the mod downloads the map's BeatLeader leaderboard (`/leaderboard/{id}/scoregraph`). Every N note events it works out the pp of your current accuracy with your modifiers, and counts how many other players have more pp. Your best rank is where your existing score sits on the same list.

## Building

You need [qpm](https://github.com/QuestPackageManager/QPM.CLI), CMake and Ninja.

```bash
qpm restore
```

```bash
qpm ndk resolve -d
```

```bash
qpm s qmod
```

This writes `QountersQounts.qmod`. `scripts/fetch-qounters.sh` downloads the Qounters++ 1.1.5 headers and library from its GitHub release, because the qpm package for that version has a broken library link.

## CI

- `ci.yml`: checks the JSON and shell scripts, builds the mod, checks that every Qounters++/MetaCore/BSML symbol it uses exists, and packages the qmod.
- `build-qmod.yml`: builds the `.qmod` on `main`, on `v*` tags and on manual runs, and uploads it as an artifact. On a tag, it also attaches the qmod to the GitHub release.

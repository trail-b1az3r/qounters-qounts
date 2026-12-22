# Qounters Qounts

Extra qounters for [Qounters++](https://github.com/Metalit/Qounters) on Beat Saber **1.40.8** (Quest).

| Qounter | Kind | What it shows |
| --- | --- | --- |
| **PP** | Template | Your live PP on BeatLeader, ScoreSaber and HighSaber, each with its logo. Leaderboards can be left out, or hidden on maps they don't rank. |
| **HighSaber PP** | Text source | The HighSaber value on its own. |
| **BeatLeader Map Rank** | Text source | Your projected leaderboard rank on the current map, next to the rank of your existing best score: `#123 ▲ (best #150)`. **Ranked** maps only, blank otherwise. Updates every 10 hits, misses or bad cuts (configurable). A green ▲ means you are above your best rank, a red ▼ means you are below it. |
| **ScoreSaber Map Rank** | Text source | The same for ScoreSaber. |
| **Session Play Time** | Text source | Time spent inside levels since the game was launched. Pauses and menus are not counted. |
| **Map Object Graph** | Premade | Smoothed stacked graph of the map's objects over time: walls (light grey), blue notes, red notes, bombs (black). A bar moves along it to show where you are in the song. Colours, size, time buckets, smoothing and line width are configurable. |

All of them are available as templates under **Qounters Qounts** in the Qounters++ editor, or you can pick the sources and premade on any component. The rank templates include the leaderboard's logo; if you added a rank qounter before 0.2.0, create it again from the template to get it.

## How the rank is worked out

**BeatLeader:** the mod downloads the map's whole leaderboard and reads how much pp each accuracy is worth from the scores on it, using scores with the same modifiers as you. There is no pp formula in the mod, so it follows whatever pp version BeatLeader's server is using. Your existing rank comes from your BeatLeader player ID if you set it in the source options, otherwise from the score matching your local best.

**ScoreSaber:** your current accuracy is projected to a full score, and its place is searched for on the leaderboard. Your existing rank comes from your local best score.

Before the first update the rank shows as `#-`. A `~` marks an estimate: your best score isn't on the leaderboard, or too few people used your modifiers.

**HighSaber PP** comes from the HighSaber mod (0.0.1-dev.private.r4 or newer), which gets it from the server the headset is linked to. Without the mod, HighSaber's row stays hidden. While the map is loading or still being rated, it shows `... PP`.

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

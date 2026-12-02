# Wave Smoother

A Geode mod for Geometry Dash that evens out uneven **wave spam**. If your clicks are close to a steady rhythm but a bit sloppy, the mod nudges them onto the rhythm it detects.

> **For fun and practice only.** This mod changes the timing of your inputs. Do not use it for legit completions, records, Demon List or leaderboards. A watermark is shown in-game while it is enabled, and if smoothing changed any click during an attempt, the level completion is marked as a test run so it is not saved as a legit completion.

## How it works

- Hooks the jump button (press and release) and only acts while the player is a **wave**.
- Remembers your last few clicks. If their intervals are similar, it treats that as spam and works out the rhythm.
- A click is only ever **delayed** (never moved earlier, the mod cannot see the future), by at most the "Max delay" setting, so it lands on the rhythm. Releases are moved the same way so the hold length stays steady.
- It only looks at **your click timing**. It does not read the level, spikes or walls, so it cannot play for you.

Because it can only delay, a bigger "Max delay" means stronger smoothing but more input lag.

## Settings

| Setting | What it does |
|---|---|
| Enabled | Turns smoothing and the watermark on or off |
| Smoothing strength | 0 = no change, 1 = fully pulled onto the rhythm |
| Detection window | How many recent clicks are used to detect the rhythm |
| Rhythm tolerance (%) | How uneven clicks may be and still count as spam |
| Max click interval (ms) | Slower clicking than this is not treated as spam |
| Max delay (ms) | Largest delay the mod may add to a click or release |

## Platforms

Built for **Android** (32 and 64 bit), Geometry Dash **2.2081**, Geode **v5.8.2**. Desktop builds can be enabled in `.github/workflows/build.yml`.

## Building (GitHub Actions, no PC needed)

1. Create a GitHub repository and upload all files from this folder.
2. Open the **Actions** tab, pick **Build Geode Mod** and press **Run workflow** (it also runs on every push).
3. When it finishes, open the run and download **Build Output**. Inside is the `.geode` file.
4. Put the `.geode` file into the `geode/mods` folder of the Geode Android launcher, or install it from the mod list in the launcher.

Before the first build, edit `mod.json`: change `id`, `developer` and `repository` to your own.

## Building locally

Install the [Geode SDK and CLI](https://docs.geode-sdk.org/getting-started/), then:

```
geode build
```

## License

Pick a license for your repository (for example MIT) and add a `LICENSE` file.

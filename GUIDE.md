# PTFRandomizer 1.9 RC2

Get a different theme when you turn on your PSP or return to the home menu. Each theme gets a turn before the next shuffle. Your installed theme stays untouched.

[First installation](https://github.com/Lolight2/PTFRandomizer/releases/download/v1.9-rc2/PTFRandomizer-1.9-rc2.zip) · [Update and keep my settings](https://github.com/Lolight2/PTFRandomizer/releases/download/v1.9-rc2/PTFRandomizer-1.9-rc2-update.zip)

**Keep CXMB disabled.** If PTFRandomizer detects CXMB, it skips the theme change. Running both plugins can still cause crashes.

Use themes you trust. Before you start, back up your settings and favorite theme, and make sure you know how to open your custom firmware’s recovery menu.

## Updating

1. Back up your `seplugins/PTFRandomizer` folder and plugin list.
2. Replace only `seplugins/PTFRandomizer/PTFRandomizer.prx` with the file from the update ZIP. This keeps your settings, themes and place in the shuffle.
3. On PSP Go, replace both copies if you have two, and keep just one enabled.
4. Restart your PSP. You can leave your themes in `PSP/THEME`.

### PSP Go

Your themes can stay in `PSP/THEME` on either drive or both. If your settings are already on one drive, leave them there.

- If both drives have `PTFRandomizer.ini`, the internal one takes priority. To keep your card settings, back up both folders and copy your preferred settings to the internal folder before restarting.
- Your place in the shuffle is saved in `last_theme.txt` alongside your settings. If only the other drive has that file, leave it there. The plugin can pick up where you left off and save your next choice beside your settings.
- If you have two different `last_theme.txt` files, back up both and put the one you want to keep beside the settings file you use.

Keep the card inserted if it holds your settings or themes.

## First installation

1. Turn off CXMB if you use it. Open the full installation ZIP and copy the `seplugins` folder to your Memory Stick or PSP Go’s internal storage, alongside the `PSP` folder.
2. Put your `.ptf` files directly in `PSP/THEME`. Move any themes you want to skip into a subfolder.
3. Before enabling the plugin, choose one of your themes under **Settings > Theme Settings > Theme** and apply it once.
4. In your custom firmware's plugin manager, enable one copy of PTFRandomizer for **VSH** (the home menu). Restart your PSP.

### Manual installation

If your firmware uses a plugin list, add one of the following lines and keep your other entries.

For a classic `seplugins/vsh.txt` list, use

```text
ms0:/seplugins/PTFRandomizer/PTFRandomizer.prx 1
```

For an ARK `PLUGINS.TXT` list, use

```text
vsh, ms0:/seplugins/PTFRandomizer/PTFRandomizer.prx, on
```

Use `ef0:` in that entry if you installed the plugin on PSP Go internal storage. Either installation can scan both locations.

## Storage and themes

Keep your `.ptf` files in `PSP/THEME`. Leave enough free space on the drive with your settings for two copies of your largest theme and a small progress file. The plugin creates these files for you.

The home menu may need to load artwork again. If it’s using your Memory Stick, keep the card inserted and avoid USB mode. Turn off your PSP before removing the card. To choose a theme yourself, disable the plugin and restart first.

## Settings

Edit `PTFRandomizer.ini`. Use `1` for on and `0` for off.

| Setting | Default | What it does |
| --- | --- | --- |
| ChangeOnBoot | 1 | Change the theme at startup. |
| ChangeOnGameReturn | 1 | Change the theme when you return from a game. |
| ShuffleMode | 1 | Give each file a turn before starting over. Set to 0 for a random pick each time. |
| AvoidImmediateRepeat | 1 | Avoid picking the same file twice in a row when there are alternatives. |
| ScanMS0 | 1 | Include themes on the Memory Stick. |
| ScanEF0 | 1 | Include themes on PSP Go internal storage. |
| Log | 0 | Save troubleshooting details in `PTFRandomizer.log` beside your settings. |

You can keep your old settings file. Any missing options use the defaults above. Some PSPs treat a restart like returning from a game. Leave both change options on if you want a new theme every time. Turn both off to use your installed theme.

Each file gets a turn, so duplicate themes can appear twice in a row. New themes may join the next round. Keep the latest copy of `last_theme.txt` when you sync so you don’t lose your place.

## Troubleshooting

- **My installed theme appears.** Check that CXMB is off, PTFRandomizer is enabled for the home menu and you’ve applied a theme once. Check your free space, then restart. If you need a log, set `Log=1` temporarily and switch it back to `0` afterwards.
- **A theme gets skipped.** Try a shorter filename and check that the file is a complete `.ptf` between 320 bytes and 4 MiB. The plugin tries another theme if it spots a problem. Move any suspect theme out of `PSP/THEME`.
- **Startup was interrupted.** You may see your installed theme on the next start. The plugin can skip the last theme it tried until you replace it with a fresh copy that has different contents or follow the reset steps below.
- **The PSP has trouble starting.** Use your custom firmware's recovery menu to disable the plugin. Check that CXMB is off. Remove any suspect theme before trying again.
- **The theme still won’t change.** Disable the plugin, restart and back up the plugin folder. Move `P19.A`, `P19.B` and `P19.idx` out of that folder together. Leave `last_theme.txt`, `PTFRandomizer.ini` and everything else in place. Enable the plugin again and restart.

## Removing the plugin

Disable PTFRandomizer and restart to see your installed theme again. Back up the plugin folder before removing it.

## Compatibility

PTFRandomizer is designed for standard `.ptf` themes on PSPs running 6.60 or 6.61 custom firmware. It skips the change if it doesn’t recognize the home menu. CXMB and `.ctf` themes are unsupported.

## Thanks

Thanks to u/Gabriel55ita on Reddit for suggesting that themes load from the Memory Stick.

## License

GNU GPLv3 or later (GPL-3.0-or-later). See [LICENSE](LICENSE). Earlier releases retain their original license.

# PTFRandomizer 1.9 RC1

Shuffle your PSP themes at startup and when you return to the home menu (XMB). Each usable theme gets a turn before the next shuffle. Themes load from your Memory Stick or your PSP Go’s internal storage, leaving your installed theme untouched.

[Full installation](https://github.com/Lolight2/PTFRandomizer/releases/download/v1.9-rc1/PTFRandomizer-1.9-rc1.zip) · [PRX-only update](https://github.com/Lolight2/PTFRandomizer/releases/download/v1.9-rc1/PTFRandomizer-1.9-rc1-update.zip)

**Keep CXMB disabled. Using both plugins can cause startup crashes.** Use trusted PTF files. Back up your settings and favorite theme, and check how to open your custom firmware's recovery menu before installing.

## Updating

1. Back up `seplugins/PTFRandomizer` and your plugin list. On PSP Go, read the storage notes below first.
2. Copy the `seplugins` folder from the **update ZIP** to the same drive. Only `seplugins/PTFRandomizer/PTFRandomizer.prx` should be replaced. If you have the full installation ZIP, copy only that PRX.
3. Keep your existing VSH entry, `PTFRandomizer.ini`, `last_theme.txt` and themes. Restart the PSP. There is no need to reapply an installed PTF.

### PSP Go

On **PSP Go**, the plugin uses `PTFRandomizer.ini` on internal storage first. If your only settings file is on the Memory Stick, it keeps using that file. Skip the sample settings file when updating.

- If the plugin is installed on both drives, replace both copies of `PTFRandomizer.prx` but enable only one.
- If both drives have `PTFRandomizer.ini`, the internal one takes priority. To keep your card settings, back up both folders and copy your preferred settings to the internal folder before restarting.
- Your place in the shuffle is saved in `last_theme.txt` alongside your settings. If only the other drive has that file, leave it there. The plugin can pick up where you left off and save your next choice beside your settings.
- If you have two different `last_theme.txt` files, back up both and put the one you want to keep beside the settings file you use.

Keep the card inserted if it holds your settings or themes. Themes can stay in `PSP/THEME` on either drive or both. Restart the PSP when you finish updating.

## First installation

1. Disable CXMB and copy the `seplugins` folder from the ZIP to the root of your Memory Stick or PSP Go internal storage.
2. Put your `.ptf` files directly in `PSP/THEME`. Move any themes you want to skip into a subfolder.
3. With the plugin still disabled, apply a PTF once under **Settings > Theme Settings > Theme**.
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

Use complete PTF files between 320 bytes and 4 MiB. The full path, including the drive and filename, must fit in 255 bytes. Leave room beside the settings file for two copies of the largest theme and a small index. The standard installation uses `P19.A`, `P19.B` and `P19.idx`. The plugin creates them as needed. Keep your collection in `PSP/THEME`.

The menu may read artwork throughout the session. Keep the card inserted and avoid USB mode while the XMB is using it. Turn the PSP off before removing the card. To apply a different installed theme manually, disable the plugin and restart first.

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

Older INIs still work. Missing switches use the defaults above. Some firmware reports a restart as a game exit. Leave both change options enabled to rotate in either case. If one is off, a skipped start can reuse the previous working copy. Turning both off leaves the installed theme in use.

Each path gets a turn, so two copies of the same theme can appear back to back. New themes may join the next round. Keep `last_theme.txt` writable and avoid restoring an older copy during sync.

## Troubleshooting

- **A file is missing or damaged.** The plugin tries another theme if it finds a problem. Some damaged images can still get through. Move any suspect theme out of `PSP/THEME`.
- **The installed theme appears.** If the plugin cannot prepare a usable copy, it leaves your shuffle position alone. Check free space, the VSH entry and that you have applied a PTF once. If needed, set `Log=1` temporarily, then return it to `0`.
- **Startup was interrupted.** The next start may use the installed theme. The plugin remembers the most recent unconfirmed selection and skips it until the file contents change or you reset the working files.
- **The PSP has trouble starting.** Use your custom firmware's recovery menu to disable the plugin. Check that CXMB is off. Remove any suspect theme before trying again.
- **Rotation stays stuck.** Disable the plugin, restart and back up the plugin folder. Move the plugin's `P19.A`, `P19.B` and `P19.idx` together out of the standard plugin folder. Preserve `last_theme.txt` and your INI. Leave unfamiliar files alone. Re-enable the plugin and restart.

## Removing the plugin

Disable PTFRandomizer and restart to see your installed theme again. Back up the plugin folder before removing it.

## Compatibility

Use standard PSP `.ptf` files on custom firmware. Version 1.9 RC1 checks for the 6.60 and 6.61 menu layouts and skips unrecognized layouts. It was tested on a PSP-3000 with ARK 6.60 across two restarts and a return from an app. Other models have not yet been confirmed on hardware for this version. Keep CXMB disabled.

## Development

Build with PSPDEV on your PATH using `make dist` in a clean source tree. On Windows, `BUILD.bat` uses Docker and the PSPDEV image. Outputs go to `dist` and `PSP_ROOT/seplugins/PTFRandomizer`.

For the optional tests, use Linux with a current C compiler, Python 3 and Unicorn 2.1. Keep PSPDEV tools including `psp-nm` and `psp-objdump` on your PATH. After building, run

```sh
cc -std=c11 -O2 -Wall -Wextra -Werror tests/test.c -o /tmp/ptf-test
/tmp/ptf-test
python3 tests/psp_smoke.py PTFRandomizer.elf
```

These tests run on your computer without connecting a PSP.

## Thanks

Thanks to u/Gabriel55ita on Reddit for suggesting that themes load from the Memory Stick.

## License

MIT License. See [LICENSE](LICENSE).

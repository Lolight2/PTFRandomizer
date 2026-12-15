# PTFRandomizer 1.8 RC2

PTF Randomizer changes your PSP theme when you turn on the system or return from a game. By default, each `.ptf` file gets a turn before the next shuffle.

**Keep CXMB disabled. Using both plugins can cause startup crashes.**

PTFRandomizer writes themes to the PSP's internal storage (`flash1`). Frequent changes add wear. Damaged themes, faulty storage or a power loss during a change can corrupt data or prevent startup. Back up your settings and favorite theme, and check how to open your custom firmware's recovery menu before installing.

## Updating

Back up your plugin folder and replace only `PTFRandomizer.prx`. Keep your settings, shuffle history and themes where they are. Restart your PSP after updating. On PSP Go, check the notes below first.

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
3. On your PSP, apply a custom theme under **Settings > Theme Settings > Theme**.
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

Each file gets a turn, so two copies of the same theme can appear back to back. New themes may join the next round. Keep `last_theme.txt` writable and avoid restoring an older copy when you sync.

## Troubleshooting

- **The theme stays the same.** Check that the plugin is enabled for VSH, your files are in `PSP/THEME` and you have applied a custom theme once. Set `Log=1` temporarily to check what happened, then set it back to `0`.
- **A theme change was interrupted.** Leave the PSP powered while it changes themes. The plugin tries to recover on the next change. It needs space in `flash1` for the new theme and sometimes a backup of the current one.
- **The PSP has trouble starting.** Use your custom firmware's recovery menu to disable the plugin and check that CXMB is off.

## Removing the plugin

Disable PTFRandomizer in your plugin manager, restart the PSP and choose your preferred theme. To return to an older version, back up your current settings and history, then restore the saved plugin folder while the plugin is disabled.

## Compatibility

Use standard PSP `.ptf` themes with custom firmware. Keep CXMB disabled.

- **PSP Go** was tested with 1.8 RC2.
- **PSP-3000** was tested with 1.8 RC1 on ARK.
- **PSP-1000, PSP-2000 and PSP Street (E1000)** were tested with 1.7.

## Development

Build with PSPDEV on your PATH using `make dist` in a clean source tree. On Windows, `BUILD.bat` uses Docker and the PSPDEV image. Outputs go to `dist` and `PSP_ROOT/seplugins/PTFRandomizer`.

To run the optional tests in a Linux environment with a C compiler and Python with Unicorn 2.1 installed, build the plugin first, then run

```sh
cc -std=c11 -O2 -Wall -Wextra -Werror tests/test.c -o /tmp/ptf-test
/tmp/ptf-test
python3 tests/psp_smoke.py PTFRandomizer.elf
```

These tests run on your computer without connecting a PSP.

## License

MIT License. See [LICENSE](LICENSE).

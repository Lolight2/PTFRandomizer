# PTFRandomizer 1.8 RC1

Give your PSP a different PTF theme when you turn it on or return from a game. Shuffle plays every eligible file once before starting a new cycle. With two or more files, the first theme in a new cycle will differ from the last one in the previous cycle.

## Instructions

**PTFRandomizer writes to the PSP’s internal flash1 storage whenever it changes a theme. Although safeguards are included, interrupted writes, faulty storage or damaged themes may cause corruption or startup problems. Frequent theme changes also contribute to flash wear. Keep CXMB disabled and familiarize yourself with your custom firmware’s recovery options before use.**

1. **Disable CXMB before installing PTFRandomizer.** The two plugins are incompatible and can cause startup crashes. Back up your plugin settings and preferred theme. For an upgrade, save your old plugin folder first.
2. Copy the download's `seplugins/PTFRandomizer` folder to the same location on your Memory Stick or PSP Go internal storage. Upgrading from 1.7? You can replace just the PRX. Your existing settings stay in effect and shuffle defaults to on.
3. Put your PTF files directly in `PSP/THEME`. Move any you want to exclude into a subfolder.
4. Select a custom PTF theme in **Settings > Theme Settings > Theme**.
5. Enable PTFRandomizer as a **VSH** plugin in your custom firmware’s plugin manager, then restart your PSP. For manual setup, add the appropriate entry below and keep your other plugin entries.

For a classic `seplugins/vsh.txt` list, use

```text
ms0:/seplugins/PTFRandomizer/PTFRandomizer.prx 1
```

For an ARK `PLUGINS.TXT` list, use

```text
vsh, ms0:/seplugins/PTFRandomizer/PTFRandomizer.prx, on
```

Use `ef0:` in that entry if you installed the plugin on PSP Go internal storage. Either installation can scan both locations.

## Shuffle

Progress lives in `last_theme.txt` beside the plugin. If you share a card between PSPs, the sequence travels with the card. Deleting the file resets the sequence. Keep this file writable and avoid restoring an older copy during sync.

Each full path gets its own turn, even if the contents match. Want a favorite to appear more often? Give a copy a different filename. Identical artwork can then appear twice in a row.

You can add or remove files at any time. New paths that fall before the current position in the shuffle join on the next cycle. An unavailable drive can change the set of eligible themes. One theme on its own will keep repeating.

## Settings

Edit `PTFRandomizer.ini` beside the PRX. Use `1` for on and `0` for off.

| Setting | Default | Effect |
| --- | --- | --- |
| ShuffleMode | 1 | Play through the library once per cycle. Set to 0 for 1.7-style independent picks. |
| ChangeOnBoot | 1 | Change on XMB startup. |
| ChangeOnGameReturn | 1 | Change when the PSP reports a game exit. |
| AvoidImmediateRepeat | 1 | Avoid the previous path across cycles and in classic mode. |
| ScanMS0 | 1 | Include Memory Stick themes. |
| ScanEF0 | 1 | Include PSP Go internal themes when available. |
| Log | 0 | Write troubleshooting details to `PTFRandomizer.log`. |

Older settings files still work. `StageDelayMs` is ignored. The plugin finishes the change before the XMB continues loading so icons and backgrounds come from the same theme.

## Troubleshooting and rollback

The plugin stages a replacement in the existing `flash1` theme directory. It needs room for an additional copy of the selected theme in each active layout. If the filesystem rejects renaming, the plugin also needs space for a backup of the existing theme. This adds flash writes and may take a little longer. It verifies the backup before copying over the active theme and attempts to restore it if installation fails. A failed state save can restart the cycle. Use complete, known-good PTFs. The plugin checks the signature and copy length, which cannot detect every damaged theme.

If the theme stops changing, check your paths, enable logging temporarily and check the log after startup. Disable logging again afterwards. If a replacement was interrupted, the plugin attempts recovery on the next enabled theme change. Avoid powering off while a change is in progress.

To uninstall, disable the VSH entry, restart and choose your preferred theme in the XMB. To roll back, restore your saved plugin folder while the plugin is disabled. Restore the old `last_theme.txt` or remove it to reset history.

## Compatibility

- **Incompatible with CXMB. Keep CXMB disabled.** Only standard PSP `.ptf` themes are supported.
- **PSP-3000 with ARK** passed hardware testing on cold boot and on two consecutive returns from a game with 1.8 RC1.
- **PSP-1000, PSP-2000, PSP Go and PSP Street (E1000)** are expected to work based on testing with 1.7. RC1 hasn’t been tested on those models yet.

The RC1 plugin identifies itself as 1.8-c1 in the troubleshooting log.

## Development

Build with PSPDEV on your PATH using `make dist` in a clean source tree. On Windows, `BUILD.bat` uses Docker and the PSPDEV image. Outputs go to `dist` and `PSP_ROOT/seplugins/PTFRandomizer`.

To run the optional tests in a Linux environment with a C compiler and Python with Unicorn 2.1 installed, build the plugin first, then run

```sh
cc -std=c11 -O2 -Wall -Wextra -Werror tests/test.c -o /tmp/ptf-test
/tmp/ptf-test
python3 tests/psp_smoke.py PTFRandomizer.elf
```

The host suite uses a memory filesystem. The ELF smoke test models PSP calls and the Allegrex MIN instruction. Neither test writes to a PSP.

## License

MIT License. See [LICENSE](LICENSE).

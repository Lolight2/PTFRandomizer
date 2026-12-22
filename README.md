<p align="center"><img src="assets/ptfrandomizer.png" width="800" alt="PTF Randomizer"></p>

<p align="center"><img src="assets/ai-disclosure.png" width="800" alt="AI Disclosure"></p>

I used Codex, Claude and Mistral to help develop and document this plugin.

<p align="center"><img src="assets/summary.png" width="800" alt="Summary"></p>

PTF Randomizer gives your PSP a different theme when the home menu opens. By default, each usable `.ptf` file gets a turn before the next shuffle.

**New in 1.9** — Themes now load from your Memory Stick or your PSP Go’s internal storage. Your installed theme stays untouched.

Thanks to u/Gabriel55ita on Reddit for suggesting this change.

<p align="center"><a name="instructions"></a><img src="assets/instructions.png" width="800" alt="Instructions"></p>

[Download 1.9 RC2 for a new installation](https://github.com/Lolight2/PTFRandomizer/releases/download/v1.9-rc2/PTFRandomizer-1.9-rc2.zip) · [Update an existing installation](https://github.com/Lolight2/PTFRandomizer/releases/download/v1.9-rc2/PTFRandomizer-1.9-rc2-update.zip)

**Keep CXMB disabled.** If PTFRandomizer detects CXMB, it skips the theme change. Running both plugins can still cause crashes. Use themes you trust and make sure you know how to open your custom firmware’s recovery menu before installing.

### Updating

Back up your plugin folder and replace only `seplugins/PTFRandomizer/PTFRandomizer.prx` with the file from the **update ZIP**. Restart your PSP. Your settings, themes and place in the shuffle stay the same.

On **PSP Go**, update both copies if you have two, and enable just one. Settings on internal storage take priority. If your only settings file is on the Memory Stick, it stays in use. See the [Go instructions](GUIDE.md) if you have settings or history on both drives.

### First installation

1. Disable CXMB and copy the `seplugins` folder from the ZIP to the root of your Memory Stick or PSP Go internal storage.
2. Put your `.ptf` files directly in `PSP/THEME`. Move any themes you want to skip into a subfolder.
3. With the plugin still disabled, apply a PTF once under **Settings > Theme Settings > Theme**.
4. In your custom firmware's plugin manager, enable one copy of PTFRandomizer for **VSH** (the home menu). Restart your PSP.

Keep the card inserted while the menu uses it. Leave room beside your settings for two copies of your largest theme. For manual installation and recovery steps, see the [guide](GUIDE.md).

<p align="center"><img src="assets/compatibility.png" width="800" alt="Compatibility"></p>

PTFRandomizer is designed for standard `.ptf` themes on PSPs running 6.60 or 6.61 custom firmware. It skips the change if it doesn’t recognize the home menu. CXMB and `.ctf` themes are unsupported.

<p align="center"><img src="assets/license.png" width="800" alt="License"></p>

[GNU GPLv3 or later](LICENSE) (GPL-3.0-or-later). You can use, modify and share the software, including commercially. Distributed modified versions must also provide their source under the GPL.

Earlier releases retain the license they shipped with.

Copyright (c) 2026 PTFRandomizer contributors.

<details>
<summary align="center"><img src="assets/technical-details.png" width="800" alt="Technical Details"></summary>

When the home menu (XMB) starts, PTFRandomizer checks the selected theme and prepares a copy beside your settings. It alternates between `P19.A` and `P19.B` so it can keep the previous copy while preparing the next one. The full path to a theme, including the drive and filename, must fit in 255 bytes.

PTFRandomizer checks for CXMB at startup and listens for it while the menu loads. RC2 checks the loaded modules again just before changing the theme paths. This catches CXMB even if its startup notification was missed. The check cannot undo a theme change if CXMB starts later.

For that session, the plugin changes two file paths in memory so the XMB reads both icons and wallpaper from the same copy. It never writes to `flash1`. Disable the plugin and restart to see your installed theme again.

Edit [PTFRandomizer.ini](PTFRandomizer.ini) to choose when themes change. Set `ShuffleMode=0` for independent random picks. Some firmware reports a restart as a game exit, so leave both change options enabled to rotate in either case.

The plugin tries another choice when it detects a missing or damaged theme. It saves progress in `last_theme.txt` alongside your settings after the menu starts. See the [full guide](GUIDE.md) for settings, troubleshooting and removal.

RC1 was tested on a PSP-3000 with ARK 6.60. RC2’s additional CXMB check was tested in emulation only.

### Building and testing

With PSPDEV on your PATH, run `make dist` in a clean source tree. On Windows, `BUILD.bat` uses Docker and the PSPDEV image. Outputs go to `dist` and `PSP_ROOT/seplugins/PTFRandomizer`.

The optional tests run on Linux with a C compiler, Python 3 and Unicorn 2.1. Keep PSPDEV tools including `psp-nm` and `psp-objdump` on your PATH. After building, run these commands.

```sh
cc -std=c11 -O2 -Wall -Wextra -Werror tests/test.c -o /tmp/ptf-test
/tmp/ptf-test
python3 tests/psp_smoke.py PTFRandomizer.elf
```

</details>

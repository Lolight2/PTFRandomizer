<p align="center"><img src="assets/ptfrandomizer.png" width="800" alt="PTF Randomizer"></p>

<p align="center"><img src="assets/ai-disclosure.png" width="800" alt="AI Disclosure"></p>

I used Codex, Claude and Mistral to help develop and document this plugin.

<p align="center"><img src="assets/summary.png" width="800" alt="Summary"></p>

PTF Randomizer changes your PSP theme when you turn on the system or return from a game. By default, each `.ptf` file gets a turn before the next shuffle.

<p align="center"><a name="instructions"></a><img src="assets/instructions.png" width="800" alt="Instructions"></p>

[Download PTFRandomizer 1.8 RC2](https://github.com/Lolight2/PTFRandomizer/releases/download/v1.8-rc2/PTFRandomizer-1.8-rc2.zip)

**Keep CXMB disabled. Using both plugins can cause startup crashes.**

PTFRandomizer writes themes to the PSP's internal storage (`flash1`). Frequent changes add wear. Damaged themes, faulty storage or a power loss during a change can corrupt data or prevent startup. Back up your settings and favorite theme, and check how to open your custom firmware's recovery menu before installing.

### Updating

Back up your plugin folder and replace only `PTFRandomizer.prx`. Keep your settings, shuffle history and themes where they are.

On **PSP Go**, the plugin uses `PTFRandomizer.ini` on internal storage first. If your only settings file is on the Memory Stick, it keeps using that file. Skip the sample settings file when updating. If you have files on both drives, [check which ones to keep](GUIDE.md) before updating.

### First installation

1. Disable CXMB and copy the `seplugins` folder from the ZIP to the root of your Memory Stick or PSP Go internal storage.
2. Put your `.ptf` files directly in `PSP/THEME`. Move any themes you want to skip into a subfolder.
3. On your PSP, apply a custom theme under **Settings > Theme Settings > Theme**.
4. In your custom firmware's plugin manager, enable one copy of PTFRandomizer for **VSH** (the home menu). Restart your PSP.

For manual installation, see the [plugin entries](GUIDE.md).

<p align="center"><img src="assets/compatibility.png" width="800" alt="Compatibility"></p>

Use standard PSP `.ptf` themes with custom firmware. Keep CXMB disabled.

- **PSP Go** was tested with 1.8 RC2.
- **PSP-3000** was tested with 1.8 RC1 on ARK.
- **PSP-1000, PSP-2000 and PSP Street (E1000)** were tested with 1.7.

<p align="center"><img src="assets/license.png" width="800" alt="License"></p>

[MIT License](LICENSE)

<details>
<summary align="center"><img src="assets/technical-details.png" width="800" alt="Technical Details"></summary>

Edit [PTFRandomizer.ini](PTFRandomizer.ini) to choose when themes change. Set `ChangeOnBoot=0` to keep your theme at startup or `ChangeOnGameReturn=0` to keep it after games. Set `ShuffleMode=0` to pick a theme at random each time.

Shuffle progress is saved in `last_theme.txt` alongside your settings. See the [full guide](GUIDE.md) for all settings, troubleshooting, removal and build instructions.

</details>

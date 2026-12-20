<p align="center"><img src="assets/ptfrandomizer.png" width="800" alt="PTF Randomizer"></p>

<p align="center"><img src="assets/ai-disclosure.png" width="800" alt="AI Disclosure"></p>

I used Codex, Claude and Mistral to help develop and document this plugin.

<p align="center"><img src="assets/summary.png" width="800" alt="Summary"></p>

PTF Randomizer gives your PSP a different theme when the home menu opens. By default, each usable `.ptf` file gets a turn before the next shuffle.

**New in 1.9** — Themes now load from your Memory Stick or your PSP Go’s internal storage. Your installed theme stays untouched.

Thanks to u/Gabriel55ita on Reddit for suggesting this change.

<p align="center"><a name="instructions"></a><img src="assets/instructions.png" width="800" alt="Instructions"></p>

[Download 1.9 RC1 for a new installation](https://github.com/Lolight2/PTFRandomizer/releases/download/v1.9-rc1/PTFRandomizer-1.9-rc1.zip) · [Update an existing installation](https://github.com/Lolight2/PTFRandomizer/releases/download/v1.9-rc1/PTFRandomizer-1.9-rc1-update.zip)

**Keep CXMB disabled. Using both plugins can cause startup crashes.** Use trusted PTF files and check how to open your custom firmware's recovery menu before installing.

### Updating

Back up your plugin folder. Copy the `seplugins` folder from the **update ZIP** to the same drive and restart. It replaces only `PTFRandomizer.prx`. Keep your `PTFRandomizer.ini`, shuffle history, plugin entry and `PSP/THEME` collection.

On **PSP Go**, update both copies if you have two, and enable just one. Internal settings take priority. If your only settings file is on the Memory Stick, it stays in use. See the [Go instructions](GUIDE.md) if you have settings or history on both drives.

### First installation

1. Disable CXMB and copy the `seplugins` folder from the ZIP to the root of your Memory Stick or PSP Go internal storage.
2. Put your `.ptf` files directly in `PSP/THEME`. Move any themes you want to skip into a subfolder.
3. With the plugin still disabled, apply a PTF once under **Settings > Theme Settings > Theme**.
4. In your custom firmware's plugin manager, enable one copy of PTFRandomizer for **VSH** (the home menu). Restart your PSP.

Keep the card inserted while the menu uses it. Leave room beside your settings for two copies of your largest theme. For manual installation and recovery steps, see the [guide](GUIDE.md).

<p align="center"><img src="assets/compatibility.png" width="800" alt="Compatibility"></p>

Use standard PSP `.ptf` themes on custom firmware. Version 1.9 RC1 targets the 6.60 and 6.61 menu layouts. If the menu layout differs, the plugin skips the change.

Tested on **PSP-3000 with ARK 6.60** across two restarts and a return from an app. Other PSP models still need hardware confirmation for this version.

<p align="center"><img src="assets/license.png" width="800" alt="License"></p>

[MIT License](LICENSE)

<details>
<summary align="center"><img src="assets/technical-details.png" width="800" alt="Technical Details"></summary>

When the home menu (XMB) starts, PTFRandomizer checks the selected theme and prepares a copy beside your settings. It alternates between `P19.A` and `P19.B` so it can keep the previous copy while preparing the next one.

For that session, the plugin changes two file paths in memory so the XMB reads both icons and wallpaper from the same copy. It never writes to `flash1`. Disable the plugin and restart to see your installed theme again.

Edit [PTFRandomizer.ini](PTFRandomizer.ini) to choose when themes change. Set `ShuffleMode=0` for independent random picks. Some firmware reports a restart as a game exit, so leave both change options enabled to rotate in either case.

The plugin tries another choice when it detects a missing or damaged theme. It saves progress in `last_theme.txt` alongside your settings after the menu starts. See the [full guide](GUIDE.md) for all settings, troubleshooting, removal and build instructions.

</details>

<p align="center"><img src="assets/ptfrandomizer.png" width="800" alt="PTF Randomizer"></p>

<p align="center"><img src="assets/ai-disclosure.png" width="800" alt="AI Disclosure"></p>

I used Codex, Claude and Mistral to help develop and document this plugin.

<p align="center"><img src="assets/summary.png" width="800" alt="Summary"></p>

PTF Randomizer picks a theme when you turn on your PSP or return from a game. By default, it shuffles through every PTF file once before starting a new round.

<p align="center"><a name="instructions"></a><img src="assets/instructions.png" width="800" alt="Instructions"></p>

**PTFRandomizer writes to the PSP’s internal flash1 storage whenever it changes a theme. Although safeguards are included, interrupted writes, faulty storage or damaged themes may cause corruption or startup problems. Frequent theme changes also contribute to flash wear. Keep CXMB disabled and familiarize yourself with your custom firmware’s recovery options before use.**

1. **Disable CXMB before installing PTFRandomizer.** The two plugins are incompatible and can cause startup crashes. Back up your plugin settings and preferred theme.
2. [Download PTFRandomizer 1.8 RC1](https://github.com/Lolight2/PTFRandomizer/releases/download/v1.8-rc1/PTFRandomizer-1.8-rc1.zip), unzip it and copy the `seplugins` folder to the root of your Memory Stick or PSP Go internal storage. If you’re upgrading from 1.7, back up your plugin folder and replace only `PTFRandomizer.prx`.
3. Put your `.ptf` files directly in `PSP/THEME`. Move any themes you want to skip into a subfolder.
4. Select a custom PTF theme in **Settings > Theme Settings > Theme**.
5. Enable PTFRandomizer as a **VSH** plugin in your custom firmware’s plugin manager, then restart your PSP. For manual setup, see the [plugin entries](GUIDE.md).

<p align="center"><img src="assets/compatibility.png" width="800" alt="Compatibility"></p>

- **Incompatible with CXMB. Keep CXMB disabled.** Only standard PSP `.ptf` themes are supported.
- **PSP-3000 with ARK** passed hardware testing on cold boot and on two consecutive returns from a game with 1.8 RC1.
- **PSP-1000, PSP-2000, PSP Go and PSP Street (E1000)** are expected to work based on testing with 1.7. RC1 hasn’t been tested on those models yet.

<p align="center"><img src="assets/license.png" width="800" alt="License"></p>

[MIT License](LICENSE)

<details>
<summary align="center"><img src="assets/technical-details.png" width="800" alt="Technical Details"></summary>

Edit [PTFRandomizer.ini](PTFRandomizer.ini) beside the plugin. Set `ChangeOnBoot=0` or `ChangeOnGameReturn=0` to skip either trigger. Set `ShuffleMode=0` for independent random picks.

Shuffle progress is saved in `last_theme.txt` beside the plugin. Each path gets one turn, so a renamed copy gives a favorite an extra turn.

The plugin checks the replacement before switching themes. If the PSP rejects a rename, it backs up the active theme and copies the new one into place. This needs extra free space and adds flash writes.

See the [full guide](GUIDE.md) for manual installation, troubleshooting, removal, build instructions and tests. The RC1 binary reports `1.8-c1` in the optional log.

</details>

# GTA VI saves in XSEmu Launcher

Open **Saves** to find slots by runner. The launcher shows the container name, the display name supplied by the game, the last modification time and the size of its stored blobs. The save adapters don't decode the game's mission, completion percentage, playtime or saved game version. The time is the last write, not playtime. If your game library has one installed version, the ZIP lists it separately as the installation version.

Use **Transfer** to copy a slot to another supported runner, or **Share ZIP** to save an archive you can send. Use **Import ZIP** to read an archive made by this launcher. The progress bar counts bytes written or read. ZIPs contain the selected slot's original payload; they can include private game state. The launcher never uploads them.

Keep the game and runner closed during a transfer, import or restore. When a slot already exists at the destination, the launcher writes and verifies a backup before publishing the new slot. **Restore** copies that backup back and makes a new backup of the slot it replaces. Backups are grouped under the runner and save folder that they came from. A slot transfer doesn't copy other slots, including settings or player containers.

## Formats

| Runner | Save location used by launcher installs | On-disk format |
| --- | --- | --- |
| XSEmu Core | `%LOCALAPPDATA%/XCL/<package>/gamesave/<SCID>` by default. Honors `XCL_DATA_ROOT`, including the game's launch profile. | The container's `b/~xclsave.current` names its committed snapshot. It contains the game's display name and named blobs. |
| Kelvaroq, VIctory (DexNom), VIctory 7900 XTX, VIctory-NVIDIA, PercyScarlett, cool_fox | `<runner folder>/data/7952987A/saves/<XUID>/<SCID>` | The container has numbered generations. Each has a manifest naming the blobs and a numbered file for each blob. Transfers preserve the names and bytes, not the source runner's file names. |
| XValkyrie | Its generic save API uses a profile under `%APPDATA%/xvalkyrie/profiles/`. | GTA VI save discovery and transfer are unverified. The launcher doesn't expose import for it. |
| OpenScarlett | Its generic save API uses the title's virtual `S:` mount. | GTA VI save discovery and transfer are unverified. The launcher doesn't expose import for it. |

The Core adapter follows [the Core save implementation](../crates/xcl/src/hle/xgameruntime/gamesave.rs). The six VIctory runners use the same manifest and blob layout at the pins in [the runner catalog](../launcher/src/core/Runner.cpp). The earlier VIctory-to-Core conversion was proven in a game run. The reverse and between-fork conversions are tested with synthetic payloads, not a Windows game run. ZIP import accepts archives produced by the launcher; it doesn't unpack general ZIP files or a fork's share bundle.

# voidnfc Roblox Dumper

An offset and FFlag dumper for Roblox.

This project is a rebranded fork of [RbxDumperV2](https://git.imtheo.lol/theo/RbxDumperV2) by theo. It is maintained for researching and reverse engineering Roblox internals and using tools such as IDA.

---

## Installation

### Option A: Prebuilt Release
1. Go to the Releases page of this repository.
2. Download `release.zip` and extract it into a folder.
3. [Run](#how-to-run)

### Option B: Building from Source
1. Clone this repository and open the project folder.
2. Build using CMake in **Release** (or **Debug**) mode:
   ```cmd
   cmake -B cmake-build-release -DCMAKE_BUILD_TYPE=Release
   cmake --build cmake-build-release --config Release
   ```
3. [Setup](#configuration)
4. [Run](#how-to-run)

#### Configuration

Create a file named `config.json` in the same directory as the scripts/executable (if it doesn't exist):

```json
{
    "placeId": 113264082193197,
    "gameId": 8220026920,
    "creatorId": 8979812863,
    "localeId": "GB"
}
```
---

## How to Run

1. Open Roblox and join the [game](https://www.roblox.com/games/113264082193197/Dumper9000).
   - Make sure you don't move your camera around in game after joining, if you do, rejoin the game before dumping
2. Once in-game, run `run_dumper.bat` (or execute `VoidnfcRobloxDumper.exe`).
3. The dumped offsets and FFlags will be saved in a versioned directory (e.g. `version-xxxxxxxx/`).

---

## Contributing

### Submitting Changes
1. Fork the repository and create a feature branch for your changes (`git checkout -b feature/my-change`).
2. Ensure your code conforms to modern C++20 standards and matches the existing codebase conventions.
3. Open a pull request on GitHub.

### Reporting Issues
- Provide detailed steps to reproduce the bug, including your client version, environment details, and relevant console/error logs.

---

## Credits

Original project: [RbxDumperV2](https://git.imtheo.lol/theo/RbxDumperV2) by theo.
Rebranded and maintained by [voidnfc](https://github.com/voidnfc).

---

## License

This project is licensed under the [GNU General Public License v3.0](LICENSE) - Copyright (C) 2026 theo, voidnfc.

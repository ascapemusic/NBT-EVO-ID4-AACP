# The source

| Folder | What |
|---|---|
| `src` | `nbt-aad`: Android Auto, picture, controller, Bluetooth, hotspot and instrument cluster |
| `src/carplay` | `nbt-carplay`, a program of its own |
| `src/wifi` | `nbt-wifi`, a program of its own: the network on a USB Wi-Fi adapter |
| `firmware` | The Wi-Fi adapters' firmware, see its [README](firmware/README.md) |
| `rhmiapp_id4` | The two menu entries |
| `tools/nosdk` | Build scripts |
| `tools/id4_test` | `aa.sh` (runs on the car), `menu.sh` (installs over SSH), `car.sh` (for tests on a parked car) |
| `tools/aa_bar` | Draws the volume bar in `src/aa_volume_bar_art.hpp` |
| `include` | Declarations of the head unit's libraries that the program calls |
| `proto` | The Android Auto messages, as documentation and for a test |
| `tests` | Tests that run on a PC |

- [How it works](docs/how-it-works.md)
- [Building](../BUILDING.md) and [contributing](../CONTRIBUTING.md)

This is for iDrive 4 only. The project for iDrive 6 is [NBT-AAD](https://github.com/Sq00ky/Supra-iDrive6-Android-Auto).

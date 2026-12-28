# The source

| Folder | What | Used on iDrive 4 |
|---|---|---|
| `src` | `nbt-aad` | yes, with parts that only iDrive 6 needs |
| `src/carplay` | `nbt-carplay`, a program of its own | yes |
| `src/video`, `src/id4_bt.*`, `src/id4_cluster.*` | Picture, Bluetooth, hotspot and cluster on iDrive 4 | yes |
| `rhmiapp_id4` | The two menu entries | yes |
| `tools/nosdk` | Build scripts | yes |
| `tools/id4_test` | `aa.sh` (runs on the car), `menu.sh` (installs over SSH) | yes |
| `tools/dce_bench` | Measures the hardware decoder | for tests |
| `tests` | Tests that run on a PC | yes |
| `third_party` | speexdsp and stb | yes |
| `../tools` | `gen_mapbox_wings.py` makes the turn arrows in `src/cluster/mapbox_glyphs.hpp` | iDrive 6 only |
| `rhmiapp`, `plugin`, `src/cluster/video`, other tools | iDrive 6 only | no, kept so that fixes from NBT-AAD can be taken over |

- [How it works on iDrive 4](docs/how-it-works.md)
- [Building](../BUILDING.md) and [contributing](../CONTRIBUTING.md)

The manual for iDrive 6 is in the original project:
[NBT-AAD at the commit this port is based on](https://github.com/Sq00ky/Supra-iDrive6-Android-Auto/tree/5d52a85/milestone-7).

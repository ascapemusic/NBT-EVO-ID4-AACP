# Firmware for USB Wi-Fi adapters

A Wi-Fi chip gets its own program from the computer each time it starts. These are the makers' files, unchanged. `nbt-wifi` compares size and SHA-256
before it uses one. Their licences: [THIRD-PARTY-LICENSES.txt](../../THIRD-PARTY-LICENSES.txt), sections 10 and 11.

## In this repository, and installed with the rest (828 916 bytes)

On the head unit they are one file, `wifi/wifi-firmware.pack`: `make_pack.py` puts them one after the other, unchanged. `nbt-wifi` takes out the part for the
adapter's chip. Without the pack, or if that part is damaged, it takes the single file from the same folder, as up to 1.7 beta.

| File | For the chips | Bytes | SHA-256 |
|---|---|---|---|
| `rtl8821aufw.bin` | RTL8821AU, RTL8811AU | 27804 | `3655d83ca6c56ed934f86402c9e3452e4b329ec970b1b07be8c52281a4f55df3` |
| `rtw8822b_fw.bin` | RTL8812BU, RTL8822BU | 161240 | `a72da690597bfa99d8eb6fc2ab090d18d8ad92ac2befd35db1c9e3662d8d8418` |
| `rtw8821c_fw.bin` | RTL8811CU, RTL8821CU | 139472 | `2ef409bc418549fcf294061dd0cae1fc22fd9da79b60524950b25de18732f3f0` |
| `rtw8812a_fw.bin` | RTL8812AU | 27030 | `abdcca4e8bf76ebfba23d433de310ffefebd0ff9d01990639d4cd9602b32b71a` |
| `rtw8814a_fw.bin` | RTL8814AU | 68320 | `aa6bf9d62b2d2d8a37254fd6d917ba2839888cdedc21850d4481874cb1d3d7cb` |
| `rtw8822c_fw.bin` | RTL8812CU, RTL8822CU | 202600 | `3deecb31210986d98cdbfb000391e08d602a6eee4ffc883969faa2b907ab03ba` |
| `mt7610u.bin` | MT7610U | 80288 | `5a4268e9021bb587426ba624b425f1e660bfc82cd63b36ad3ce6fb9ce6751760` |
| `mt7662_rom_patch.bin` | MT7612U | 26350 | `6f0e871268f6e4d99196d90d89bcc09fe493d010366260a2cfcaa5dd66095f8c` |
| `mt7662.bin` | MT7612U | 81908 | `f7e52492f58088cae50e51a54cca68e4abc5b74f7d0b6b731dbb4c04465a94b6` |
| `rtl8188eufw.bin` | RTL8188EUS | 13904 | `1241ddbfc87f0495e0bf09d8b94c94680b60a3d8eeab89462b3c4d8d3e8a1ee0` |

## Not included: Wi-Fi 6 and 7 (10.2 MB)

The drivers for these chips are in `nbt-wifi`, but their firmware is large, and the head unit's data disk can be nearly full. None of them has run in a car.

| File | For the chips | Bytes | SHA-256 |
|---|---|---|---|
| `rtw8851b_fw-1.bin` | RTL8851BU | 1408706 | `1c4ccb5fa06bf5649146025e95993db66876a1fbc0bd766ec05686587f69c1b7` |
| `rtw8852a_fw-1.bin` | RTL8832AU, RTL8852AU | 1958648 | `fdb5513cf7372440d7980a61aa4b753b192b056734a978458ae4a4ef7f4b2c1e` |
| `rtw8852b_fw-2.bin` | RTL8832BU, RTL8852BU | 1594394 | `0b8b054e2e4ac0a5643bb13ad4618d0f1f369a02720602afb9ff0c8ec987aaba` |
| `rtw8852c_fw-2.bin` | RTL8832CU, RTL8852CU | 2720246 | `e988277807b3b5e7e9c695bad12c5c6a08488f3d787091208c680813585845f3` |
| `WIFI_MT7961_patch_mcu_1_2_hdr.bin` | MT7921U | 92192 | `66adf9aef58a44ae8d3b572f81eb8d9c7ca7a67e72d2367ae9c2972a080d7935` |
| `WIFI_RAM_CODE_MT7961_1.bin` | MT7921U | 888788 | `2a4718927c29a557463a42b7cb79172dac985bf4a2d9889c61c8c1defece48b8` |
| `WIFI_MT7925_PATCH_MCU_1_1_hdr.bin` | MT7925U | 188192 | `c880a125a2928087fe3ac8a57798aff22a26ea2c57cf55f8c8cea4f1410354e5` |
| `WIFI_RAM_CODE_MT7925_1_1.bin` | MT7925U | 1391224 | `968a760775503fdc695b8e62b8a82251feb3fa791b9feda38486b6c6a6c24a07` |

They come from [linux-firmware](https://gitlab.com/kernel-firmware/linux-firmware), commit `8ac1360fee2a2144c9ece5a629fc868562ac5985`, folders `rtw89` and `mediatek`. Other
versions are refused. They are not part of the pack: put the files for your chip in a folder and copy them, as they are, with `menu.sh install-wifi` ([INSTALL.md](../../INSTALL.md#usb-wi-fi-adapters)).

# Licences and notices

**NBT Evo ID4** brings Android Auto and Apple CarPlay to the NBT Evo with iDrive 4. Developed by Kordoff @ [Cars Done](https://cars-done.com), 2026.

Written for this project: the picture through the OMAP5's video decoder, Bluetooth and hotspot through iDrive 4's own services, the menu
entries and their settings, keeping the controller out of iDrive's menu, the connection of CarPlay to all of this, the build without the
QNX target libraries, the Windows installer, handing the USB Wi-Fi adapter's network to both phones' programs, and the tests for these parts.

It also uses open source work of others, changed for iDrive 4 in 2026. They keep their copyright and their licence.

| Part | From | Licence |
|---|---|---|
| Android Auto, in `app` | [NBT-AAD](https://github.com/Sq00ky/Supra-iDrive6-Android-Auto) by nanaisu, commit `5d52a85` | [PolyForm Noncommercial 1.0.0](LICENSE.md) |
| CarPlay and cluster | See "GPLv3 parts" | [GPL-3.0-only](LICENSE-GPL-3.0.txt) |
| USB Wi-Fi adapter: `nbt-wifi`, in `app/src/wifi` | See "USB Wi-Fi adapter" | [GPL-3.0-only](LICENSE-GPL-3.0.txt), the drivers their own |
| Firmware of the Wi-Fi adapters, in `app/firmware/wifi` | Realtek and MediaTek | [their own](THIRD-PARTY-LICENSES.txt): redistribution unchanged |
| Windows installer, in `installer` | Kordoff @ Cars Done | [GPL-3.0-only](LICENSE-GPL-3.0.txt) |
| Libraries | [THIRD-PARTY-LICENSES.txt](THIRD-PARTY-LICENSES.txt), for the exe also [THIRD-PARTY-LICENSES-INSTALLER.txt](THIRD-PARTY-LICENSES-INSTALLER.txt) | their own |

The `SPDX-License-Identifier` line in a file decides. Files without one, and not named below, are under PolyForm Noncommercial.
`nbt-carplay` is under the GPL. `nbt-aad` and the menu entries have PolyForm code, so they are for **noncommercial use only**: "Selling it, or
bundling it with anything sold, is not permitted."

## GPLv3 parts

From [NBT Android Auto / CarPlay](https://github.com/JayJay3071/nbt-android-auto), with the permissions in [GPL-PERMISSIONS.md](GPL-PERMISSIONS.md) and
without any warranty:

- `app/src/carplay`: Valentin Radu <valentin.radu@valinet.ro> and the NBT Android Auto contributors; `test_input_host.c`: Kammelleon
- `app/src/id4_cluster.cpp`, `app/src/cluster/nav_state_file.hpp`: JayJay3071 and the NBT Android Auto contributors
- `sign_fade.hpp`, `screen_nav.*`, `nbt_sn_letters.h`, `nbt_sn_name.h` in `app/src/cluster`: Valentin Radu and the NBT Android Auto contributors
- `app/src/cluster/nbt_sli.h`: Rainer Tok (GPL-3.0-only or MIT)
- `kombi_list.hpp`, `phone_show.hpp`, `phone_link.hpp`, `car_calls.hpp` in `app/src/car`: Valentin Radu
- `song_progress.hpp`, `media_state.hpp` in `app/src/cluster`, `app/src/most/connmaster.hpp`: the NBT Android Auto contributors
- `55001.png` in `app/rhmiapp_id4/res`
- Other files with the GPL line in them

From [nbt-aacp](https://github.com/valinet/nbt-aacp), under PolyForm Noncommercial: `cluster_arrows.hpp` and its test (ghreyy59 and others), `nbt_screen_nav.h` and
`nbt_screen_nav_digits.h` (Valentin Radu and ghreyy59).

## USB Wi-Fi adapter

`nbt-wifi` is a program of its own. It talks to the others only over the head unit's own loopback network.

- The access point, the USB part and the port of the RTL8821AU driver: Valentin Radu, from [nbt-aacp](https://github.com/valinet/nbt-aacp), GPL-3.0-only, changed
  for this project in December 2026. `src/carplay/cp_wifi.*` is part of it
- Support for adapters with Wi-Fi and Bluetooth in one (TP-Link Archer T2UB Nano), the port of the RTL8188EUS driver (TP-Link TL-WN725N), and the glue for `rtw89` and `mt76`
  on the model of the one for `rtw88`: Kordoff @ Cars Done
- `rtwn`: from FreeBSD, by Andriy Voskoboinyk, Damien Bergamini, Kevin Lo and Stefan Sperling. ISC and BSD 2-clause
- `rtw88` and `rtw89`: Linux's drivers, by Realtek and others. The glue of `rtw88`, and what `rtw89` uses of it: ghreyy59. GPL-2.0 or BSD 3-clause
- `mt76`: Linux's driver, by Felix Fietkau, Lorenzo Bianconi, MediaTek and others. BSD 3-clause Clear and ISC. The files of the `mt76x0` part (MT7610U) and
  parts of `kcompat_mac80211.h` are GPL-2.0-only
- The firmware files run on the adapter's own chip. They are not part of the program and not under the GPL

## Required notices

Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)

Required Notice: Copyright (c) 2026 Valentin Radu <valentin.radu@valinet.ro>

Required Notice: Copyright (c) 2026 Rainer Tok

Required Notice: Copyright (c) 2026 JayJay3071 and the NBT Android Auto contributors

Required Notice: Copyright (c) 2026 the NBT Android Auto contributors

"Code from FAAD2 is copyright (c) Nero AG, www.nero.com"

The Cars Done name and logo (`installer/assets`) belong to Cars Done and are under neither licence: a changed version needs its own.
No BMW, Harman, QNX or Apple software is in this repository.

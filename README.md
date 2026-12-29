<div align="center">

<h1><img src="docs/images/banner.jpg" width="100%" alt="NBT Evo ID4: Android Auto and Apple CarPlay for BMW with iDrive 4"></h1>

[![Newest version](https://img.shields.io/github/v/release/cars-done/NBT-EVO-ID4-AACP?include_prereleases&label=newest&color=0a84ff)](../../releases)
[![Downloads](https://img.shields.io/github/downloads/cars-done/NBT-EVO-ID4-AACP/total?label=downloads&color=2ea44f)](../../releases)
[![Head unit](https://img.shields.io/badge/head%20unit-NBT%20Evo%20(iDrive%204)-8e5cf7)](#is-it-for-my-car)
[![Licence](https://img.shields.io/badge/licence-PolyForm%20NC%20%7C%20GPL--3.0-5b7083)](#licence)

[![Is it for my car?](https://img.shields.io/badge/Is%20it%20for%20my%20car%3F-0a84ff?style=for-the-badge)](#is-it-for-my-car)
[![Install](https://img.shields.io/badge/Install-2ea44f?style=for-the-badge)](#install)
[![Wi-Fi adapters](https://img.shields.io/badge/Wi--Fi%20adapters-0b7f96?style=for-the-badge)](#wi-fi-adapters)
[![Troubleshooting](https://img.shields.io/badge/Troubleshooting-d07f00?style=for-the-badge)](#troubleshooting)
[![Report how it works](https://img.shields.io/badge/Report%20how%20it%20works-cf222e?style=for-the-badge)](#report)

[![Donate with PayPal](https://img.shields.io/badge/Donate-PayPal-0070ba?style=for-the-badge&logo=paypal&logoColor=white)](https://paypal.me/carsdone)

**Android Auto and Apple CarPlay on the car's own screen, with the iDrive controller.**<br>
No extra box and no new screen. iDrive stays as it was. Runs in BMW and MINI.

</div>

> [!IMPORTANT]
> This adds files to your head unit, which may stop working, and nobody here can repair it for you. You install it
> **[at your own risk](#risk)**.

> [!NOTE]
> **All versions up to 1.7.1 beta have been tested in cars**, 1.7.1 in a MINI with CarPlay without a cable ([report](../../issues/7)).
> What is new in 1.7.2 has only been tested on a PC so far, and some of what is new in 1.7 has no report from a car yet: it is marked below.
> What changed: [CHANGELOG.md](CHANGELOG.md).

<a name="features"></a>
## <img src="docs/images/icons/phone.svg" width="28" align="top" alt=""> What you get

<table>
<tr>
<td width="50%" valign="top"><img src="docs/images/icons/phone.svg" width="30" align="middle" alt="">&nbsp;&nbsp;<b>iPhone and Android</b><br>Two entries in the Multimedia menu, Android Auto and Apple CarPlay. Each connects by itself when the car starts.</td>
<td width="50%" valign="top"><img src="docs/images/icons/wireless.svg" width="30" align="middle" alt="">&nbsp;&nbsp;<b>Wireless or cable</b><br>Over the car's own Wi-Fi hotspot, or with a USB cable.<br><sub>New in 1.7, no report from a car yet: a <a href="#wi-fi-adapters">USB Wi-Fi adapter</a> for cars without a Wi-Fi antenna</sub></td>
</tr>
<tr>
<td valign="top"><img src="docs/images/icons/controller.svg" width="30" align="middle" alt="">&nbsp;&nbsp;<b>Worked with iDrive</b><br>Controller, buttons, volume bar and the wheel's roller. MEDIA, TEL and NAV work the phone while it is on the screen.<br><sub>New in 1.7, no report from a car yet: the MENU button opens the phone's start screen</sub></td>
<td valign="top"><img src="docs/images/icons/sound.svg" width="30" align="middle" alt="">&nbsp;&nbsp;<b>Sound and calls</b><br>CarPlay without a cable has its own sound for music, Siri, directions and calls. Android Auto uses the car's Bluetooth.<br><sub>New in 1.7, no report from a car yet: CarPlay's own sound by cable, and Google Assistant with the car's microphone</sub></td>
</tr>
<tr>
<td valign="top"><img src="docs/images/icons/cluster.svg" width="30" align="middle" alt="">&nbsp;&nbsp;<b>Instrument cluster</b><br>Directions and arrival time. From Waze on CarPlay also the street name and a speed limit sign.<br><sub>New in 1.7, no report from a car yet: song, iPhone calls, and Waze's limit from Android Auto</sub></td>
<td valign="top"><img src="docs/images/icons/camera.svg" width="30" align="middle" alt="">&nbsp;&nbsp;<b>Makes room for the car</b><br>Android Auto steps aside for the reversing camera and the parking sensors, and comes back.<br><sub>New in 1.7, no report from a car yet: side cameras and night vision</sub></td>
</tr>
<tr>
<td valign="top"><img src="docs/images/icons/languages.svg" width="30" align="middle" alt="">&nbsp;&nbsp;<b>Settings in the car</b><br>Day or night, picture size, car brand, driver's side and more, all in iDrive's menu. For a MINI's round frame: a narrower picture.<br><sub>New in 1.7, no report from a car yet: the menu in ten languages</sub></td>
<td valign="top"><img src="docs/images/icons/undo.svg" width="30" align="middle" alt="">&nbsp;&nbsp;<b>Nothing of BMW's is changed</b><br>Two new folders in iDrive's data, nothing else. The installer can take them out again.</td>
</tr>
</table>

<a name="is-it-for-my-car"></a>
## <img src="docs/images/icons/check.svg" width="28" align="top" alt=""> Is it for my car?

| Head unit | Works? | |
|---|:---:|---|
| **NBT Evo with iDrive 4** | ![works](https://img.shields.io/badge/works-2ea44f?style=flat-square) | Software `NBTevo_D15252I`, `NBTevo_E15351B`, `NBTevo_E15413A`, `NBTevo_E16202A`, `NBTevo_E16382A`, `NBTevo_E17235A` |
| NBT Evo with iDrive 4, other software | ![not tried](https://img.shields.io/badge/not%20tried-6e7781?style=flat-square) | It may work. If iDrive's internal interface differs, the menu entries do not appear |
| NBT Evo with iDrive 5 or 6 | ![no](https://img.shields.io/badge/no-cf222e?style=flat-square) | Use [NBT-AAD](https://github.com/Sq00ky/Supra-iDrive6-Android-Auto) |
| Original NBT | ![no](https://img.shields.io/badge/no-cf222e?style=flat-square) | Use [nbt-android-auto](https://github.com/JayJay3071/nbt-android-auto) |
| CIC | ![no](https://img.shields.io/badge/no-cf222e?style=flat-square) | Use [bmw-cic-mmi](https://github.com/wdijahah/bmw-cic-mmi) |
| EntryNav2 (EntryEvo) | ![no](https://img.shields.io/badge/no-cf222e?style=flat-square) | Use [EntryNav2-Android-Auto](https://github.com/Jiraiya43/EntryNav2-Android-Auto) |

**You also need SSH access to the head unit as root.** This project does not open it for you.

**Not sure about the software?** The installer reads it first. On another head unit it stops, and with software nobody has tried it asks before it goes on.

### Reports from owners

| Car | Software | Cluster | What was tried, with 1.6 if nothing else is said |
|---|---|---|---|
| BMW 428i F32, 2015 | `NBTevo_E15413A` | 6WA | Android Auto and CarPlay by cable: work ([report](../../discussions/9)) |
| BMW F36, 2015 | `NBTevo_E16202A` | 6WA, HUD | CarPlay by cable: works. Wireless stops after a few seconds, no Wi-Fi antenna in the car ([report](../../discussions/10)) |
| BMW 316d F31, 2015 | `NBTevo_E16382A` | 6WA | CarPlay by cable: works ([report](../../discussions/11)) |
| BMW F31, 2016 | `NBTevo_E16382A` | 6WA | Android Auto with and without a cable: works ([report](../../discussions/12)) |
| MINI Cooper S Clubman F54, 2016 | `NBTevo_E17235A` | MINI | CarPlay without a cable: works with 1.7.1 ([report](../../issues/7)) |

[![Add your car](https://img.shields.io/badge/Add%20your%20car-2ea44f?style=for-the-badge)](../../discussions/new?category=car-reports)

<a name="wi-fi-adapters"></a>
## <img src="docs/images/icons/wireless.svg" width="28" align="top" alt=""> Wi-Fi adapters ![new in 1.7](https://img.shields.io/badge/new%20in%201.7-d29922?style=flat-square)

Only for wireless, and only if your car has no Wi-Fi antenna or a weak one. **Nobody has tried one in an iDrive 4 car yet**, so reports are very welcome.

| Adapter | Chip | |
|---|---|---|
| TP-Link Archer T3U | RTL8812BU | Ran on the original NBT with the same drivers |
| TP-Link Archer T2U Nano | RTL8821AU | Ran on the original NBT with the same drivers. Small |
| TP-Link Archer T2UB Nano, Wi-Fi and Bluetooth in one | RTL8821CU | Our own work. Ran on the original NBT after a small change to BMW's USB program there. This version does not make that change on iDrive 4, so the head unit may refuse the adapter |
| TP-Link TL-WN725N | RTL8188EUS | Our own work. Ran on the original NBT, but 2.4 GHz only: the picture may stutter |
| Many others with Wi-Fi 4 or 5 | Realtek, MediaTek | [The list of chips](INSTALL.md#usb-wi-fi-adapters) |

> [!TIP]
> The chip counts, not the name on the box: the same name is often sold with different chips. Take one with **5 GHz**. One without Bluetooth in it is the safer choice.

Plug it into the car's USB socket, set **Connection** to *Wi-Fi adapter (USB)* and press **Restart**.

<a name="install"></a>
## <img src="docs/images/icons/install.svg" width="28" align="top" alt=""> Install

**You need** a Windows PC, an ENET cable, the root password of the head unit, and SSH open on it.

1. Download the installer from the [Releases](../../releases) page and start it. It is not signed, so Windows warns: *More info*, then *Run anyway*.
2. Park the car, gear in P, ignition on, with a battery charger if you have one. Connect the ENET cable.
3. Check the IP address (`169.254.199.99` is the usual one), type the root password and press **Install / Update**.
4. The head unit restarts. The screen goes dark for about a minute.
5. Pair the phone over Bluetooth, open **Multimedia**, choose **Android Auto** or **Apple CarPlay**, then **Open**.

An update works the same way and keeps your settings. **Uninstall** is in the installer too.

[![All steps](https://img.shields.io/badge/All%20steps-2ea44f?style=for-the-badge)](INSTALL.md)
[![Install by hand](https://img.shields.io/badge/Install%20by%20hand-5b7083?style=for-the-badge)](INSTALL.md#b-by-hand)

> [!CAUTION]
> Never run `/sbin/shutdown` on a head unit. It can lock it until the car's battery is disconnected.

<a name="usage"></a>
## <img src="docs/images/icons/controller.svg" width="28" align="top" alt=""> Usage

| While the phone is on the screen | |
|---|---|
| Controller: turn, tilt, push | Moves around the phone's screen |
| <kbd>BACK</kbd> | Back inside the phone |
| <kbd>MEDIA</kbd>, <kbd>TEL</kbd>, <kbd>NAV</kbd> | What is playing, the phone app, the navigation app |
| <kbd>MENU</kbd> ![new in 1.7](https://img.shields.io/badge/new%20in%201.7-d29922?style=flat-square) | Once: the phone's start screen. Twice: iDrive's menu. Only with HMI `3D1507-490-1508J Build 38` |
| The wheel's roller | The next or the previous song |

| I want to ... | Row in the menu |
|---|---|
| use a cable, or no cable | **Connection**, then **Restart** |
| have CarPlay's sound over Bluetooth | **Sound and calls** |
| keep MEDIA, TEL and NAV for iDrive | **MENU, MEDIA, TEL, NAV** |
| switch the directions in the cluster off | **Cluster** |
| keep the picture inside a MINI's round frame | **Settings** > **MINI screen**, then **Restart** |
| have no volume bar over the phone's picture | **Settings** > **Volume bar** ![new in 1.7.2](https://img.shields.io/badge/new%20in%201.7.2-d29922?style=flat-square) |
| keep the phone away | **Stop** |

[![Every row explained](https://img.shields.io/badge/Every%20row%20explained-5b7083?style=for-the-badge)](INSTALL.md#the-menu)

<a name="troubleshooting"></a>
## <img src="docs/images/icons/help.svg" width="28" align="top" alt=""> Troubleshooting

| What happens | What to try |
|---|---|
| **The installer finds no head unit** | Cable, ignition, IP address. Is SSH open? |
| **No menu entry after the restart** | Save the logs, then install again |
| **The phone does not connect** | **Restart** in the menu entry. Then delete the phone in the car and the car on the phone, and pair again |
| **Wireless stops after a few seconds** | The car may have no Wi-Fi antenna. Use a cable, or try a [Wi-Fi adapter](#wi-fi-adapters) |
| **No sound by cable** | Android Auto: connect the phone over Bluetooth too. CarPlay: set **Sound and calls** to Bluetooth, then **Restart** |
| **The head unit's disk is full** | [What fills it](INSTALL.md#if-something-does-not-work). Please ask before you delete anything |

[![All problems](https://img.shields.io/badge/All%20problems-d07f00?style=for-the-badge)](INSTALL.md#if-something-does-not-work)

### Known limits

- Android Auto's sound and calls stay on Bluetooth, by cable too
- "Day / night: Automatic" may leave the choice to the phone: the values of the car's lights are not known yet
- The controller stays out of iDrive's menu behind the phone's picture only with the HMI version `3D1507-490-1508J Build 38`, which is in `NBTevo_D15252I`
- The test car has a 6WA instrument cluster. Nobody has reported from a 6WB yet

<a name="report"></a>
## <img src="docs/images/icons/report.svg" width="28" align="top" alt=""> Report how it works

"It works" helps as much as "it does not". What to try is in [TESTING.md](TESTING.md).

1. If something fails, press **Save logs** in the installer **before you restart the head unit**.
2. Look through the logs and take private things out: names, addresses, the VIN, passwords.
3. Open a report. The form asks for the car, the software and the phone.

[![It works, or not, in my car](https://img.shields.io/badge/It%20works,%20or%20not,%20in%20my%20car-2ea44f?style=for-the-badge)](../../discussions/new?category=car-reports)
[![Something is broken](https://img.shields.io/badge/Something%20is%20broken-cf222e?style=for-the-badge)](../../issues/new?template=bug-report.yml)

<a name="documentation"></a>
## <img src="docs/images/icons/docs.svg" width="28" align="top" alt=""> Documentation

| Using it | |
|---|---|
| [INSTALL.md](INSTALL.md) | Installing, the menu, Wi-Fi adapters, uninstalling, problems, logs |
| [TESTING.md](TESTING.md) | What to try in a car |
| [CHANGELOG.md](CHANGELOG.md) | What changed in each version |

<details>
<summary><b>For developers</b></summary>
<br>

| | |
|---|---|
| [CONTRIBUTING.md](CONTRIBUTING.md) | Where help is needed, how to send a change |
| [BUILDING.md](BUILDING.md) | Build the programs and run the tests |
| [How it works](app/docs/how-it-works.md) | What is known about this head unit |
| [The source](app/README.md) | What is in which folder |
| [The installer](installer/README.md) | How the Windows installer works and is built |

</details>

<a name="thanks"></a>
## <img src="docs/images/icons/thanks.svg" width="28" align="top" alt=""> Thanks

NBT Evo ID4 was developed for iDrive 4 by Kordoff @ [Cars Done](https://cars-done.com): the way to the screen, Bluetooth, the hotspot,
the menu entries, the hold of the controller and the installer were written for this head unit. It also uses open source work by nanaisu
([NBT-AAD](https://github.com/Sq00ky/Supra-iDrive6-Android-Auto), Android Auto) and by JayJay3071, Valentin Radu, ghreyy59, Rainer Tok and the other contributors of
[NBT Android Auto / CarPlay](https://github.com/JayJay3071/nbt-android-auto) (CarPlay and cluster). Thank you!

Please report problems of this project here, not to them.

<a name="licence"></a>
## <img src="docs/images/icons/licence.svg" width="28" align="top" alt=""> Licence

The source is open: read it, change it and share it. Two licences apply:

- **Most files**, so also the Android Auto program and the menu entries: PolyForm Noncommercial License 1.0.0. Free for private and other
  noncommercial use. The original's author does not allow selling it, or bundling it with anything sold.
- **The CarPlay program, the program for USB Wi-Fi adapters, the cluster code and the Windows installer**: GNU GPL version 3. The adapters' drivers and firmware
  have licences of their own.

[NOTICE.md](NOTICE.md) says which part has which licence. [THIRD-PARTY-LICENSES.txt](THIRD-PARTY-LICENSES.txt) has the licences of the
libraries.

Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)

<a name="risk"></a>
## <img src="docs/images/icons/report.svg" width="28" align="top" alt=""> Use at your own risk

This changes files on your head unit. It may stop working, or stop the head unit from working, and nobody here can repair it for
you. Set it up while parked. Do not operate a phone while driving.

BMW, MINI and iDrive are trademarks of BMW AG, Rolls-Royce and its logo belong to their owner, Apple CarPlay and iPhone of Apple
Inc., Android and Android Auto of Google LLC. This project is not affiliated with or endorsed by any of them.

---

<div align="center">

Everything here is free. If it helps you and you would like to support the work, you can give what you want:

[![Donate with PayPal](https://img.shields.io/badge/Donate-PayPal-0070ba?style=for-the-badge&logo=paypal&logoColor=white)](https://paypal.me/carsdone)

NBT Evo ID4 by Kordoff @ [Cars Done](https://cars-done.com)

</div>

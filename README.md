# Android Auto and Apple CarPlay for BMW NBT Evo with iDrive 4

Android Auto and Apple CarPlay on the car's own screen, with the iDrive controller, without extra hardware.

**Version 1.7 beta, a test build.** Versions 1.0 to 1.6 have been tested in a car. **What is new in 1.7 has only been tested on a PC so far.** What changed:
[CHANGELOG.md](CHANGELOG.md). If you try it, [TESTING.md](TESTING.md) says what to look for.

## Is it for my car?

| | |
|---|---|
| Head unit | NBT Evo that still runs **iDrive 4** software |
| Tested software | `NBTevo_D15252I`, `NBTevo_E15351B`, `NBTevo_E15413A`, `NBTevo_E16202A`, `NBTevo_E16382A` |
| Other iDrive 4 software | Untested. If iDrive's internal interface differs, the menu entries do not appear |
| iDrive 5 or 6 | No. Use [NBT-AAD](https://github.com/Sq00ky/Supra-iDrive6-Android-Auto) |
| Original NBT | No. Use [nbt-android-auto](https://github.com/JayJay3071/nbt-android-auto) |

You also need SSH access to the head unit as root. This project does not open it for you.

## What works

Tested in a car, versions 1.0 to 1.6:

| | |
|---|---|
| Android Auto and Apple CarPlay | wireless or by USB cable, each with its own menu entry |
| Connecting | by itself, also when the car starts |
| Controls | controller, buttons, volume bar; MEDIA, TEL and NAV work the phone while it is on the screen; the wheel's roller changes songs |
| CarPlay's sound | its own for music, Siri, directions and calls when wireless, or over Bluetooth |
| Android Auto's sound | over the phone's Bluetooth connection to the car |
| Parking sensors and reversing camera | Android Auto steps aside and comes back |
| Instrument cluster | directions, arrival time; from Waze on CarPlay also the street name and a speed limit sign |
| Settings page | speed limit, driver's side, car brand, picture size |

New in 1.7 beta, **tested on a PC only**:

- The MENU button: once for the phone's start screen, twice for iDrive's menu
- CarPlay's own sound and calls by cable too, without Bluetooth
- An Android phone can take over from an iPhone whose Bluetooth is off
- A setting for the arrival time in the cluster
- USB Wi-Fi adapters, for cars without a Wi-Fi antenna: wireless Android Auto and CarPlay over an adapter in the car's USB socket. [Which ones](INSTALL.md#usb-wi-fi-adapters)
- Google Assistant with the car's microphone
- The car's position and speed for the phones' maps
- In the cluster: Waze's speed limit from Android Auto, the song's name, the iPhone's recent calls and its call
- iDrive shows the iPhone as connected while CarPlay has the calls
- The phone's picture steps aside for side cameras and night vision
- The menu in ten languages
- Logs that are still there after a restart

Since 1.5 beta, tested in a car too:

- Settings for day / night, phone to front and the voice button, and two more picture sizes
- The status line says what the connection is doing
- Better arrows: long routes, roundabouts, left-hand traffic
- Siri and the voice of the directions at the same time; the microphone comes back if the car takes it away in a call
- The first pairing of an iPhone no longer fails now and then, and is faster

Known limits:

- Android Auto's sound and calls stay on Bluetooth, by cable too
- "Day / night: Automatic" may leave the choice to the phone: the values of the car's lights are not known yet
- The MENU button for the phone, and a controller that stays out of iDrive's menu behind the phone's picture: only with the HMI version `3D1507-490-1508J Build 38`, which is in `NBTevo_D15252I`
- The test car has a 6WA instrument cluster. Reports about the 6WB are welcome

## Install

- **With the Windows installer** from the Releases page. It is free, and its source is in [installer](installer/README.md).
- **By hand**, with programs you built yourself.

Both ways are in [INSTALL.md](INSTALL.md), step by step.

## Build and contribute

You do not have to be a programmer to help. The most useful thing right now is a **report from another car**.

| | |
|---|---|
| [CONTRIBUTING.md](CONTRIBUTING.md) | How to report, where help is needed, how to send a change |
| [TESTING.md](TESTING.md) | What to try in a car |
| [BUILDING.md](BUILDING.md) | Build the programs and run the tests |
| [How it works](app/docs/how-it-works.md) | What is known about this head unit, for developers |
| [The source](app/README.md) | What is in which folder |
| [The installer](installer/README.md) | How the Windows installer works and is built |
| [CHANGELOG.md](CHANGELOG.md) | What changed |

## Thanks

NBT Evo ID4 was developed for iDrive 4 by Kordoff @ [Cars Done](https://cars-done.com): the way to the screen, Bluetooth, the hotspot,
the menu entries, the hold of the controller and the installer were written for this head unit. It also uses open source work by nanaisu
([NBT-AAD](https://github.com/Sq00ky/Supra-iDrive6-Android-Auto), Android Auto) and by JayJay3071, Valentin Radu, ghreyy59, Rainer Tok and the other contributors of
[NBT Android Auto / CarPlay](https://github.com/JayJay3071/nbt-android-auto) (CarPlay and cluster). Thank you!

Please report problems of this project here, not to them.

## Licence

The source is open: read it, change it and share it. Two licences apply:

- **Most files**, so also the Android Auto program and the menu entries: PolyForm Noncommercial License 1.0.0. Free for private and other
  noncommercial use. The original's author does not allow selling it, or bundling it with anything sold.
- **The CarPlay program, the program for USB Wi-Fi adapters, the cluster code and the Windows installer**: GNU GPL version 3. The adapters' drivers and firmware
  have licences of their own.

[NOTICE.md](NOTICE.md) says which part has which licence. [THIRD-PARTY-LICENSES.txt](THIRD-PARTY-LICENSES.txt) has the licences of the
libraries.

Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)

## Use at your own risk

This changes files on your head unit. It may stop working, or stop the head unit from working, and nobody here can repair it for
you. Set it up while parked. Do not operate a phone while driving.

BMW, MINI and iDrive are trademarks of BMW AG, Rolls-Royce and its logo belong to their owner, Apple CarPlay and iPhone of Apple
Inc., Android and Android Auto of Google LLC. This project is not affiliated with or endorsed by any of them.

NBT Evo ID4 by Kordoff @ [Cars Done](https://cars-done.com).

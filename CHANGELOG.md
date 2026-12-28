# Changelog

| Version | State |
|---|---|
| 1.6 pre-release | A test build. Tested on a PC, not in a car yet |
| 1.5 beta | Tested on a PC, not in a car yet |
| 1.0 to 1.4 beta | Tested in a car |

## 1.6 pre-release

The same functions as 1.5 beta. A test build, to see that everything still works in a car.

- The Android Auto program is smaller and does the same as before

## 1.5 beta

New:

- Settings: "Day / night: Automatic / Day / Night". Automatic follows the car's lights once their values can be read, until then the phone decides
- Settings: "Phone to front: Always / At start / Never": whether a phone that connects takes the screen
- Settings: "Voice button held: Phone / Car"
- Settings: Android Auto's picture size in five steps: Smallest, Small, Medium, Normal, Large
- The status line says which step a connection is at, for example "CarPlay: the iPhone joins the Wi-Fi"
- Siri and the voice of the directions can speak at the same time
- A Windows installer of its own, with its source

Fixed:

- The first pairing of an iPhone failed about once in 128 times. It is also faster now
- The car setting its clock while CarPlay runs no longer disturbs the connection
- Long CarPlay routes: arrows after the 64th turn, lanes after the 16th lane picture
- CarPlay's arrows: roundabouts by the number of the exit, ramps, U-turns and roundabouts in left-hand traffic. Turns the iPhone has not
  described yet show no arrow instead of a wrong one
- The microphone is opened again when the car takes it away in a call, or refuses it at first
- The logs in memory have a size limit
- Small state files can no longer be read half written

## 1.4 beta

New:

- Android Auto's picture moves evenly over Wi-Fi: each picture is shown when it is due, held 60 ms at most (`NBT_VIDEO_SMOOTH=0` turns it off)
- The steering wheel's phone button answers and ends calls over CarPlay. Only without a cable, with CarPlay's own sound
- CarPlay's pictures take less work

Fixed:

- Waze's arrow, distance and speed limit on CarPlay were not found with "Driver's side: Right"
- An iPhone that falls behind no longer holds up the keys or a new connection. Quick turns of the knob are added up, and an iPhone that has
  stopped answering is given up after 20 s
- The arrival time in the cluster no longer runs away while the phone sends nothing new
- An old CarPlay connection can no longer get in the way of the next one

## 1.3 beta

New:

- CarPlay's own sound without a cable: music, Siri, directions and calls. If the car refuses it, the sound goes back to Bluetooth
- Menu row "Sound and calls: CarPlay / Bluetooth", for Apple CarPlay only
- The microphone is turned down while the other person speaks, against echo
- MEDIA, TEL and NAV work the phone from the start while its picture is on the screen: what is playing, the phone app, the navigation app. The
  menu row can still give them to iDrive
- NAV, and MEDIA pressed twice, bring the phone's picture back from iDrive's own screens
- The steering wheel's roller changes songs while CarPlay's own sound plays: up next, down previous, press play / pause
  (`NBT_WHEEL_SONGS=0` turns it off)
- Waze's street names in the cluster, Latin and Cyrillic (`NBT_WAZE_NAMES=0` turns them off)
- The speed limit in the cluster is a round sign with a red ring
- New page **Settings** in both menu entries, one choice for both phones: speed limit in the cluster, driver's side, car brand BMW / MINI /
  Rolls-Royce (the icon on CarPlay's home screen, and what Android Auto is told). For Android Auto also the picture size

Fixed:

- TEL opened the phone's map instead of its phone app
- CarPlay by cable: a network fault no longer crashes the CarPlay program

By cable, sound and calls stay on Bluetooth.

## 1.2 beta

New:

- The MEDIA, TEL and NAV keys can work the phone (menu row)
- BACK with nothing to go back to opens the phone's home screen, in Android Auto and CarPlay
- Instrument cluster: its type is found automatically (Off / Automatic / 6WA / 6WB), new arrows, and the arrival time
- Waze on CarPlay: arrow, distance and speed limit are read off the picture
- CarPlay picture for MINI screens (`NBT_MINI=1`)
- Protection against restart loops: after three quick restarts in a row, the head unit starts once without Android Auto and CarPlay

Fixed:

- The controller no longer moves iDrive's menu behind the phone's picture, also in a call
- iPhone 17 / 18 Pro stay connected on the cable
- Two security holes in CarPlay's connection closed

## 1.1 beta

New:

- Apple CarPlay and Android Auto by cable
- Menu row "Connection: Wireless / Wired (USB)" in both menu entries

## 1.0 beta

The first version:

- Android Auto and Apple CarPlay without a cable, over the car's own hotspot, each with its own menu entry
- Directions in the instrument cluster

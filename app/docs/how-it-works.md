# How it works on iDrive 4

For developers: what is known about this head unit, and why the programs do things the way they do.

The project also runs on `NBTevo_E15351B` and `NBTevo_E16382A`, but the details here come from **one car**: `NBTevo_D15252I`, HMI `3D1507-490-1508J Build 38`, 6WA instrument cluster. Versions 1.0 to 1.4 beta ran in it. Points
marked **(open)** were read in BMW's programs or tested on a PC, and not confirmed one by one in the car. If you can confirm or
correct one, please [tell us](../../CONTRIBUTING.md).

## The parts

```
phone --Wi-Fi or USB--> nbt-aad      Android Auto; owns the picture, the controller, Bluetooth and the hotspot
iPhone -Wi-Fi or USB--> nbt-carplay  CarPlay; hands its picture to nbt-aad
                          |
iDrive menu: NbtAad4, NbtCarPlay4 --> aa.sh starts and stops the programs
```

| Part | Source | What it does |
|---|---|---|
| `nbt-aad` | `app/src` | Android Auto session, H.264 to the screen, controller and buttons, Bluetooth helper, instrument cluster |
| `nbt-carplay` | `app/src/carplay` | CarPlay session, sound, microphone, iPhone by cable |
| `libNbtAad4.so`, `libNbtCarPlay4.so` | `app/rhmiapp_id4` | The two menu entries. They run inside iDrive |
| `aa.sh` | `app/tools/id4_test` | Start, stop, restart, settings, reboot |

## The head unit

| | |
|---|---|
| Hardware | OMAP5, 2x Cortex-A15 at 1.5 GHz, 2 GB memory, QNX 6.5.0 |
| Screen | 1280x480. iDrive is surface 256 on layer `0x80000000` |
| Two processors | SSH ends on `hu-jacinto`. iDrive, Bluetooth, the hotspot, USB and our programs are on `hu-omap` |

- The files of `hu-omap` are under `/net/hu-omap`. Links below `/opt` and `/var` do not resolve there: use `/net/hu-omap/fs/sda0/opt/...`
  (system, read only) and `/net/hu-omap/fs/sda1/opt/hmi/data/ID4` (the same as `/var/opt/hmi/data/rw`, writable).
- `on -f /net/hu-omap CMD` runs a command there.
- SSH is OpenSSH 5.2: `ssh-rsa` host key, `hmac-sha1`.
- Missing: `date`, `cksum`, `touch`, `head`, `tail`, `wc`, `dirname`. `grep` has no `\|`.
- `libc.so.3` has no `popen` / `pclose` (see `tools/nosdk/popen.c`). Link the GNU `libstdc++.so.6`.
- A library that iDrive has open cannot be written over ("Resource busy"). Renaming a new file over it works.
- `/dev/shmem` has no rename. Small state files there are written in one `write()`, filled up with line ends to the old length, then cut.
- Restart: `OnOffDSICommander ecureset` on `hu-jacinto`, BMW's own planned restart ([idrive-reboot.md](idrive-reboot.md)). **Never `/sbin/shutdown`.**

## Menu entries

- iDrive reads `Plugins/<Name>/<Name>.manifest` when it starts. A new or changed entry needs a restart of the head unit. A changed program
  only needs Restart in the menu.
- An app can have exactly one top page.
- The app framework is the one of 2015: `PluginApp` takes four arguments and its virtual table has 28 slots. The slots are compared with the
  framework's own functions at load. On other software there is then no entry, instead of a wrong call inside iDrive.
- An entry that did not get through its start switches itself off (file `crashed` in its folder). Installing again gives it a new try.

## Controller and buttons

- The controller always reaches iDrive too. So the menu entry puts its own function into the event queue of iDrive's main thread (virtual function
  7 of `CHmiProcUnit`, `0xac9530` in this HMI) and leaves out turn, push, tilts and BACK while a phone's picture is on the screen. MENU and OPTION
  always go through.
- It is put in only if the code at all known places is byte for byte the known one. **Another HMI version needs its own addresses**
  (`rhmiapp_id4/idrive_key_hold.hpp`). Without them iDrive's menu moves behind the phone's picture.
- `nbt-aad` has to renew it: after 1.5 s without a sign of it, iDrive has the controller back. If iDrive goes down twice within 20 s, the file
  `keyhold-crashed` turns it off for good. The file `no-key-hold` does that by hand.
- MEDIA, TEL and NAV work the phone while it is on the screen. The TEL button comes as key bit 6, which the decoder calls MAP **(open)**.
- The steering wheel's phone button is MOST message 15/02 function 400, the roller C30 / C31.

## Picture

- iDrive 4 has none of the `mm-renderer` parts that NBT-AAD uses on iDrive 6. The picture goes through the OMAP5's own decoder instead
  (`libdce.so.1`, `src/video/dce_player.cpp`), straight into the buffers of an NV12 window: no copy, no conversion.
  1280x720 at 30 pictures a second takes about 6 ms per picture. `tools/dce_bench` measures it.
- The phone draws 1280x720 with everything that matters in the top 480 rows.
- **The reversing camera needs the same video pipeline.** Decoder and window exist only while a phone may be on the screen. Reverse gear, parking
  view, a camera, or a lost connection to the car close them. If the decoder stops answering, the program ends itself so that the camera gets the pipeline.
- iDrive changes its layer order on its own, for example for a call. The picture is put back.
- `src/video/frame_pace.h` holds early pictures back for up to 60 ms, so that uneven ones over Wi-Fi are shown evenly.
- Day / night, Automatic: the values of `controls.headlights` and `controls.lights` are **not known yet**. They are in the menu entry's log.

## Bluetooth and hotspot

- The Bluetooth service takes only one service that phones can call (type DevB). Android Auto has it. CarPlay's are only published (DevA), and the
  car calls the iPhone.
- Withdraw a service **before** disconnecting its phone. The other way round the phone is back at once.
- An iPhone has one iAP2 link, and BMW's music program takes it right after pairing. To get it: `BSS_GAP_ServiceDisconnect` for `BtCtrl` / `IAP1`,
  then `BSS_USPP_Connect`.
- The car's own hotspot settings are saved before ours are set, and put back on Stop (`src/id4_bt.cpp`).
- The firewall lets phones in on TCP 80, 8082 and 8100 and on UDP 53 only, and is **not changed**. 80 is BMW's, CarPlay uses 8082, Android Auto 8100.

## CarPlay

- The Apple chip is at `/dev/i2c/i2c_1/acp` on `hu-omap`. Its certificate ended in 2022; the iPhone accepts it.
  `acp: write of register 0x10 failed` in the log is harmless.
- Start: iAP2 link, identification, authentication, hotspot name and password (5702 / 5703), start (4301), then pairing and an encrypted session.
- iOS offers sound only as a full set: music, Siri, directions and calls together.
- **Sound without a cable:** UDP 53 on the car's address is taken, so CarPlay gets a second address on the hotspot's network and
  sends sound, microphone and clock over port 53 there. The sound goes to `input_stereo_3`, with connection `b8` of BMW's ConnectionMaster (MOST function
  block 03, build 0x053, remove 0x054).
- During such a session the car's own hands-free and music links to the iPhone are closed, and asked for again afterwards.
- After three refusals of the sound in a row, the next session leaves sound and calls on Bluetooth.
- The microphone has no echo canceller of the car's in its way, so it is turned down while the other person speaks.

## By cable

- Android Auto uses USB accessory mode (`src/usb_direct.cpp`, `src/usb_accessory.cpp`). iPhones are never touched by it.
- For an iPhone, BMW's iPod handler is ended first, then the iPhone is asked for its CarPlay mode (request 0x52). It leaves and comes back; the car stays
  the USB host. "Trust This Computer?" is asked once.
- CarPlay's network over the cable is the program's own (lwIP). The car's network and firewall are not used.
- BMW's USB program grants extra current, which makes some iPhones leave USB again. `cp_power.c` takes it back.
- Sound and calls stay on Bluetooth, so the phone has to be paired too.

## Instrument cluster

- 6WA or 6WB is told from the cluster's answers. Only the 6WA was seen in a car **(6WB open)**.
- Waze on CarPlay gives the car no directions. Its turn card, street name and speed limit are read off the picture (`src/cluster/screen_nav.cpp`), at low
  priority and only while the Cluster row is on. A street name is shown only if every letter is clear, and is never written to a log.

## Switches for testing

One `NBT_NAME=value` per line in the file `settings` in the folder `NbtAad4` on the head unit. They count from the next Restart and go over the menu's Settings page.

| Switch | |
|---|---|
| `NBT_VIDEO_SMOOTH=0` | Show pictures as they come |
| `NBT_WAZE=0` | Read nothing off the picture |
| `NBT_WAZE_NAMES=0` | No street names from Waze |
| `NBT_SPEED_LIMIT=0` | No speed limit sign |

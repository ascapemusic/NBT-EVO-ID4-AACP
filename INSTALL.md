# Installing

There are two ways: **A, the Windows installer**, or **B, by hand**, with the zip from the release or with programs you built yourself. Both put
the same files on the head unit.

## Before you start

- **NBT Evo with iDrive 4.** For other head units see the [README](README.md#is-it-for-my-car).
- **Root access over SSH** has to be open on the head unit. This project does not open it for you.
- A laptop and an **ENET cable** (Ethernet to the car's OBD socket).
- Park the car, gear in P, ignition on, with a battery charger if you have one.
- Know who can restore the head unit if something goes wrong. This is a beta.

Nothing of BMW's is changed. Everything goes into two new folders in iDrive's writable data:
`/var/opt/hmi/data/rw/Plugins/NbtAad4` and `.../NbtCarPlay4`.

**Never run `/sbin/shutdown` on the head unit.** On the original NBT it can lock the unit until the car battery is disconnected.

## A. With the Windows installer

1. Download the installer from the **Releases** page. Compare its SHA-256 with the one on that page:

   ```powershell
   Get-FileHash .\NBT-Evo-ID4-Installer-1.6-pre-release.exe
   ```

2. Start it. It is not signed, so Windows warns you: *More info*, then *Run anyway*.
3. Connect the laptop to the car with the ENET cable.
4. Check the IP address (`169.254.199.99` is filled in, the usual one) and type the head unit's root password.
5. Press **Install / Update** and confirm that the car is parked.
6. The installer checks the head unit, copies the files next to the old ones, reads every one back, and only then switches over. After that the
   head unit restarts: the screen goes dark for about a minute.

If it tells you about a **new software version**, your head unit has a software version that nobody has tried yet. You can go on and uninstall later; please
[report](CONTRIBUTING.md#report-how-it-works-in-your-car) how it went.

An update works the same way. Your settings in the car are kept.

## B. By hand

For people who are at home on a command line. There are two sources for the files:

- **The zip from the Releases page**, `NBT-Evo-ID4-1.6-pre-release-manual.zip`. Unpack it and follow its `README.txt`: the same steps as here, with the paths
  in the zip.
- **Your own build.** First [build the programs](BUILDING.md); they are then in `out`. The easiest way from there is to run the
  [installer from its source](installer/README.md). Without it, follow the steps below.

Everything runs in **Git Bash**:

**1. Connect.** Log in once and leave this window open. `ADDRESS` is the head unit's IP address:

```sh
ssh -M -N -S /tmp/nbt.sock -o ServerAliveInterval=15 -o HostKeyAlgorithms=+ssh-rsa -m hmac-sha1 root@ADDRESS
```

In a second Git Bash window, in the folder of this file:

```sh
export SOCK=/tmp/nbt.sock HOST=root@ADDRESS
cd app/tools/id4_test
```

**2. Copy.** Android Auto:

```sh
./menu.sh install ../../../out/menu/NbtAad4
./menu.sh install-aa ../../../out/daemon/nbt-aad
```

CarPlay, in addition. It needs Android Auto's folder too, because both share the programs in it:

```sh
./menu.sh install ../../../out/menu/NbtCarPlay4
./menu.sh install-carplay ../../../out/carplay/nbt-carplay
```

Every file is read back and compared.

**3. Restart** the head unit the way you normally do. iDrive reads new menu entries only when it starts.

## First use

1. Pair the phone with the car over Bluetooth, as usual. This is needed for the cable too: sound and calls go over it there.
2. Open **Multimedia** and choose **Android Auto** or **Apple CarPlay**, then **Open**.
3. Without a cable: turn on Wi-Fi on the phone. With a cable: set **Connection** to *Wired (USB)*, press **Restart**, then plug the phone in.
4. On an iPhone, tap *Trust* and *Use CarPlay* when it asks.

## The menu

| Row | What it does |
|---|---|
| Open | Brings the phone to the screen |
| Restart / Stop | Only for this entry; the other one keeps running |
| Start with the car | Starts by itself after iDrive |
| Connection | Wireless or Wired (USB). Counts from the next Restart of this entry |
| Sound and calls | Apple CarPlay only: over CarPlay itself, or over the car's Bluetooth. By cable it is always Bluetooth |
| Cluster | Directions in the instrument cluster: Off, Automatic, 6WA or 6WB |
| MEDIA, TEL, NAV keys | They work the phone while it is on the screen, or always iDrive |
| Settings | One page for both entries, see below |
| Reboot head unit | Press twice. Refused while a gear is engaged |

**Settings:** day or night look, whether a phone that connects takes the screen, who gets the held voice button, speed limit sign in the
cluster, driver's side, car brand (the icon on CarPlay's home screen) and the picture size of Android Auto. Some count only after Restart.

While it runs, the car's hotspot has settings of its own. Stop gives the car its settings back.

## Uninstall

**With the installer:** press **Uninstall**. The menu entries are gone after the next restart of the head unit.

**By hand:** press **Stop** in both menu entries first, so that the car gets its hotspot settings back. Then:

```sh
ENTRY=carplay ./menu.sh remove
./menu.sh remove-aa
./menu.sh remove
```

`remove-aa` refuses as long as the car's own hotspot settings are not back. In that case do not go on with `remove`: restart the head unit and
try again.

## If something does not work

| What you see | What to do |
|---|---|
| The installer finds no head unit | Cable, ignition and IP address. Is SSH open? |
| "The head unit did not accept the password" | The root password is not right |
| No menu entry after the restart | Save the logs, then install again: an entry that failed to start switches itself off, and installing gives it a new try. On software nobody has tried, the entries may not appear at all |
| The phone does not connect | Restart in the menu entry. If that does not help, delete the phone in the car and the car on the phone, and pair again |
| By cable: no sound | The phone also has to be connected by Bluetooth |
| "Not removed: the car's own hotspot settings could not be put back" | Restart the head unit, then uninstall again |

### Save the logs

**Before you restart the head unit**: most of them are gone after it.

**With the installer:** press **Save logs**. It takes out passwords, addresses and the VIN as far as it knows them.

**By hand:**

```sh
./menu.sh status
./menu.sh log
ENTRY=carplay ./menu.sh log
for f in nbt-aad nbt-aad-id4-cp; do ssh -S $SOCK -O proxy $HOST "cat /net/hu-omap/dev/shmem/$f.log" </dev/null > $f.log; done
```

**Look through a log before you post it.** Take out names, addresses and the car's VIN. Never post `ap.bak`, `ap.key`, `*-ap.cfg`, `*-ap.bak` or `*-cp.cfg`: they
hold the hotspot's password. How to report a problem: [CONTRIBUTING.md](CONTRIBUTING.md).

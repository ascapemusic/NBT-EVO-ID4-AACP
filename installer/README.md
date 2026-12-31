# The Windows installer

Puts Android Auto and Apple CarPlay on an NBT Evo with iDrive 4, over the ENET cable. It covers this project and nothing else. How to use it:
[INSTALL.md](../INSTALL.md).

| File | What |
|---|---|
| `app.py` | The window, and the command line |
| `finder.py` | Finds the head unit's IP address on the cable |
| `headunit.py` | Everything that happens on the head unit |
| `make_package.py` | Collects the built programs into `out/installer/package` |
| `build.ps1` | Makes the exe |
| `make_zip.py` | Makes the zip for an installation by hand; `manual.txt` is its `README.txt` |
| `tests/test_installer.py` | Tests with a pretend head unit |

## Run it from the source

Build the programs first ([BUILDING.md](../BUILDING.md)). Then, in this folder:

```powershell
pip install -r requirements.txt
```

```powershell
python make_package.py
```

```powershell
python app.py
```

Without a window: `python app.py check`, `install`, `logs`, `restart` or `uninstall`, with `--host` for an address of your own; without it the head unit is looked for. `check` only reads. `install --no-wifi-adapter` leaves out the files for USB Wi-Fi adapters.

## Make the exe

After `make_package.py`:

```powershell
powershell -ExecutionPolicy Bypass -File build.ps1
```

The result is `out/installer/NBT-Evo-ID4-Installer-<version>.exe`, with its SHA-256 on the screen.

## Make the zip for an installation by hand

Also after `make_package.py`:

```powershell
python make_zip.py
```

The result is `out/installer/NBT-Evo-ID4-<version>-manual.zip`, with the same 15 files as in the exe. A release gets both.

## Tests

No car needed. The pretend head unit is a real SSH server whose commands run in a folder on your PC. On Windows it uses the shell of Git for
Windows. The tests take a few minutes, and one of them opens the window for a moment:

```powershell
python tests/test_installer.py
```

## What it does on the head unit

1. It checks that this is an NBT Evo with iDrive 4. On any other head unit it stops, and has changed nothing. The same if there is not
   enough free space for the new files next to the old ones. If the navigation's recorded trips fill the disk, it offers to move them to the
   head unit's hard disk (`move_trips` in `headunit.py`), restarts the head unit, and the installation is done with the next press of Install.
2. It copies the 15 files next to the old ones and reads each one back.
3. Only when all are right, it switches over by renaming. iDrive's two `.manifest` files come last.
4. It reads everything once more.
5. `aa.sh reboot` restarts the head unit. It refuses while a software update runs.

Everything is in the folders `NbtAad4` and `NbtCarPlay4`. The file `.installed-by-nbt-aad` marks them, and the installer never touches a folder without it.

## Please keep

- No password in the source, in a log or in a test.
- Once this PC knows a head unit, the password only goes to one whose SSH key it knows, or after a yes (`KeyCheck` in `headunit.py`). For the very first one there is nothing to compare with.
- The password goes out over the car's cable when the head unit was found there. For a typed address the adapter can be a guess; if nobody answers there, another way is only tried after a yes.
- The search in `finder.py` never logs in, and never leaves the car's cable: no home networks, Wi-Fi or VPNs.
- Nothing is written before the head unit was checked, and nothing outside the two folders, except by `move_trips` after a yes. The tests watch this.
- Never `/sbin/shutdown`.
- A head unit software that was tried and works goes into `KNOWN_SOFTWARE` in `headunit.py`.

## Licence

GPL-3.0-only. The Cars Done name, the logo in `assets` and the contact buttons (`CONTACT` in `app.py`) are for the original: if you publish your own
version, use your own.

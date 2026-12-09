# Installing RETRO DIAMOND 9 on a TI-Nspire CX II (with a Chromebook)

This guide assumes you have:
- a **TI-Nspire CX II** (regular, non-CAS)
- a **Chromebook** with the Chrome browser
- the calculator's **USB cable**

You don't need a programming setup. Everything below happens in the browser
and on the calculator.

RETRO DIAMOND 9 is a native program, so the calculator needs **Ndless**
first. Ndless is the community-made program loader for the TI-Nspire.
Without it, the calculator only opens TI's own documents.

> **Read this first.** Ndless only works on certain OS versions, and TI's
> updates sometimes stop it from working. Check your OS version (Step 1)
> before installing or updating anything. If the TI software offers an OS
> update, decline it unless you know Ndless supports the new version.

Steps:
- [Step 1: Find your calculator's OS version](#step-1-find-your-calculators-os-version)
- [Step 2: Get the files](#step-2-get-the-files)
- [Step 3: Connect the calculator to TI-Nspire CX II Connect](#step-3-connect-the-calculator-to-ti-nspire-cx-ii-connect)
- [Step 4: Install Ndless](#step-4-install-ndless)
- [Step 5: Copy the game](#step-5-copy-the-game)
- [Step 6: Play](#step-6-play)
- [Troubleshooting](#troubleshooting)
- [Uninstalling](#uninstalling)

## Step 1: Find your calculator's OS version

1. Turn the calculator on and press the **home** key (the house symbol, also labeled **on**).
2. Open **Settings**, then **Status**.
3. Write down the **OS version**, for example `6.2.0.333`.

The Ndless README in the official repository
(<https://github.com/ndless-nspire/Ndless>, version this game was built
against) lists these supported versions for the **CX II family**:

| CX II OS version | Ndless installer file |
|---|---|
| 5.2.0.771 or 5.3.0.564 | `ndless_installer_5.2.0-5.3.0.tns` |
| 6.2.0.333 or 6.4.0.74 | `ndless_installer_4.5.5-6.2.0-6.4.0.tns` |

Newer Ndless releases may support more versions. Check
<https://ndless.me> or the README at
<https://github.com/ndless-nspire/Ndless> for the current list.

- **Your version is listed:** continue with Step 2.
- **It isn't listed:** Ndless (and therefore this game) can't run on your
  calculator yet. Don't try random installers. Wait for an Ndless release
  that supports your OS. TI often prevents going back to older OS versions,
  so a downgrade may not be possible.

## Step 2: Get the files

On the Chromebook, download:

1. **The game:** `RetroDiamond9.tns`, from this repository's `dist/` folder.
   On GitHub, open `RetroDiamond9/dist/RetroDiamond9.tns` and click the
   download (raw) button. It's about 150 KB.
2. **Ndless:** the latest release from <https://ndless.me> (or the
   *Releases* page of <https://github.com/ndless-nspire/Ndless>). It comes as
   a `.zip`. Open it in the Chromebook's **Files** app and copy out:
   - the installer for your OS version (see the table above)
   - `ndless_resources.tns`

All files should now be in your **Downloads** folder.

## Step 3: Connect the calculator to TI-Nspire CX II Connect

TI-Nspire CX II Connect is TI's free web app for Chromebooks. It runs in
Chrome and talks to the calculator over USB.

1. Open Chrome and go to **<https://nspireconnect.ti.com>**.
2. Turn the calculator on and connect it to the Chromebook with the USB
   cable.
3. In the web app, choose to connect a calculator. Chrome shows a
   device-picker window: select your **TI-Nspire CX II** and click
   **Connect**. If the app asks for permission to access the device, allow it.
4. The app shows the calculator's folders and documents. If it offers an
   **OS update**, see the warning at the top of this guide before accepting.

## Step 4: Install Ndless

These steps follow the official Ndless instructions for the CX II.

1. In TI-Nspire CX II Connect, create a folder named **`ndless`** at the
   top level of the calculator (lowercase, no spaces).
2. Send these two files into the `ndless` folder, using the app's send/upload
   button or by dragging them in from the Files app:
   - the installer for your OS version, e.g. `ndless_installer_4.5.5-6.2.0-6.4.0.tns`
   - `ndless_resources.tns`
3. On the calculator press **home**, open **My Documents**, open the
   **ndless** folder, select the **installer** and press **enter**.
   - **OS 6.2.0.333 / 6.4.0.74:** when asked, press any letter or number key
     and wait. If the calculator reboots or the install fails, open the
     installer again; the Ndless README says to keep trying until it works.
   - **OS 5.2.0.771 / 5.3.0.564:** just wait.
4. A message confirms that Ndless is installed.

**Important:** a normal Ndless installation lasts **until the calculator
reboots** (a reset or an empty battery). After a reboot, run the installer
again before playing. The Ndless README also describes an optional
*persistent installation* for OS 6.2/6.4, which loads Ndless automatically
at startup. Read the Ndless README's warnings before using it.

## Step 5: Copy the game

1. In TI-Nspire CX II Connect, open any folder on the calculator. For
   example, create a folder named **Games**.
2. Send **`RetroDiamond9.tns`** into it.

That is the only file the game needs. Don't rename the extension.

## Step 6: Play

1. Make sure Ndless is installed (Step 4; repeat it after a reboot).
2. Press **home**, open **My Documents**, open the folder from Step 5,
   select **RetroDiamond9** and press **enter**.
3. On the title screen press **enter**. Choose **PLAY BALL** for a full game.
4. To quit: **esc** opens the pause menu → **QUIT TO MENU**, then **QUIT** on
   the main menu. **esc** on the title screen also exits.

The first time you quit or change settings, the game creates `rd9save_a.tns`
and `rd9save_b.tns` next to itself. They hold your settings and statistics.
Keep them in the same folder as the game. They aren't documents and can't be
opened, which is normal.

Controls and gameplay are explained in [README.md](README.md#controls) and
on the in-game **CONTROLS** screen.

### If the game runs slowly

The frame rate on a real calculator hasn't been measured yet. If the game
feels sluggish:
1. Open **SETTINGS** (main menu) and set **GRAPHICS** to **LOW**.
2. If it's still slow, turn **LOW-RES MODE** on.
3. Run **RUN BENCHMARK** after each change to see the measured frame rate.

If you write down the benchmark numbers, they can go into
[PERFORMANCE.md](PERFORMANCE.md).

## Troubleshooting

| Problem | What to do |
|---|---|
| Opening `RetroDiamond9.tns` shows an error or a document that won't open | Ndless isn't installed (or the calculator rebooted). Run the Ndless installer again (Step 4). |
| The Ndless installer fails or the calculator reboots | For OS 6.2/6.4, try the installer again a few times, as the Ndless README says. Make sure both Ndless files are in a top-level folder named exactly `ndless`. |
| My OS version isn't in the table | Ndless doesn't support it yet. Check <https://ndless.me> for a newer release. |
| Chrome doesn't list the calculator | Use a data-capable USB cable, turn the calculator on, unplug and replug it, and reload the web page. |
| The game says "WARNING: TIMER NOT VERIFIED" in the benchmark | The hardware timer couldn't be read, so the game paces itself at a fixed 30 FPS. It still plays. Please report it. |
| Settings aren't remembered | Check that the calculator has free storage, and that the game's folder isn't read-only. The Settings screen shows the save status (e.g. `SAVED SLOT A`). |

### Other ways to transfer files

TI-Nspire CX II Connect is the simplest option on a Chromebook. On a
Windows or Mac computer, the official TI-Nspire CX Student Software (or
Teacher Software) can send the same `.tns` files to the calculator.

## Uninstalling

- **Game:** delete `RetroDiamond9.tns` and the two `rd9save_*.tns` files
  from the calculator (in My Documents, or in TI-Nspire CX II Connect).
- **Ndless:** the README says to run `ndless_resources.tns` and choose
  **Yes**; the calculator then reboots. A normal (non-persistent) install
  also disappears on every reboot.

## Rebuilding the game yourself (optional)

Not needed for playing. Building on a Chromebook works in the **Linux
development environment**. Turn it on under ChromeOS Settings → Advanced →
Developers; that gives you a Debian terminal. Then:

```bash
sudo apt-get install -y git make g++
```

```bash
git clone <this repository> && cd <repository>/RetroDiamond9
```

```bash
make test
```

```bash
tools/setup_ndless_sdk.sh ~/ndless
```

```bash
make NDLESS_SDK=~/ndless/ndless-sdk
```

`make test` needs nothing beyond `g++` and `make`. The SDK setup takes 1–3
hours and about 6 GB of disk space, because it compiles GCC for the
calculator. The result is `dist/RetroDiamond9.tns`; transfer it as in Step 5.
To get files out of the Linux environment, use the Chromebook's **Files**
app → **Linux files**.

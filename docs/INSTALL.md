# Install CoralFlower Hybrid on the FM-1

You install at your own risk. This version was tried on one real FM-1 on 28 December 2026, with a short check.

You need:

- the file `coralflower-hybrid-7.fwsc` from the release page
- an FM-1 with a charged battery
- a computer with Chrome or Edge
- a USB data cable, connected directly to the computer and not through a hub

**Note:** The web pages in this guide belong to other projects. Their words can change. Please do not ask these projects for help with CoralFlower Hybrid.

## Before you install

1. Open <https://ficusficusov.github.io/CoralFlower/> in Chrome or Edge.
2. If the FM-1 has CoralFlower, ChoralRoot or Felucca, open **Back up and restore** and press **Back up**.
3. Make sure that the backup file is on your computer.

**Note:** The page cannot make a backup of your sounds in the firmware of the manufacturer.

## Install

First find out which way you need.

| What is on the FM-1 now | Your way |
|---|---|
| The firmware of the manufacturer (M-VAVE), the normal CoralFlower, ChoralRoot, Felucca 1.0 or newer, Melodee | Way A |
| RemoteFM1 | Way B |
| Something else | Way C |

### Way A: with the CoralFlower web page

1. Close all other music software on the computer.
2. Charge the FM-1 and switch it on.
3. Connect the FM-1 to the computer with a USB data cable. Do not use a hub.
4. Open <https://ficusficusov.github.io/CoralFlower/> in Chrome or Edge.
5. Open **Another version, or a build of your own**. It is in the lower part of the page.
6. Press **Choose a .fwsc file**.
7. Select the file `coralflower-hybrid-7.fwsc`.
8. Make sure that the page shows this file name. If it shows only a CoralFlower number such as 8.1, choose the file again.
9. Press **Install on your FM-1** in this part of the page.
10. Allow MIDI if the browser asks.
11. Wait until the page says that it is done and the FM-1 starts again. This takes about one minute.
12. Make sure that the start screen shows **CoralFlower Hybrid 7**.
13. If you made a backup, open **Back up and restore**, choose the backup file and press **Restore**.

**Caution:** Do not disconnect the cable, close the page or switch off the FM-1 during steps 9 to 11.

**Caution:** The large button at the top of the page installs the newest normal CoralFlower if you did not choose a file. That is a different version, without the cat, the dog and the recorded piano. If this happens, start again with step 5.

### Way B: from RemoteFM1

1. Close all other music software on the computer.
2. Switch on the FM-1 and connect it to the computer with a USB data cable.
3. Open <https://remotefm1.com/installer/> in Chrome or Edge.
4. Go to **Install a package file from here**.
5. Select the file `coralflower-hybrid-7.fwsc`.
6. Press **Install this file**.
7. Wait until the FM-1 starts again.
8. Make sure that the start screen shows **CoralFlower Hybrid 7**.

### Way C: from another firmware

1. Go back to the firmware of the manufacturer (version V15). Use the installer or the instructions of the firmware that is on the FM-1 now. The file `FM-1.fwsc` is on <https://www.m-vave.com/download>.
2. Make sure that the FM-1 starts with the firmware of the manufacturer.
3. Do the steps of way A.

## If the installation stops

1. Connect the cable again. Do not switch the FM-1 off if it is still on.
2. Do the installation again with the same file.
3. If the page does not find the FM-1, open **Device not found, or the install stopped?** on the CoralFlower web page. Follow the steps there.

**Note:** If the screen stays black and the computer shows a disk with the name **WL82 UBOOT1.00**, do not format this disk. The same part of the web page says what to do.

## If you want the firmware of the manufacturer

1. Open <https://ficusficusov.github.io/CoralFlower/> in Chrome or Edge.
2. Open **Return to the official firmware**.
3. Follow the steps there. The page makes a backup first.

## Try other firmware without a risk

There are many other free firmwares for the FM-1. You do not need to install them to try them. Use **RemoteFM1** first.

### In the browser, without the FM-1

1. Open <https://remotefm1.com> on a computer, in Chrome or Edge.
2. Pick a firmware.
3. Press **Play**.
4. Play with the mouse or with the computer keyboard.

### In the browser, with this FM-1 as the instrument

CoralFlower Hybrid understands RemoteFM1. You do not need to install anything on the FM-1. The firmware runs on the computer, and the FM-1 is its keyboard and its screen. CoralFlower Hybrid stays on the FM-1.

1. Close all other music software on the computer.
2. Switch on the FM-1.
3. Connect the FM-1 to the computer with a USB data cable. Do not use a hub.
4. Open <https://remotefm1.com> in Chrome or Edge.
5. Pick a firmware.
6. Press **Connect FM-1**.
7. Allow MIDI if the browser asks.
8. Make sure that the FM-1 shows the screen of the other firmware.
9. Play on the FM-1. The sound comes from the computer.
10. Close the browser page when you are finished.
11. Make sure that the FM-1 shows CoralFlower again. If it does not, switch it off and on.

**Note:** This works only with the USB cable, not with Bluetooth. A large change of the picture can take a moment.

## Check that a file is complete

You need this only if you are not sure about a file.

1. Open PowerShell on Windows, or Terminal on a Mac.
2. On Windows, type `Get-FileHash`, a space, and the name of the file with its folder. On a Mac, type `shasum -a 256` in place of `Get-FileHash`.
3. Press Enter.
4. Make sure that the result is this number. Capital and small letters do not matter.

```
2c9084f4511ba96c310fa3e563d666d9b819ecdca751aeee97abea21da5394ab
```

# CoralFlower Hybrid

CoralFlower Hybrid is free firmware for the **M-VAVE FM-1**. It is a fork of [CoralFlower](https://github.com/FicusFicusov/CoralFlower) by Danil Tokarev. One finger plays a whole chord, and a flower grows on the screen while you play.

![A chord with its name in the colour of its kind](docs/images/chord.png) ![The list of sounds at the grand piano](docs/images/list-piano.png)

**[Web page](https://coralflower-hybrid.pages.dev)** with pictures, both guides and the download, in English and in German.

**This is not the official CoralFlower.** Please do not report problems of this version to the author of CoralFlower. Use the page **Issues** of this repository.

## What is different from CoralFlower

CoralFlower Hybrid is based on CoralFlower 0.7.1 from November 2026. It does not have what the official versions 8.0 and later added. It adds:

- **Four sounds:** a grand piano, a cat and a dog from recordings, and an electric piano (Rhodes).
- **A list of sounds that moves.** The chosen name is large, and three names before and after it are smaller. Its colours show FM, virtual analogue and recorded sounds.
- **A second sound with HOME.** Hold HOME to go to a sound of your choice, and hold it again to go back.
- **Chord names in colour**, also for chords that you play with your whole hand.
- **Touch.** The keys can answer to how hard you play and press.
- **Voicing.** A knob moves the notes of a chord up or down while you hold it.
- **RemoteFM1.** The FM-1 can be the keyboard and the screen for other firmwares that run on the computer. CoralFlower Hybrid stays on the FM-1.

[How to play](docs/PLAY.md)

## Install, and go back

Installing is at your own risk. The steps are in [docs/INSTALL.md](docs/INSTALL.md). They use the web installer of CoralFlower and the file `coralflower-hybrid-8.fwsc` from the [release page](https://github.com/samuelwiechmann/coralflower-hybrid/releases). The same guide says how to go back to the official CoralFlower or to the firmware of the manufacturer.

## Build it

[BUILDING.md](BUILDING.md) explains the build. The source also has an older state of the code for the SMK-37. For that keyboard, use [Coral37](https://github.com/samuelwiechmann/coral37).

## Where it comes from

- **[Felucca](https://github.com/hugelton/Felucca)** by Leo Kuroshita (Hügelton Instruments): the open firmware platform
- **[ChoralRoot FM-1](https://github.com/Quixotic7/ChoralRootFM1)** by Quixotic7: chords and sensors
- **[CoralFlower](https://github.com/FicusFicusov/CoralFlower)** by Danil Tokarev: the chord instrument, the sequencer, the effects and the flower
- **[Melodee](https://github.com/keremimo/melodee)** by Kerem Kilic: the FM engine
- **[RemoteFM1](https://github.com/Quixotic7/RemoteFM1)** by Quixotic7: the protocol of the remote mode
- **Andrew Rasta** (andrii.tsyhanok): the port of CoralFlower to the SMK-37, whose code is also in this source

[LICENSING.md](LICENSING.md) lists all parts, all recordings and their licences.

## Licence

CoralFlower Hybrid is free software under the GNU General Public License, version 3 only. It comes without any warranty. It is a hobby project. It is not made, checked or supported by M-VAVE. "M-VAVE" and "FM-1" are trademarks of their owners.

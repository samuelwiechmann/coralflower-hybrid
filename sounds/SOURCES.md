# Where the recordings come from

All recordings are in the public domain or under CC0, as their source pages stated on 24 December 2026.

## Cat and dog

The folder `animals` holds the short cuts that are in the firmware. `python3 tools/smk37/gen_animals.py sounds/animals firmware/src/smk_animals.h` packs them.

| Recording | Source | Licence |
|---|---|---|
| G12-11 Collie Barking, G12-12 Small Dog Barking, G12-36 Cat Meows | https://archive.org/details/GOLD_TAPE_12_Animals (USC film sound effects, digitised by Craig Smith) | CC0 1.0 |
| R01-52 Large Dog Barking, R01-62 Single Dog Barks, R01-74 Puppy Barking and Howling, R11-45 Growling Dog, R29-57 Tiny Dog Barks | https://archive.org/details/Red_Library_Animals_Dogs (same collection) | CC0 1.0 |
| Meow cat 14 | https://bigsoundbank.com/meow-cat-14-s1902.html (Joseph Sardin) | CC0 |
| Whiskers' purr | https://commons.wikimedia.org/wiki/File:Whiskers%27_purr_edit.ogg (Adam Cuerden, edited by X!) | Public domain |
| Purring cat | https://commons.wikimedia.org/wiki/File:Purring_cat.oga (Mysid) | Public domain |

## Grand piano

- **Source:** Versilian Community Sample Library, https://github.com/sgossner/VCSL, folder `Chordophones/Zithers/Grand Piano, Steinway B/Sus`
- **Files:** `JHPiano_Sus_Close_` C3, F#3, C4, F#4, C5, F#5 and C6, each `_vl3_rr1.wav`
- **Licence:** CC0 1.0

`python3 sounds/make_piano.py firmware/src/smk_piano.h` cuts and packs the notes. Put the seven files into `sounds/originals` first. They are not in this repository, because they are 49 MB large.

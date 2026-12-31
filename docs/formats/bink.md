# Bink video (.bik)

The original's music and movies are Bink files outside the archives. `engine/bink.*` reads both parts; the format is public knowledge (FFmpeg's `bink.c`, read for facts; the code is ours).

## Where the game uses them

| Files | What |
|---|---|
| `Mods/<mod>/Music/*.bik` | music: sound with an empty 4 x 4 picture ([sound.md](sound.md#music)) |
| `Mods/<mod>/Movies/background.bik` | the menu's moving background, 320 x 180 (`BfBinkNode`, [meme.md](meme.md#drawing-the-menus-c-engine)) |
| `Movies/*.bik`, `Mods/<mod>/Movies/*.bik` | 640 x 480: EA, Dice, the intro, the legal notice |

`bf1942/game/startup.con` (each mod's own) lists what plays at the start: `renderer.playBink <file> <seconds>`. A key or mouse button ends the movie running once that many seconds have passed (EA's 1,000: never; Mac client `RenderSetup::playBink`, `renderBink`), and the next begins. They fill the window. The INTRO button plays `Movies/Intro.bik`, or the file `menu.setIntroMoviePath <mod> <file>` in the mod's `init.con` names, with the music stopped (`BfMenu::playIntro`). **Ours:** the same, and Escape ends the present one at once and leaves out the rest; the sound follows the master volume (the original's own volume is unread).

## Sound

As `engine/bink.*` reads it (**verified** against ffmpeg on `Slaughter4`, `Vehicle4` and `Menu`: same length, no sample more than 1e-6 off):

- **File**, little-endian u32: `BIK` + revision (`f`, `i` here), size − 8, pictures, largest picture, pictures again, width, height, rate and its divisor, picture flags, sound tracks. Then for each track 4 bytes (largest sound), then 4 bytes: rate (u16), flags (u16: 0x2000 stereo, 0x1000 cosine transform), then its number. Then the pictures' offsets (bit 0: key picture).
- **Picture:** for each track the size of its sound, then the size decoded and the bits; the picture follows. Bits go from the least significant up, and each block starts on a multiple of 32.
- **Block:** 2,048 samples at 44.1 kHz (1,024 under 44.1, 512 under 22.05), the last 1/16 faded into the next block. With the cosine transform each channel apart; else both, sample by sample, as one signal of twice the rate and length.
- **Coefficients:** (2 bits left out with the cosine transform) two numbers of 5 bits power, 23 value, 1 sign; a byte a band, step = e^(0.15289 x byte), at most 95; then runs of 8 values, or with a set bit 8 x one of 2, 3, 4, 5, 6, 8 … 16, 32, 64 (4 bits), each with a width (4 bits), its values and a sign after each that is not 0. Band edges are the 24 critical bands' (100 … 15,500 Hz). The scale is 2 / (√length x 32,768).

## Pictures

Revision `i`, which all the game's movies are (**verified** against ffmpeg on the 12 movies of the retail install, 700 pictures each at most: no value more than 1 off, in some tens of them).

- **Planes:** 32 bits unused, then Y, V, U, each starting on a multiple of 32 bits; 4:2:0, whole blocks of 8 x 8, BT.601 with 16 to 235.
- **Trees:** 16 fixed Huffman trees of 16 leaves (code lengths in `kTrees`; the codes are canonical but in trees 0 and 1). A tree is its number (4 bits, 0: the leaves are 0 to 15), then a bit: set, the first n + 1 values (n 3 bits, values 4 bits), the others following in order; clear, a shuffle of 1 to 4 passes (2 bits) that merges runs of 1, 2, 4, 8.
- **Values:** nine kinds, read ahead by the row: block types, big blocks' types, colours, patterns, moves in x and y, first numbers of the transform (11 bits, with a sign for changes), run lengths. A plane begins with their trees (17 for the colours: the low half's, and one for the high half after each high half). At each row of blocks a kind that is used up gives a count and that many values; count 0 ends it for the plane.
- **Blocks:** 0 as before, 1 a 16 x 16 block of twice the size, 2 moved from the picture before, 3 runs along one of 16 ways, 4 moved plus a rest, 5 transform, 6 one colour, 7 moved plus a transform, 8 two colours by a pattern, 9 raw.
- **Transform:** 8 x 8 integer cosine transform. The numbers come a bit plane at a time over a tree of groups of 4. The steps are MPEG's default intra and inter matrices x 16 factors (1, 4/3, 5/3, 2, 8/3, 3.5, 4, 5, 6, 8, 12, 17, 22, 28, 34, 44) x the transform's scale: this gives the published tables to within 1 in some 65,000.

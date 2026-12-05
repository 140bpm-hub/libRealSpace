# HD packs for 2D images

Menus, cut scenes (midgames), conversations and the CD intro are 2D pictures built in a 320x200 buffer with
256 colours. Two things make them look better on large screens:

1. **A better scaling filter** (`[Video] scale_filter` in `config.ini`), always available.
2. **HD replacement**: any image can be replaced by a PNG of any size. The game then builds the picture at
   `320x200 x hd_scale` and shows the PNG wherever that image is on screen.

The cockpit switches the 2D filter off for itself (it has its own HD path), so both features only affect
menus and scenes.

## Filters (`scale_filter`)

| Value | Look |
| --- | --- |
| `nearest` | original pixels, blocky |
| `linear` | soft, slightly blurred |
| `sharp` | crisp, evenly sized pixels: whole-number enlargement, only the last fraction is filtered |
| `smooth` | Scale4x: diagonals and curves rounded, flat areas stay sharp |
| `eagle` | SuperEagle 2x (the old `super_eagle_2x = true`) |

Without `scale_filter`, `super_eagle_2x` decides as before.

## Names

Every image gets a name from its decoded pixels: `WIDTHxHEIGHT_HASH.png`, for example
`320x200_8c1f0a3b5d7e9f21.png` (FNV-1a 64 over size and pixels). The name does not depend on the archive, the
entry or the version of the engine, so the same image always gets the same name.

If an image is shown with several palettes (faces, night scenes), a file for one palette can be added as
`WIDTHxHEIGHT_HASH_pSIG.png`. `SIG` is a hash of the colours the image uses in that palette. Without such a file
the plain name is used for all palettes.

## Getting the images

- **In the game (exact colours)**: set `hd_dump = true` or start with `NEOSC_HD_DUMP=1`, then play the scenes.
  Every image is written once to `assets/hdpack/_dump` with the palette it is shown with (RGBA, transparent
  background). Another palette for the same image adds a `_pSIG` file (at most 8 per image).
  `NEOSC_HD_DUMP=<folder>` writes to another folder.
- **All at once**: `hdextract [SC.DAT] [folder]` exports every image of the `.PAK` and `.SHP` archives of the
  CD version into `assets/hdpack/_extract/<archive>/`, with `index.csv`. It uses the default palette, so images
  of scenes with their own palette have wrong colours; the names are the same as in the game.

## Making a pack

1. Upscale the dumped PNGs (any factor; 4x matches `hd_scale = 4`). Keep the 320x200 pixel grid: do **not**
   correct the aspect ratio, the game stretches the picture to 4:3 itself.
2. Keep the transparent background; the alpha of the PNG is used.
3. Put the files, with unchanged names, into `assets/hdpack` and set `hd_replace = true`.

Images without a PNG, and any pixel that the game has drawn over since (text, lines, effects), are shown from
the original, enlarged.

## Limits

- Images drawn with a colour offset or a colour replacement are not replaced.
- Palette fades (`RSVGA::fadeOut`) show the original pixels for the duration of the fade.
- The HD picture is built on the CPU; with `hd_scale = 4` that is 1280x800 per frame, only while an HD image is
  on screen.

## Rights

Dumps, extracted images and upscales are made from your own copy of the game. Keep them on your computer; do
not commit or distribute them. Only self-made images may be shared.

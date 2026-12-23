# Fonts and characters

The fonts are 8-bit Adafruit GFX bitmap fonts. They contain the letters for Czech, German, Polish,
Slovak and Hungarian.

## Fonts in the firmware

| Font | File in `src/fonts/` | Use |
|---|---|---|
| `DepartureMono_Regular4pt8b` | `DepartureMono4pt8b.h` | Status bar and other small text |
| `DepartureMono_Regular5pt8b` | `DepartureMono5pt8b.h` | Lines, destinations, minutes |
| `DepartureMono_Condensed5pt8b` | `DepartureMonoCondensed5pt8b.h` | Long destinations, line names with 4 characters, second departure time, clock time |
| `DepartureWeather_Regular4pt8b` | `DepartureWeather4pt8b.h` | Weather icons and platform arrows |

The files are in the repository [xbach/matrix-fonts](https://github.com/xbach/matrix-fonts), which is
a Git submodule in `vendor/matrix-fonts/`. The files in `src/fonts/` are symbolic links to it.

### Font of a destination

A destination uses the regular font up to the length in this table, and the condensed font above it.

| Row shows | Characters |
|---|---|
| Minutes only | 14 |
| Platform, or two departure times | 12 |
| Platform, with **Show multiple departure times** on | 11 |

With the asterisk for air conditioning, the length is 1 character shorter. If the text is still too
long, the device cuts it, or scrolls it if **Enable scrolling** is on.

## Characters

| Language | Letters |
|---|---|
| Czech | Á Č Ď É Ě Í Ň Ó Ř Š Ť Ú Ů Ý Ž |
| Slovak | also Ä Ĺ Ľ Ô Ŕ |
| German | Ä Ö Ü ß |
| Polish | Ą Ć Ę Ł Ń Ó Ś Ź Ż |
| Hungarian | Á É Í Ó Ö Ő Ú Ü Ű |

Small letters are available too. The fonts have no € and no „ “ quotation marks, so the
device leaves these characters out.

## Text conversion

All text in the firmware is UTF-8. The fonts use ISO-8859-2, with the codes `0xA0` to `0xFF` moved
down by 32 to `0x80` to `0xDF`.

Before you print text, convert a copy of it with `utf8tocp()`:

```cpp
#include "../utils/gfxlatin2.h"

char text[64];
strlcpy(text, "Nádraží Hostivař", sizeof(text));
utf8tocp(text);
display->print(text);
```

- `utf8tocp()` changes the text in place. Keep the UTF-8 original.
- Do not convert a text twice, because the second conversion damages the accented letters.

| File | Function |
|---|---|
| `src/utils/decodeutf8.cpp` | Reads UTF-8 |
| `src/utils/gfxlatin2.cpp` | Converts a character to its font code |

## Make a font

You need a TrueType font and
[fontconvert8-iso8859-2](https://github.com/petrbrouzda/fontconvert8-iso8859-2). Build the tool as
described in its repository.

1. Convert the font. The number is the size in points:

   ```bash
   ./fontconvert MyFont.ttf 5 > MyFont5pt8b.h
   ```

2. Open the file in the
   [Adafruit GFX Font Customiser](https://tchapi.github.io/Adafruit-GFX-Font-Customiser/). Correct
   the pixels of each character. Small sizes always need this.

## Add a font to the firmware

Change the font in the submodule. Copying a file over a link in `src/fonts/` replaces the link, and
the project then has two versions of the font.

1. Copy the file to the submodule and commit it there:

   ```bash
   cp MyFont5pt8b.h vendor/matrix-fonts/
   cd vendor/matrix-fonts
   git add MyFont5pt8b.h
   git commit -m "feat: add MyFont 5pt"
   cd ../..
   ```

2. Create the link and commit the new state of the submodule:

   ```bash
   ln -s ../../vendor/matrix-fonts/MyFont5pt8b.h src/fonts/MyFont5pt8b.h
   git add vendor/matrix-fonts src/fonts/MyFont5pt8b.h
   git commit -m "feat(fonts): add MyFont 5pt"
   ```

3. Include the file in `src/display/DisplayManager.cpp`.
4. Set `fontSmall`, `fontMedium` or `fontCondensed` to the new font in the constructor of
   `DisplayManager`.
5. Build the firmware, see [BUILD.md](BUILD.md#build-and-upload).

To publish the change, open a pull request in `xbach/matrix-fonts` first, because the commit
of the submodule must be public before other people can build your branch.

## Use a newer version of the fonts

```bash
git submodule update --remote vendor/matrix-fonts
git add vendor/matrix-fonts
git commit -m "chore(fonts): update matrix-fonts"
```

## Test a font

Test the font with a text that has many accents: `Příliš žluťoučký kůň úpěl ďábelské ódy`.

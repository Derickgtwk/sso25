#!/usr/bin/env python3
"""Makes the fonts the plugin carries, from Liberation 2.1.5 (https://github.com/liberationfonts), SIL OFL 1.1:
    pip install fonttools
    python3 Resources/fonts/subset.py <folder with the Liberation TTFs>
The same letters, without the alphabets, the screen hints and the glyph names the panel never uses: Latin with its
accents, punctuation, fractions and symbols stay; Greek and Cyrillic too where a preset's name can appear.
The OFL reserves the name Liberation for the unmodified fonts, so these have names of their own."""
import os
import sys
from fontTools import subset
from fontTools.ttLib import TTFont

LATIN = [(0x0000, 0x024F), (0x02B0, 0x02FF), (0x1E00, 0x1EFF), (0x2000, 0x206F), (0x20A0, 0x20CF),
         (0x2100, 0x218F), (0x2190, 0x22FF), (0x25A0, 0x25FF)]
GREEK_CYRILLIC = [(0x0370, 0x045F), (0x0490, 0x0491)]
FONTS = {"LiberationSans-Bold": ("SSO25Sans-Bold", "SSO25 Sans", GREEK_CYRILLIC),
         "LiberationSans-Regular": ("SSO25Sans-Regular", "SSO25 Sans", GREEK_CYRILLIC),
         "LiberationMono-Regular": ("SSO25Mono-Regular", "SSO25 Mono", GREEK_CYRILLIC),
         "LiberationSerif-Regular": ("SSO25Serif-Regular", "SSO25 Serif", []),
         "LiberationSerif-BoldItalic": ("SSO25SerifTabs-BoldItalic", "SSO25 Serif Tabs", [])}

here = os.path.dirname(os.path.abspath(__file__))
for source, (target, family, more) in FONTS.items():
    font = TTFont(os.path.join(sys.argv[1], source + ".ttf"), recalcTimestamp=False)
    # (legacy_kern: numbers alone, such as "11", take their spacing from the older table)
    options = subset.Options(legacy_kern=True, layout_features=["*"], hinting=False, notdef_outline=True, name_IDs=["*"],
                             drop_tables=["FFTM"])
    cut = subset.Subsetter(options)
    cut.populate(unicodes=[u for a, b in LATIN + more for u in range(a, b + 1)])
    cut.subset(font)
    style = target.split("-")[1]
    names = font["name"]
    for record in list(names.names):
        own = {1: family, 3: target + " (subset of " + source + ")", 4: family + " " + style, 6: target, 16: family}
        if record.nameID in own:
            names.setName(own[record.nameID], record.nameID, record.platformID, record.platEncID, record.langID)
    path = os.path.join(here, target + ".ttf")
    font.save(path)
    print(target, os.path.getsize(path))

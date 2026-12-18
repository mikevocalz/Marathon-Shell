# Shuri artwork

The supplied Shuri R1 kit contains the original mountain drawing and four shortcut marks. The checked-in images are local derivatives. The running app only needs the selected PNG, the visible badges and the clock subset. No HTML, browser process, fonts from the network or background animation are needed to draw the landscape.

The day and night images use these display sizes.

| Suffix | Pixels |
| --- | --- |
| none | 480 × 640 |
| -compact | 480 × 564 |
| -wide | 564 × 480 |
| -rotated | 640 × 480 |

The center band preserves the round sun or moon. The foreground uses less grain to fit the boot image. The birds and waves are drawn on the final pixel grid. The badge artwork comes from the supplied site's shortcut function. The four marks identify their respective sites.

From the QNX project root run `node tests/check-shuri-art.mjs` to test the packaged resources. To rebuild, pass the path of the extracted Shuri kit as the first argument. The rebuild uses Chrome and pngquant. Set CHROME_BIN on non-Mac hosts.

## Clock type

Clock.ttf is an unhinted subset of [Gelasio](https://github.com/google/fonts/tree/main/ofl/gelasio) at weight 400, distributed under the [SIL Open Font License](Clock-LICENSE.txt). The original variable TTF has SHA-256 `4daecea457258c9ebeb8bc99ed3fd24353618bfad3ea4b93fa0b5d0468fc04e4`. The subset covers a numeric time with optional AM or PM. Other text uses the system font.

```sh
fonttools varLib.instancer 'Gelasio[wght].ttf' wght=400 -o regular.ttf
pyftsubset regular.ttf --output-file=Clock.ttf --text='0123456789: AMPMampm.-–' \
  --layout-features='*' --name-IDs='*' --name-languages='*' --name-legacy --no-hinting
```

Map the subset’s digits to Gelasio’s own lining figures. With the default old-style digits, the tails on 3 and 9 can touch the date at compact heights.

```python
from fontTools.ttLib import TTFont
font = TTFont('Clock.ttf', recalcTimestamp=False)
g = font['GSUB'].table
feature = next(r.Feature for r in g.FeatureList.FeatureRecord if r.FeatureTag == 'lnum')
figures = {k: v for i in feature.LookupListIndex
           for t in g.LookupList.Lookup[i].SubTable for k, v in t.mapping.items()}
digits = {k: figures[font.getBestCmap()[k]] for k in range(48, 58)}
for table in font['cmap'].tables:
    if table.isUnicode():
        table.cmap.update(digits)
font.save('Clock.ttf')
```

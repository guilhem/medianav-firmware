# Noto Sans bitmap masks

The masks in `glyphs.inc` come from [Noto Sans](https://github.com/notofonts/noto-fonts) Regular and Bold, version 2.004. They cover printable ASCII and the French accented letters listed in `generate.py`. The source files came from Ubuntu's `fonts-noto-core` package version `20201225-2build1`. The masks are distributed under the accompanying SIL Open Font License 1.1.

| Source file | SHA-256 |
| --- | --- |
| `NotoSans-Regular.ttf` | `89c3c497f618fdaa0b2d1e98fef93582f28c71debd2c4a8cdf41f190ced2909d` |
| `NotoSans-Bold.ttf` | `e83493c945848ecd4a9ad0f6d19164541a0d3e23a9c952304a00a46e00272ac5` |

The project builds from the checked-in masks. Regeneration uses Python 3 and Pillow with FreeType. Pass the directory containing both source fonts to the script.

```sh
python3 third_party/font/generate.py /usr/share/fonts/truetype/noto > third_party/font/glyphs.inc
```

# blood-glyphs

Rasterize shaped UTF-8 graphemes (including color emoji and outline glyphs) into premultiplied RGBA bitmaps using Linux system fonts from [Blood](https://github.com/anomalyco/blood) `0.0.28`.

![blood-glyphs pipeline](docs/pipeline.svg)

## What this adds over upstream Blood

Upstream Blood's `ui` package delegates text rendering to its platform GUI backend and does not expose a standalone, headless CPU glyph rasterizer for extracting premultiplied RGBA bitmaps and baseline metrics from Linux system fonts (for example, to upload custom glyph/emoji sprites into `ui.ImageId` via [`blood-tui-gpu`](https://github.com/zachgrayio/blood-tui-gpu) or build a custom atlas).

`blood-glyphs` adds a headless Linux native service (`glyphs.Rasterizer`) backed by system **Fontconfig + HarfBuzz + FreeType** (`raster.c`):

- **System font resolution**: runs `FcFontSort` for a requested family and pixel size, filtering candidates by leading codepoint coverage.
- **Single-glyph shaping**: shapes the grapheme cluster with HarfBuzz (`HB_BUFFER_FLAG_REMOVE_DEFAULT_IGNORABLES`), accepting fonts that produce exactly one non-zero glyph ID (handles ZWJ emoji sequences, regional flags, keycap sequences, and combined forms).
- **Outline & color bitmap output**: loads with `FT_LOAD_RENDER | FT_LOAD_COLOR`, converting FreeType `BGRA` color strikes (e.g., `Noto Color Emoji`) into tightly packed premultiplied `RGBA` and grayscale/monochrome outlines into premultiplied white-ink `RGBA` masks, returning `width`, `height`, baseline bearings (`left`, `top`), `ppem`, and `color`.

## System prerequisites (Linux only)

No font files or native library sources are bundled. Install development headers, Clang, and fonts on Debian/Ubuntu:

```sh
sudo apt-get install libfontconfig1-dev libharfbuzz-dev libfreetype6-dev fonts-dejavu-core fonts-noto-color-emoji
```

## Quick start (Blood 0.0.28)

Save as `package.blood`:

```blood
Package {
    name: "example"
    toolchain: "0.0.28"
    deps: [
        Dep { name: "glyphs", source: .Git { url: "https://github.com/zachgrayio/blood-glyphs.git", tag: "v0.1.0" }, allow_ffi: true }
    ]
}
```

Save as `example.blood`, then run `blood pkg lock` and `blood test --frozen`:

```blood
namespace example

test "rasterize a color emoji and an outline glyph" {
    provide { glyphs.Rasterizer } {
        let emoji = glyphs.render("✅", 24, "Noto Color Emoji")?
        assert emoji.color && emoji.ppem > 0 && emoji.pixels.len() > 0

        let mask = glyphs.render("A", 28, "DejaVu Sans")?
        assert !mask.color && mask.ppem == 28
        assert mask.pixels.len() == mask.width.to_u64() * mask.height.to_u64() * 4
    }
}
```

## API overview

| Symbol | Purpose |
| --- | --- |
| `glyphs.Rasterizer` | Shareable `extern service` bridging Fontconfig/HarfBuzz/FreeType. |
| `render(cluster: str, px: u32, family: str = "monospace") -> Bitmap` | Rasterize one visible grapheme (`px` in `1..=512`, `cluster.len() <= 512`, `family.len() <= 256`). |
| `Bitmap { pixels, width, height, left, top, ppem, color }` | Premultiplied RGBA bytes (`width * height * 4`), baseline bearings, actual strike `ppem`, and color flag. |
| `Error` | `InvalidInput` (empty, zero/oversize `px`, multi-grapheme, embedded NUL) or `Unavailable` (no single-glyph match / invisible glyph). |

## Scope & limits

- **Linux only** (`package.blood` links `fontconfig`, `harfbuzz`, and `freetype` under `ffi.linux`).
- **Cache-miss operation**: each `render()` call initializes FreeType/Fontconfig lookup and HarfBuzz shaping. Always cache returned bitmaps in your application atlas.
- For fixed-strike bitmap fonts (such as `Noto Color Emoji`), scale output dimensions and bearings by `requested_px / bitmap.ppem`.
- Supply the preferred emoji family explicitly (e.g., `"Noto Color Emoji"`) when you want color emoji strikes rather than monochrome fallback glyphs.
- Spaces, missing glyphs, and multi-glyph runs return `Error.Unavailable`. Not a paragraph or line layout engine.

## Development

```sh
blood pkg fetch
blood check --frozen
blood lint --frozen
blood test --frozen
```

`package.lock` records pinned package references; dependencies are not vendored.

# blood-glyphs

Rasterize shaped graphemes into RGBA bitmaps using Linux system fonts from Blood.

Linux only. For a **single visible grapheme** that shapes to one glyph,
`render` resolves a system font and returns premultiplied RGBA bytes, bearings
and the strike size. Use `requested_px / bitmap.ppem` to scale fixed strikes.
Cache the result: each call performs font lookup and shaping. Supply the
preferred family explicitly for color emoji. Missing glyphs, spaces and
multi-glyph runs can return `Unavailable`. This isn't a paragraph layout engine.

`glyphs.Rasterizer` is an explicit native service. It links system Fontconfig,
HarfBuzz and FreeType. No font files or dependency sources are included.
Install the development headers, Clang and test fonts first (Ubuntu):

```sh
sudo apt-get install libfontconfig1-dev libharfbuzz-dev libfreetype6-dev fonts-dejavu-core fonts-noto-color-emoji
```

## Use with stock Blood 0.0.28

In a fresh project, save this as `package.blood`:

```blood
Package {
    name: "example"
    toolchain: "0.0.28"
    deps: [
        Dep { name: "glyphs", source: .Git { url: "https://github.com/zachgrayio/blood-glyphs.git", tag: "v0.1.0" }, allow_ffi: true }
    ]
}
```

Save this as `example.blood`, then run `blood pkg lock` and `blood test --frozen`:

```blood
namespace example

test "color emoji" {
    provide { glyphs.Rasterizer } {
        let bitmap = glyphs.render("✅", 24, "Noto Color Emoji")?
        assert bitmap.color && bitmap.pixels.len() > 0
    }
}
```

## Develop

```sh
blood pkg fetch
blood check --frozen
blood lint --frozen
blood test --frozen
```

The dependency lock records package references; dependencies are not vendored.

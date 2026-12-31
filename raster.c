// A cache-miss operation for one shaped glyph. No windowing or GPU dependency.
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <fontconfig/fontconfig.h>
#include <ft2build.h>
#include FT_FREETYPE_H
#include <hb-ft.h>

typedef struct {
    uint32_t width, height;
    int32_t left, top;
    uint32_t ppem, color;
} metrics;

typedef struct {
    size_t length;
    uint8_t bytes[];
} tile;

static int select_size(FT_Face face, uint32_t px) {
    if (FT_IS_SCALABLE(face) && !FT_Set_Pixel_Sizes(face, 0, px)) return 1;
    int choice = -1;
    long best = 0, requested = (long)px * 64;
    for (int i = 0; i < face->num_fixed_sizes; ++i) {
        long height = face->available_sizes[i].y_ppem;
        if (height <= 0) continue;
        if ((best < requested && height > best) || (height >= requested && height < best)) {
            best = height;
            choice = i;
        }
    }
    return choice >= 0 && !FT_Select_Size(face, choice);
}

static tile *rgba(FT_GlyphSlot glyph, metrics *info) {
    const FT_Bitmap *bm = &glyph->bitmap;
    int color = bm->pixel_mode == FT_PIXEL_MODE_BGRA;
    if (!color && bm->pixel_mode != FT_PIXEL_MODE_GRAY && bm->pixel_mode != FT_PIXEL_MODE_MONO) return NULL;
    if (!bm->buffer || !bm->width || !bm->rows || bm->width > 2048 || bm->rows > 2048) return NULL;
    size_t len = 4u * bm->width * bm->rows;
    tile *t = malloc(sizeof *t + len);
    if (!t) return NULL;
    t->length = len;
    uint8_t *out = t->bytes;
    for (unsigned y = 0; y < bm->rows; ++y) {
        size_t offset = bm->pitch >= 0 ? (size_t)y * bm->pitch : (size_t)(bm->rows - 1 - y) * (size_t)-(int64_t)bm->pitch;
        const uint8_t *src = bm->buffer + offset;
        for (unsigned x = 0; x < bm->width; ++x) {
            if (color) {
                const uint8_t *pixel = src + 4*x;
                out[0] = pixel[2]; out[1] = pixel[1]; out[2] = pixel[0]; out[3] = pixel[3];
            } else {
                uint8_t alpha = bm->pixel_mode == FT_PIXEL_MODE_GRAY ? src[x] :
                    (src[x/8] & (128u >> (x%8))) ? 255 : 0;
                memset(out, alpha, 4);
            }
            out += 4;
        }
    }
    info->width = bm->width;
    info->height = bm->rows;
    info->left = glyph->bitmap_left;
    info->top = glyph->bitmap_top;
    info->color = color;
    info->ppem = glyph->face->size->metrics.y_ppem;
    return t;
}

static tile *shape(FT_Face face, const char *text, unsigned px, metrics *info) {
    if (FT_Select_Charmap(face, FT_ENCODING_UNICODE) || !select_size(face, px) || !face->size->metrics.y_ppem) return NULL;
    hb_font_t *font = hb_ft_font_create_referenced(face);
    hb_buffer_t *buf = hb_buffer_create();
    if (!font || !buf) {
        if (buf) hb_buffer_destroy(buf);
        if (font) hb_font_destroy(font);
        return NULL;
    }
    hb_buffer_add_utf8(buf, text, -1, 0, -1);
    hb_buffer_guess_segment_properties(buf);
    hb_buffer_set_flags(buf, HB_BUFFER_FLAG_REMOVE_DEFAULT_IGNORABLES);
    hb_shape(font, buf, NULL, 0);
    unsigned count = 0;
    const hb_glyph_info_t *ids = hb_buffer_get_glyph_infos(buf, &count);
    tile *t = NULL;
    if (count == 1 && ids[0].codepoint &&
        !FT_Load_Glyph(face, ids[0].codepoint, FT_LOAD_RENDER | FT_LOAD_COLOR))
        t = rgba(face->glyph, info);
    hb_buffer_destroy(buf);
    hb_font_destroy(font);
    return t;
}

uint64_t bglyph_load(const char *family, const char *text, uint32_t px, metrics *info) {
    FcChar32 first;
    if (FcUtf8ToUcs4((const FcChar8 *)text, &first, (int)strlen(text)) <= 0) return 0;
    if (!FcInit()) return 0;
    FT_Library lib;
    if (FT_Init_FreeType(&lib)) return 0;
    tile *image = NULL;
    FcPattern *request = FcPatternCreate();
    if (request) {
        FcPatternAddString(request, FC_FAMILY, (const FcChar8 *)family);
        FcPatternAddDouble(request, FC_PIXEL_SIZE, px);
        FcConfigSubstitute(NULL, request, FcMatchPattern);
        FcDefaultSubstitute(request);
        FcResult result;
        FcFontSet *list = FcFontSort(NULL, request, FcFalse, NULL, &result);
        if (list) {
            for (int i = 0; i < list->nfont && !image; ++i) {
                FcPattern *candidate = list->fonts[i];
                FcChar8 *path;
                FcCharSet *coverage;
                int index = 0;
                if (FcPatternGetCharSet(candidate, FC_CHARSET, 0, &coverage) == FcResultMatch &&
                    !FcCharSetHasChar(coverage, first)) continue;
                if (FcPatternGetString(candidate, FC_FILE, 0, &path) != FcResultMatch) continue;
                FcPatternGetInteger(candidate, FC_INDEX, 0, &index);
                FT_Face face;
                if (!FT_New_Face(lib, (const char *)path, index, &face)) {
                    image = shape(face, text, px, info);
                    FT_Done_Face(face);
                }
            }
            FcFontSetDestroy(list);
        }
        FcPatternDestroy(request);
    }
    FT_Done_FreeType(lib);
    return (uintptr_t)image;
}
void bglyph_copy(uint64_t ref, uint8_t *dst, uint64_t len) {
    const tile *src = (const tile *)(uintptr_t)ref;
    if (src && len == src->length) memcpy(dst, src->bytes, src->length);
}
void bglyph_release(uint64_t ref) { free((void *)(uintptr_t)ref); }

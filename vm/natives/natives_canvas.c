/* android.graphics: Canvas, Paint's text metrics, Typeface, Bitmap and BitmapFactory, on Core Graphics,
 * Core Text and ImageIO (the same on iOS and macOS).
 *
 * A bitmap's pixels are a Java int[] of premultiplied ARGB, which is also Core Graphics' native 32-bit
 * layout; arrays never move, so contexts draw right into them. A canvas flips Core Graphics' y axis. */
#include "natives.h"
#include "../../runtime/shim.h"

#include <CoreGraphics/CoreGraphics.h>
#include <CoreText/CoreText.h>
#include <ImageIO/ImageIO.h>
#include <math.h>
#include <stdlib.h>

#define PIXEL_FORMAT ((CGBitmapInfo)kCGImageAlphaPremultipliedFirst | kCGBitmapByteOrder32Little)
#define CONTEXT_COST 8192 /* rough size of a context, for the collector's accounting */

struct canvas {
    CGContextRef cg;
    const void *pixels;
    CGAffineTransform base;
    unsigned depth, cap;
    uint8_t *layers; /* per save: whether it began a transparency layer */
};

static struct canvas *canvas_of(const uint32_t *a) { return (struct canvas *)(uintptr_t)vm_wide(a); }

static CGColorSpaceRef rgb(void)
{
    static CGColorSpaceRef space; /* callers hold the interpreter lock */
    if (!space) space = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    return space;
}

static CGContextRef bitmap_context(void *pixels, size_t w, size_t h)
{
    return CGBitmapContextCreate(pixels, w, h, 8, w * 4, rgb(), PIXEL_FORMAT);
}

/* ---- colors and blending ---- */

struct color { CGFloat r, g, b, a; };

static struct color color_of(uint32_t argb)
{
    return (struct color){(argb >> 16 & 0xff) / 255.0, (argb >> 8 & 0xff) / 255.0, (argb & 0xff) / 255.0, (argb >> 24) / 255.0};
}

static CGColorRef new_color(uint32_t argb)
{
    struct color c = color_of(argb);
    return CGColorCreate(rgb(), (CGFloat[]){c.r, c.g, c.b, c.a});
}

static void set_colors(CGContextRef cg, uint32_t argb)
{
    CGColorRef c = new_color(argb);
    CGContextSetFillColorWithColor(cg, c);
    CGContextSetStrokeColorWithColor(cg, c);
    CGColorRelease(c);
}

/* By PorterDuff.Mode's ordinal. DST has no equivalent: it draws nothing. */
enum { MODE_DST = 2, MODE_SRC_IN = 5, MODE_SRC_ATOP = 9 };
static const CGBlendMode blend_modes[] = {
    kCGBlendModeClear, kCGBlendModeCopy, kCGBlendModeNormal, kCGBlendModeNormal, kCGBlendModeDestinationOver,
    kCGBlendModeSourceIn, kCGBlendModeDestinationIn, kCGBlendModeSourceOut, kCGBlendModeDestinationOut,
    kCGBlendModeSourceAtop, kCGBlendModeDestinationAtop, kCGBlendModeXOR, kCGBlendModeDarken, kCGBlendModeLighten,
    kCGBlendModeMultiply, kCGBlendModeScreen, kCGBlendModePlusLighter, kCGBlendModeOverlay,
};
static CGBlendMode blend_mode(uint32_t mode)
{
    return mode < sizeof blend_modes / sizeof blend_modes[0] ? blend_modes[mode] : kCGBlendModeNormal;
}

/* ---- Paint ---- */

enum { STYLE_FILL, STYLE_STROKE, STYLE_BOTH };
enum { FLAG_ANTI_ALIAS = 1, FLAG_FILTER = 2, FLAG_UNDERLINE = 8, FLAG_FAKE_BOLD = 32 };
enum { ALIGN_LEFT, ALIGN_CENTER, ALIGN_RIGHT };
enum { TYPEFACE_BOLD = 1, TYPEFACE_ITALIC = 2 };

/* Offsets of the fields read here. Every VM loads the same android classes, so they never change. */
static struct {
    uint32_t flags, color, style, cap, join, align, mode, width, miter, size, scale, skew, typeface, shader, filter;
    uint32_t font, family, font_style;
    uint32_t x0, y0, x1, y1, radius, colors, positions;
    uint32_t filter_color, filter_mode;
    uint32_t verbs, points, verb_count, even_odd;
} f;

static void find_fields(VM *vm)
{
    if (f.flags) return;
    Class *paint = vm_find_class(vm, "Landroid/graphics/Paint;"), *typeface = vm_find_class(vm, "Landroid/graphics/Typeface;");
    Class *shader = vm_find_class(vm, "Landroid/graphics/Shader;"), *filter = vm_find_class(vm, "Landroid/graphics/ColorFilter;");
    Class *path = vm_find_class(vm, "Landroid/graphics/Path;");
    const struct { uint32_t *offset; Class *cls; const char *name; } fields[] = {
        {&f.color, paint, "color"}, {&f.style, paint, "style"}, {&f.cap, paint, "cap"}, {&f.join, paint, "join"},
        {&f.align, paint, "align"}, {&f.mode, paint, "mode"}, {&f.width, paint, "strokeWidth"}, {&f.miter, paint, "strokeMiter"},
        {&f.size, paint, "textSize"}, {&f.scale, paint, "textScaleX"}, {&f.skew, paint, "textSkewX"}, {&f.typeface, paint, "typeface"},
        {&f.shader, paint, "shader"}, {&f.filter, paint, "colorFilter"},
        {&f.font, typeface, "font"}, {&f.family, typeface, "family"}, {&f.font_style, typeface, "style"},
        {&f.x0, shader, "x0"}, {&f.y0, shader, "y0"}, {&f.x1, shader, "x1"}, {&f.y1, shader, "y1"}, {&f.radius, shader, "radius"},
        {&f.colors, shader, "colors"}, {&f.positions, shader, "positions"},
        {&f.filter_color, filter, "color"}, {&f.filter_mode, filter, "mode"},
        {&f.verbs, path, "verbs"}, {&f.points, path, "points"}, {&f.verb_count, path, "verbCount"}, {&f.even_odd, path, "evenOdd"},
        {&f.flags, paint, "flags"},
    };
    for (size_t i = 0; i < sizeof fields / sizeof fields[0]; i++) {
        *fields[i].offset = vm_field_offset(fields[i].cls, fields[i].name);
        if (*fields[i].offset == UINT32_MAX) abort(); /* the bundled classes and this file belong together */
    }
    f.flags++; /* 0 = not looked up yet */
}

static uint32_t word(Object *o, uint32_t offset) { return o->u.words[offset]; }
static float real(Object *o, uint32_t offset) { return u2f(o->u.words[offset]); }
static uint32_t paint_flags(Object *p) { return word(p, f.flags - 1); }

/* The Paint argument, or NULL with an exception pending. */
static Object *paint_of(Thread *t, Ref r)
{
    find_fields(t->vm);
    Object *p = obj(t, r);
    if (!p) npe(t);
    return p;
}

/* Antialiasing, blending and stroking as the paint asks. Inside CGContextSaveGState. */
static void apply_paint(CGContextRef cg, Object *p)
{
    static const CGLineCap caps[] = {kCGLineCapButt, kCGLineCapRound, kCGLineCapSquare};
    static const CGLineJoin joins[] = {kCGLineJoinMiter, kCGLineJoinRound, kCGLineJoinBevel};
    CGContextSetShouldAntialias(cg, (paint_flags(p) & FLAG_ANTI_ALIAS) != 0);
    CGContextSetBlendMode(cg, blend_mode(word(p, f.mode)));
    CGFloat width = real(p, f.width);
    if (width <= 0) { /* a hairline is one pixel wide at any scale */
        CGAffineTransform m = CGContextGetCTM(cg);
        CGFloat scale = sqrt(fabs(m.a * m.d - m.b * m.c));
        width = scale > 0 ? 1 / scale : 1;
    }
    CGContextSetLineWidth(cg, width);
    CGContextSetLineCap(cg, caps[word(p, f.cap) % 3]);
    CGContextSetLineJoin(cg, joins[word(p, f.join) % 3]);
    CGContextSetMiterLimit(cg, real(p, f.miter));
}

/* Fills the clip with the paint's gradient. */
static void draw_shader(Thread *t, CGContextRef cg, Object *p, Object *shader)
{
    Object *colors = obj(t, word(shader, f.colors)), *positions = obj(t, word(shader, f.positions));
    size_t n = colors->length;
    CGFloat *parts = malloc(n * 5 * sizeof *parts), *stops = parts + n * 4;
    if (!parts) return;
    for (size_t i = 0; i < n; i++) {
        struct color c = color_of(((uint32_t *)colors->u.bytes)[i]);
        parts[i * 4] = c.r; parts[i * 4 + 1] = c.g; parts[i * 4 + 2] = c.b; parts[i * 4 + 3] = c.a;
        stops[i] = positions ? ((float *)positions->u.bytes)[i] : (CGFloat)i / (CGFloat)(n - 1);
    }
    CGGradientRef gradient = CGGradientCreateWithColorComponents(rgb(), parts, stops, n);
    free(parts);
    CGContextSetAlpha(cg, (word(p, f.color) >> 24) / 255.0);
    CGPoint from = CGPointMake(real(shader, f.x0), real(shader, f.y0)), to = CGPointMake(real(shader, f.x1), real(shader, f.y1));
    const CGGradientDrawingOptions clamp = kCGGradientDrawsBeforeStartLocation | kCGGradientDrawsAfterEndLocation;
    if (real(shader, f.radius) > 0) CGContextDrawRadialGradient(cg, gradient, from, 0, from, real(shader, f.radius), clamp);
    else CGContextDrawLinearGradient(cg, gradient, from, to, clamp);
    CGGradientRelease(gradient);
}

static void draw_path(Thread *t, CGContextRef cg, CGPathRef path, int even_odd, int style, Object *p)
{
    if (word(p, f.mode) == MODE_DST) return;
    Object *shader = obj(t, word(p, f.shader));
    if (shader && style == STYLE_BOTH) {
        draw_path(t, cg, path, even_odd, STYLE_FILL, p);
        style = STYLE_STROKE;
    }
    CGContextSaveGState(cg);
    apply_paint(cg, p);
    CGContextAddPath(cg, path);
    if (shader) {
        if (style == STYLE_STROKE) CGContextReplacePathWithStrokedPath(cg);
        if (even_odd && style == STYLE_FILL) CGContextEOClip(cg); else CGContextClip(cg);
        draw_shader(t, cg, p, shader);
    } else {
        set_colors(cg, word(p, f.color));
        CGContextDrawPath(cg, style == STYLE_STROKE ? kCGPathStroke : style == STYLE_BOTH ? (even_odd ? kCGPathEOFillStroke : kCGPathFillStroke)
                                                                    : even_odd ? kCGPathEOFill : kCGPathFill);
    }
    CGContextRestoreGState(cg);
}

/* ---- canvas state ---- */

static void release_canvas(void *data)
{
    struct canvas *c = data;
    CGContextRelease(c->cg);
    free(c->layers);
    free(c);
}

/* (this, pixels, width, height) */
NATIVE(canvas_create)
{
    Object *pixels = obj(t, a[1]);
    int w = (int)a[2], h = (int)a[3];
    if (!pixels || (uint64_t)w * (uint64_t)h > pixels->length) return 0;
    struct canvas *c = calloc(1, sizeof *c);
    if (!c) return 0;
    c->pixels = pixels->u.bytes;
    c->cg = bitmap_context(pixels->u.bytes, (size_t)w, (size_t)h);
    if (!c->cg) { free(c); return 0; }
    CGContextConcatCTM(c->cg, CGAffineTransformMake(1, 0, 0, -1, 0, h));
    c->base = CGContextGetCTM(c->cg);
    vm_attach_peer(t->vm, a[0], c, release_canvas, CONTEXT_COST);
    return (uint64_t)(uintptr_t)c;
}

/* (peer, layer, alpha, mode, l, t, r, b); an empty rectangle means no bounds */
NATIVE(canvas_save)
{
    (void)t;
    struct canvas *c = canvas_of(a);
    if (!c) return 1;
    if (c->depth == c->cap) {
        unsigned cap = c->cap ? c->cap * 2 : 16;
        uint8_t *layers = realloc(c->layers, cap);
        if (!layers) return c->depth + 1;
        c->layers = layers;
        c->cap = cap;
    }
    CGContextSaveGState(c->cg);
    c->layers[c->depth++] = a[2] != 0;
    if (a[2]) {
        CGContextSetAlpha(c->cg, (a[3] & 0xff) / 255.0);
        CGContextSetBlendMode(c->cg, blend_mode(a[4]));
        CGRect bounds = CGRectMake(u2f(a[5]), u2f(a[6]), u2f(a[7]) - u2f(a[5]), u2f(a[8]) - u2f(a[6]));
        if (CGRectIsEmpty(bounds)) CGContextBeginTransparencyLayer(c->cg, NULL);
        else CGContextBeginTransparencyLayerWithRect(c->cg, bounds, NULL);
    }
    return c->depth;
}

NATIVE(canvas_save_count) { (void)t; struct canvas *c = canvas_of(a); return c ? c->depth + 1 : 1; }

NATIVE(canvas_restore_to)
{
    (void)t;
    struct canvas *c = canvas_of(a);
    while (c && c->depth + 1 > a[2]) {
        if (c->layers[--c->depth]) CGContextEndTransparencyLayer(c->cg);
        CGContextRestoreGState(c->cg);
    }
    return 0;
}

/* Android's row-major affine values: scale x, skew x, move x, skew y, scale y, move y */
static CGAffineTransform affine(const float *m) { return CGAffineTransformMake(m[0], m[3], m[1], m[4], m[2], m[5]); }

NATIVE(canvas_concat)
{
    (void)t;
    struct canvas *c = canvas_of(a);
    if (c) CGContextConcatCTM(c->cg, affine((const float[]){u2f(a[2]), u2f(a[3]), u2f(a[4]), u2f(a[5]), u2f(a[6]), u2f(a[7])}));
    return 0;
}

NATIVE(canvas_set_matrix)
{
    struct canvas *c = canvas_of(a);
    if (!c) return 0;
    CGAffineTransform wanted = CGAffineTransformConcat(affine((const float *)obj(t, a[2])->u.bytes), c->base);
    CGContextConcatCTM(c->cg, CGAffineTransformConcat(wanted, CGAffineTransformInvert(CGContextGetCTM(c->cg))));
    return 0;
}

NATIVE(canvas_get_matrix)
{
    struct canvas *c = canvas_of(a);
    if (!c) return 0;
    CGAffineTransform m = CGAffineTransformConcat(CGContextGetCTM(c->cg), CGAffineTransformInvert(c->base));
    float *out = (float *)obj(t, a[2])->u.bytes;
    out[0] = (float)m.a; out[1] = (float)m.c; out[2] = (float)m.tx;
    out[3] = (float)m.b; out[4] = (float)m.d; out[5] = (float)m.ty;
    return 0;
}

static CGPathRef new_path(Thread *t, Object *path);

NATIVE(canvas_clip_rect)
{
    (void)t;
    struct canvas *c = canvas_of(a);
    if (c) CGContextClipToRect(c->cg, CGRectMake(u2f(a[2]), u2f(a[3]), fmax(0, u2f(a[4]) - u2f(a[2])), fmax(0, u2f(a[5]) - u2f(a[3]))));
    return 0;
}

NATIVE(canvas_clip_path)
{
    struct canvas *c = canvas_of(a);
    Object *path = obj(t, a[2]);
    find_fields(t->vm);
    if (!path) return (uint64_t)npe(t);
    if (!c) return 0;
    CGPathRef p = new_path(t, path);
    int out = a[3] != 0, empty = CGPathIsEmpty(p);
    CGContextBeginPath(c->cg);
    if (out) CGContextAddRect(c->cg, CGContextGetClipBoundingBox(c->cg));
    CGContextAddPath(c->cg, p);
    if (empty && !out) CGContextClipToRect(c->cg, CGRectZero); /* Core Graphics ignores an empty path */
    else if (out || word(path, f.even_odd)) CGContextEOClip(c->cg);
    else CGContextClip(c->cg);
    CGPathRelease(p);
    return 0;
}

NATIVE(canvas_clip_bounds)
{
    struct canvas *c = canvas_of(a);
    CGRect r = c ? CGContextGetClipBoundingBox(c->cg) : CGRectNull;
    if (CGRectIsEmpty(r)) return 0;
    Object *out = obj(t, a[2]);
    if (out) {
        int32_t *b = (int32_t *)out->u.bytes;
        b[0] = (int32_t)floor(CGRectGetMinX(r)); b[1] = (int32_t)floor(CGRectGetMinY(r));
        b[2] = (int32_t)ceil(CGRectGetMaxX(r)); b[3] = (int32_t)ceil(CGRectGetMaxY(r));
    }
    return 1;
}

/* ---- shapes ---- */

static CGPathRef new_path(Thread *t, Object *path)
{
    enum { MOVE, LINE, QUAD, CUBIC, CLOSE };
    CGMutablePathRef p = CGPathCreateMutable();
    const uint8_t *verbs = obj(t, word(path, f.verbs))->u.bytes;
    const float *q = (const float *)obj(t, word(path, f.points))->u.bytes;
    for (uint32_t i = 0, n = word(path, f.verb_count); i < n; i++) {
        switch (verbs[i]) {
        case MOVE: CGPathMoveToPoint(p, NULL, q[0], q[1]); q += 2; break;
        case LINE: CGPathAddLineToPoint(p, NULL, q[0], q[1]); q += 2; break;
        case QUAD: CGPathAddQuadCurveToPoint(p, NULL, q[0], q[1], q[2], q[3]); q += 4; break;
        case CUBIC: CGPathAddCurveToPoint(p, NULL, q[0], q[1], q[2], q[3], q[4], q[5]); q += 6; break;
        default: CGPathCloseSubpath(p);
        }
    }
    return p;
}

NATIVE(canvas_draw_path)
{
    struct canvas *c = canvas_of(a);
    Object *p = paint_of(t, a[3]), *path = obj(t, a[2]);
    if (!p) return 0;
    if (!path) return (uint64_t)npe(t);
    if (!c) return 0;
    CGPathRef cg_path = new_path(t, path);
    draw_path(t, c->cg, cg_path, (int)word(path, f.even_odd), (int)word(p, f.style), p);
    CGPathRelease(cg_path);
    return 0;
}

/* (peer, shape, l, t, r, b, rx, ry, paint) */
NATIVE(canvas_draw_shape)
{
    enum { RECT, OVAL, ROUND_RECT, LINE };
    struct canvas *c = canvas_of(a);
    Object *p = paint_of(t, a[9]);
    if (!p || !c) return 0;
    CGFloat l = u2f(a[3]), top = u2f(a[4]), r = u2f(a[5]), b = u2f(a[6]);
    int style = a[2] == LINE ? STYLE_STROKE : (int)word(p, f.style);
    CGRect rect = CGRectStandardize(CGRectMake(l, top, r - l, b - top));
    CGMutablePathRef path = CGPathCreateMutable();
    if (a[2] == LINE) {
        CGPathMoveToPoint(path, NULL, l, top);
        CGPathAddLineToPoint(path, NULL, r, b);
    } else if (a[2] == OVAL) {
        CGPathAddEllipseInRect(path, NULL, rect);
    } else if (a[2] == ROUND_RECT) {
        CGFloat rx = fmin(fmax(0, u2f(a[7])), rect.size.width / 2), ry = fmin(fmax(0, u2f(a[8])), rect.size.height / 2);
        CGPathAddRoundedRect(path, NULL, rect, rx, ry);
    } else {
        CGPathAddRect(path, NULL, rect);
    }
    draw_path(t, c->cg, path, 0, style, p);
    CGPathRelease(path);
    return 0;
}

/* (peer, points, offset, count, step, paint) */
NATIVE(canvas_draw_points)
{
    struct canvas *c = canvas_of(a);
    Object *p = paint_of(t, a[6]);
    if (!p || !c) return 0;
    const float *q = (const float *)obj(t, a[2])->u.bytes + a[3];
    uint32_t count = a[4], step = a[5];
    CGMutablePathRef path = CGPathCreateMutable();
    CGFloat width = fmax(1, real(p, f.width)), half = width / 2;
    for (uint32_t i = 0; i + step <= count; i += step) {
        if (step == 4) {
            CGPathMoveToPoint(path, NULL, q[i], q[i + 1]);
            CGPathAddLineToPoint(path, NULL, q[i + 2], q[i + 3]);
        } else if (word(p, f.cap) == 1) { /* round */
            CGPathAddEllipseInRect(path, NULL, CGRectMake(q[i] - half, q[i + 1] - half, width, width));
        } else {
            CGPathAddRect(path, NULL, CGRectMake(q[i] - half, q[i + 1] - half, width, width));
        }
    }
    draw_path(t, c->cg, path, 0, step == 4 ? STYLE_STROKE : STYLE_FILL, p);
    CGPathRelease(path);
    return 0;
}

NATIVE(canvas_draw_color)
{
    (void)t;
    struct canvas *c = canvas_of(a);
    if (!c || a[3] == MODE_DST) return 0;
    CGContextSaveGState(c->cg);
    CGContextSetBlendMode(c->cg, blend_mode(a[3]));
    set_colors(c->cg, a[2]);
    CGContextFillRect(c->cg, CGContextGetClipBoundingBox(c->cg));
    CGContextRestoreGState(c->cg);
    return 0;
}

NATIVE(canvas_draw_paint)
{
    struct canvas *c = canvas_of(a);
    Object *p = paint_of(t, a[2]);
    if (!p || !c) return 0;
    CGPathRef all = CGPathCreateWithRect(CGContextGetClipBoundingBox(c->cg), NULL);
    draw_path(t, c->cg, all, 0, STYLE_FILL, p);
    CGPathRelease(all);
    return 0;
}

/* ---- text ---- */

/* Recently used fonts. A cached CTFont keeps its CGFont alive, so the key stays unique. */
#define FONT_CACHE 16
static struct cached_font { CGFontRef file; uint32_t family, style; float size; CTFontRef font; } g_fonts[FONT_CACHE];
static unsigned g_next_font;

static CTFontRef create_font(CGFontRef file, uint32_t family, uint32_t style, float size)
{
    enum { SANS, SERIF, MONO };
    CTFontRef font = file ? CTFontCreateWithGraphicsFont(file, size, NULL, NULL)
                   : family == SERIF ? CTFontCreateWithName(CFSTR("Times New Roman"), size, NULL)
                   : family == MONO ? CTFontCreateWithName(CFSTR("Menlo"), size, NULL)
                                    : CTFontCreateUIFontForLanguage(kCTFontUIFontSystem, size, NULL);
    CTFontSymbolicTraits traits = (style & TYPEFACE_BOLD ? kCTFontTraitBold : 0) | (style & TYPEFACE_ITALIC ? kCTFontTraitItalic : 0);
    CTFontRef styled = traits ? CTFontCreateCopyWithSymbolicTraits(font, size, NULL, traits, traits) : NULL;
    if (!styled) return font;
    CFRelease(font);
    return styled;
}

static CTFontRef font_of(Thread *t, Object *p)
{
    Object *face = obj(t, word(p, f.typeface));
    struct cached_font key = {.size = real(p, f.size)};
    if (face) {
        key.file = (CGFontRef)(uintptr_t)vm_wide(&face->u.words[f.font]);
        key.family = word(face, f.family);
        key.style = word(face, f.font_style);
    }
    if (paint_flags(p) & FLAG_FAKE_BOLD) key.style |= TYPEFACE_BOLD;
    for (int i = 0; i < FONT_CACHE; i++) {
        struct cached_font *c = &g_fonts[i];
        if (c->font && c->file == key.file && c->family == key.family && c->style == key.style && c->size == key.size) return c->font;
    }
    struct cached_font *slot = &g_fonts[g_next_font++ % FONT_CACHE];
    if (slot->font) CFRelease(slot->font);
    *slot = key;
    return slot->font = create_font(key.file, key.family, key.style, key.size);
}

/* Chars [start, end) of a String in the paint's font. */
static CTLineRef new_line(Thread *t, Object *text, uint32_t start, uint32_t end, Object *p)
{
    CFStringRef s = CFStringCreateWithCharacters(NULL, text->u.chars + start, end - start);
    const void *keys[] = {kCTFontAttributeName, kCTForegroundColorFromContextAttributeName};
    const void *values[] = {font_of(t, p), kCFBooleanTrue};
    CFDictionaryRef attributes = CFDictionaryCreate(NULL, keys, values, 2, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
    CFAttributedStringRef styled = CFAttributedStringCreate(NULL, s, attributes);
    CTLineRef line = CTLineCreateWithAttributedString(styled);
    CFRelease(styled);
    CFRelease(attributes);
    CFRelease(s);
    return line;
}

NATIVE(paint_metrics)
{
    Object *p = paint_of(t, a[0]);
    float *out = (float *)obj(t, a[1])->u.bytes;
    CTFontRef font = font_of(t, p);
    out[0] = -(float)CTFontGetAscent(font);
    out[1] = (float)CTFontGetDescent(font);
    out[2] = (float)CTFontGetLeading(font);
    return 0;
}

/* (this, text, start, end, bounds) */
NATIVE(paint_measure)
{
    Object *p = paint_of(t, a[0]);
    CTLineRef line = new_line(t, obj(t, a[1]), a[2], a[3], p);
    float scale = real(p, f.scale), width = (float)CTLineGetTypographicBounds(line, NULL, NULL, NULL) * scale;
    Object *out = obj(t, a[4]);
    CGRect ink = out ? CTLineGetBoundsWithOptions(line, kCTLineBoundsUseGlyphPathBounds) : CGRectNull;
    if (!CGRectIsEmpty(ink)) {
        int32_t *b = (int32_t *)out->u.bytes;
        b[0] = (int32_t)floor(CGRectGetMinX(ink) * scale); b[1] = -(int32_t)ceil(CGRectGetMaxY(ink));
        b[2] = (int32_t)ceil(CGRectGetMaxX(ink) * scale); b[3] = -(int32_t)floor(CGRectGetMinY(ink));
    }
    CFRelease(line);
    return f2u(width);
}

/* (peer, text, start, end, x, y, paint) */
NATIVE(canvas_draw_text)
{
    struct canvas *c = canvas_of(a);
    Object *p = paint_of(t, a[7]), *text = obj(t, a[2]);
    if (!p || !c || a[3] == a[4] || word(p, f.mode) == MODE_DST) return 0;
    static const CGTextDrawingMode modes[] = {kCGTextFill, kCGTextStroke, kCGTextFillStroke};
    CGContextRef cg = c->cg;
    CTLineRef line = new_line(t, text, a[3], a[4], p);
    float scale = real(p, f.scale), x = u2f(a[5]), y = u2f(a[6]), size = real(p, f.size);
    float width = (float)CTLineGetTypographicBounds(line, NULL, NULL, NULL) * scale;
    uint32_t align = word(p, f.align);
    if (align != ALIGN_LEFT) x -= align == ALIGN_CENTER ? width / 2 : width;
    Object *shader = obj(t, word(p, f.shader));

    CGContextSaveGState(cg);
    apply_paint(cg, p);
    CGContextSetShouldSmoothFonts(cg, false);
    set_colors(cg, word(p, f.color));
    CGContextSetTextDrawingMode(cg, shader ? kCGTextClip : modes[word(p, f.style) % 3]);
    CGContextSetTextMatrix(cg, CGAffineTransformMake(scale, 0, -real(p, f.skew), -1, 0, 0));
    CGContextSetTextPosition(cg, x, y);
    CTLineDraw(line, cg);
    if (shader) draw_shader(t, cg, p, shader);
    else if (paint_flags(p) & FLAG_UNDERLINE) CGContextFillRect(cg, CGRectMake(x, y + size / 9, width, fmaxf(1, size / 18)));
    CGContextRestoreGState(cg);
    CFRelease(line);
    return 0;
}

static CGDataProviderRef new_provider(const void *bytes, size_t length)
{
    CFDataRef copy = CFDataCreate(NULL, bytes, (CFIndex)length);
    CGDataProviderRef provider = CGDataProviderCreateWithCFData(copy);
    CFRelease(copy);
    return provider;
}

static void release_font(void *font) { CGFontRelease(font); }

NATIVE(typeface_load)
{
    Object *data = obj(t, a[1]);
    CGDataProviderRef provider = new_provider(data->u.bytes, data->length);
    CGFontRef font = CGFontCreateWithDataProvider(provider);
    CGDataProviderRelease(provider);
    if (font) vm_attach_peer(t->vm, a[0], font, release_font, data->length);
    return (uint64_t)(uintptr_t)font;
}

/* ---- bitmaps ---- */

static void draw_image(CGContextRef cg, CGImageRef image, CGRect to)
{
    CGContextSaveGState(cg);
    CGContextTranslateCTM(cg, to.origin.x, to.origin.y + to.size.height);
    CGContextScaleCTM(cg, 1, -1);
    CGContextDrawImage(cg, CGRectMake(0, 0, to.size.width, to.size.height), image);
    CGContextRestoreGState(cg);
}

/* (peer, pixels, width, height, source l t r b, destination l t r b, paint or null) */
NATIVE(canvas_draw_bitmap)
{
    struct canvas *c = canvas_of(a);
    Object *pixels = obj(t, a[2]), *p = obj(t, a[13]);
    find_fields(t->vm);
    size_t w = a[3], h = a[4];
    CGRect from = CGRectMake(u2f(a[5]), u2f(a[6]), u2f(a[7]) - u2f(a[5]), u2f(a[8]) - u2f(a[6]));
    CGRect to = CGRectStandardize(CGRectMake(u2f(a[9]), u2f(a[10]), u2f(a[11]) - u2f(a[9]), u2f(a[12]) - u2f(a[10])));
    uint32_t mode = p ? word(p, f.mode) : 3;
    if (!c || mode == MODE_DST || CGRectIsEmpty(from) || CGRectIsEmpty(to)) return 0;
    /* the image only lives for this call, so it can use the pixels in place unless they are being drawn to */
    CGDataProviderRef provider = pixels->u.bytes == c->pixels ? new_provider(pixels->u.bytes, w * h * 4)
                                                              : CGDataProviderCreateWithData(NULL, pixels->u.bytes, w * h * 4, NULL);
    CGImageRef image = CGImageCreate(w, h, 8, 32, w * 4, rgb(), PIXEL_FORMAT, provider, NULL, true, kCGRenderingIntentDefault);
    CGDataProviderRelease(provider);
    if (image && !CGRectEqualToRect(from, CGRectMake(0, 0, w, h))) {
        CGImageRef part = CGImageCreateWithImageInRect(image, from);
        CGImageRelease(image);
        image = part;
    }
    if (!image) return 0;

    CGContextRef cg = c->cg;
    CGContextSaveGState(cg);
    CGContextSetBlendMode(cg, blend_mode(mode));
    CGContextSetAlpha(cg, p ? (word(p, f.color) >> 24) / 255.0 : 1);
    CGContextSetInterpolationQuality(cg, !p || paint_flags(p) & FLAG_FILTER ? kCGInterpolationLow : kCGInterpolationNone);
    Object *filter = p ? obj(t, word(p, f.filter)) : NULL;
    uint32_t filter_mode = filter ? word(filter, f.filter_mode) : MODE_DST;
    if (filter_mode == MODE_DST) {
        draw_image(cg, image, to);
    } else { /* the image, the color blended onto it, and the image's shape again */
        CGContextBeginTransparencyLayerWithRect(cg, to, NULL);
        draw_image(cg, image, to);
        CGContextSetBlendMode(cg, blend_mode(filter_mode));
        set_colors(cg, word(filter, f.filter_color));
        CGContextFillRect(cg, to);
        if (filter_mode != MODE_SRC_ATOP && filter_mode != MODE_SRC_IN) {
            CGContextSetBlendMode(cg, kCGBlendModeDestinationIn);
            draw_image(cg, image, to);
        }
        CGContextEndTransparencyLayer(cg);
    }
    CGContextRestoreGState(cg);
    CGImageRelease(image);
    return 0;
}

static uint32_t premultiply(uint32_t c)
{
    uint32_t a = c >> 24;
    if (a == 255) return c;
#define PART(shift) (((c >> (shift) & 0xff) * a + 127) / 255 << (shift))
    return a << 24 | PART(16) | PART(8) | PART(0);
#undef PART
}

static uint32_t unpremultiply(uint32_t c)
{
    uint32_t a = c >> 24;
    if (a == 255 || a == 0) return a ? c : 0;
#define PART(shift) ((((c >> (shift) & 0xff) * 255 + a / 2) / a & 0xff) << (shift))
    return a << 24 | PART(16) | PART(8) | PART(0);
#undef PART
}

NATIVE(bitmap_fill)
{
    Object *o = obj(t, a[0]);
    uint32_t color = premultiply(a[1]);
    memset_pattern4(o->u.bytes, &color, (size_t)o->length * 4);
    return 0;
}

/* (from, offset, stride, to, offset, stride, width, height, premultiply); the caller checked the ranges */
NATIVE(bitmap_convert)
{
    const uint32_t *from = (const uint32_t *)obj(t, a[0])->u.bytes + (int32_t)a[1];
    uint32_t *to = (uint32_t *)obj(t, a[3])->u.bytes + (int32_t)a[4];
    int w = (int)a[6], h = (int)a[7];
    for (int y = 0; y < h; y++, from += (int32_t)a[2], to += (int32_t)a[5])
        for (int x = 0; x < w; x++) to[x] = a[8] ? premultiply(from[x]) : unpremultiply(from[x]);
    return 0;
}

/* ARGB ints to the bytes R, G, B, A */
static void to_rgba(uint32_t *out, const uint32_t *in, size_t n)
{
    for (size_t i = 0; i < n; i++) out[i] = (in[i] & 0xff00ff00) | (in[i] >> 16 & 0xff) | (in[i] & 0xff) << 16;
}

NATIVE(bitmap_to_buffer)
{
    Object *o = obj(t, a[0]);
    to_rgba(vm_buffer_position(t, a[1]), (const uint32_t *)o->u.bytes, o->length);
    return 0;
}

/* (pixels, width, height, target, level, x, y, sub) */
NATIVE(bitmap_tex_image)
{
    enum { GL_UNSIGNED_BYTE = 0x1401, GL_RGBA = 0x1908 };
    typedef void (*tex_fn)(int, int, int, int, int, int, int, int, const void *);
    tex_fn upload = (tex_fn)henge_shim_lookup(a[7] ? "glTexSubImage2D" : "glTexImage2D");
    Object *o = obj(t, a[0]);
    uint32_t *rgba = upload ? malloc((size_t)o->length * 4) : NULL;
    if (!rgba) return 0;
    to_rgba(rgba, (const uint32_t *)o->u.bytes, o->length);
    int w = (int)a[1], h = (int)a[2], target = (int)a[3], level = (int)a[4];
    if (a[7]) upload(target, level, (int)a[5], (int)a[6], w, h, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    else upload(target, level, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    free(rgba);
    return 0;
}

/* (data, offset, length, sample, boundsOnly, size) */
NATIVE(bitmap_decode)
{
    CFDataRef data = CFDataCreateWithBytesNoCopy(NULL, obj(t, a[0])->u.bytes + a[1], (CFIndex)a[2], kCFAllocatorNull);
    CGImageSourceRef source = CGImageSourceCreateWithData(data, NULL);
    CGImageRef image = source ? CGImageSourceCreateImageAtIndex(source, 0, NULL) : NULL; /* decoded when it is drawn */
    Ref pixels = 0;
    if (image) {
        size_t sample = a[3], w = CGImageGetWidth(image) / sample, h = CGImageGetHeight(image) / sample;
        if (!w) w = 1;
        if (!h) h = 1;
        int32_t *size = (int32_t *)obj(t, a[5])->u.bytes;
        size[0] = (int32_t)w;
        size[1] = (int32_t)h;
        if (!a[4]) pixels = vm_new_array(t, vm_array_class(t->vm, "[I"), (uint32_t)(w * h));
        CGContextRef cg = pixels && !t->exception ? bitmap_context(obj(t, pixels)->u.bytes, w, h) : NULL;
        if (cg) {
            CGContextSetBlendMode(cg, kCGBlendModeCopy);
            CGContextDrawImage(cg, CGRectMake(0, 0, w, h), image);
            CGContextRelease(cg);
        }
        CGImageRelease(image);
    }
    if (source) CFRelease(source);
    CFRelease(data);
    return t->exception ? 0 : pixels;
}

void vm_register_canvas_natives(VM *vm)
{
#define C(name, proto, fn) R("Landroid/graphics/Canvas;", name, proto, fn)
#define B(name, proto, fn) R("Landroid/graphics/Bitmap;", name, proto, fn)
#define PAINT "Landroid/graphics/Paint;"
    C("create", "([III)J", canvas_create); C("save", "(JZIIFFFF)I", canvas_save);
    C("saveCount", "(J)I", canvas_save_count); C("restoreTo", "(JI)V", canvas_restore_to);
    C("concat", "(JFFFFFF)V", canvas_concat); C("setMatrix", "(J[F)V", canvas_set_matrix); C("getMatrix", "(J[F)V", canvas_get_matrix);
    C("clipRect", "(JFFFF)V", canvas_clip_rect); C("clipPath", "(JLandroid/graphics/Path;Z)V", canvas_clip_path);
    C("clipBounds", "(J[I)Z", canvas_clip_bounds);
    C("drawColor", "(JII)V", canvas_draw_color); C("drawPaint", "(J" PAINT ")V", canvas_draw_paint);
    C("drawShape", "(JIFFFFFF" PAINT ")V", canvas_draw_shape); C("drawPath", "(JLandroid/graphics/Path;" PAINT ")V", canvas_draw_path);
    C("drawPoints", "(J[FIII" PAINT ")V", canvas_draw_points);
    C("drawText", "(JLjava/lang/String;IIFF" PAINT ")V", canvas_draw_text);
    C("drawBitmap", "(J[IIIFFFFFFFF" PAINT ")V", canvas_draw_bitmap);
    R(PAINT, "metrics", "([F)V", paint_metrics); R(PAINT, "measure", "(Ljava/lang/String;II[I)F", paint_measure);
    R("Landroid/graphics/Typeface;", "load", "([B)J", typeface_load);
    B("fill", "([II)V", bitmap_fill); B("convert", "([III[IIIIIZ)V", bitmap_convert);
    B("toBuffer", "([ILjava/nio/Buffer;)V", bitmap_to_buffer); B("texImage", "([IIIIIIIZ)V", bitmap_tex_image);
    R("Landroid/graphics/BitmapFactory;", "decode", "([BIIIZ[I)[I", bitmap_decode);
}

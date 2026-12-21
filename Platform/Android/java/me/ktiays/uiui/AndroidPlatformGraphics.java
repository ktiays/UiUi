//
//  Created by ktiays on 2026/11/18.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

package me.ktiays.uiui;

import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.graphics.Canvas;
import android.graphics.ColorSpace;
import android.graphics.Matrix;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.PorterDuff;
import android.graphics.PorterDuffXfermode;
import android.graphics.Rect;
import android.graphics.RectF;
import android.graphics.Typeface;
import android.icu.text.BreakIterator;
import android.icu.util.ULocale;
import android.os.Build;
import android.text.TextPaint;
import android.text.TextUtils;
import android.view.View;

import java.nio.ByteBuffer;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.HashSet;
import java.util.Locale;
import java.util.Set;

public final class AndroidPlatformGraphics {
    private static final class FontEntry {
        final Typeface typeface;
        final double pointSize;
        final TextPaint paint;

        FontEntry(Typeface typeface, double pointSize) {
            this.typeface = typeface;
            this.pointSize = pointSize;
            this.paint = new TextPaint(Paint.ANTI_ALIAS_FLAG | Paint.SUBPIXEL_TEXT_FLAG | Paint.LINEAR_TEXT_FLAG);
            this.paint.setTypeface(typeface);
            this.paint.setTextSize((float) pointSize);
            this.paint.setHinting(Paint.HINTING_OFF);
        }
    }

    private static final ArrayList<FontEntry> FONTS = new ArrayList<>();
    private static final Set<String> KNOWN_FONT_FAMILIES = new HashSet<>(Arrays.asList(
        "sans-serif",
        "sans-serif-light",
        "sans-serif-thin",
        "sans-serif-condensed",
        "sans-serif-medium",
        "sans-serif-black",
        "serif",
        "monospace",
        "serif-monospace",
        "casual",
        "cursive",
        "sans-serif-smallcaps",
        "roboto",
        "helvetica",
        "helvetica neue",
        "arial",
        "times",
        "times new roman",
        "courier",
        "courier new"
    ));

    private static final PorterDuffXfermode CLEAR_XFER = new PorterDuffXfermode(PorterDuff.Mode.CLEAR);
    private static final PorterDuffXfermode DST_OUT_XFER = new PorterDuffXfermode(PorterDuff.Mode.DST_OUT);
    private static final PorterDuffXfermode SRC_OVER_XFER = new PorterDuffXfermode(PorterDuff.Mode.SRC_OVER);

    private static Bitmap textBitmap;
    private static Canvas textCanvas;
    private static final Matrix textMatrix = new Matrix();

    private static Bitmap pathBitmap;
    private static Canvas pathCanvas;
    private static final Paint pathPaint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private static final Path reusablePath = new Path();
    private static final Matrix pathMatrix = new Matrix();

    private static Bitmap galleryBitmap;
    private static Canvas galleryCanvas;
    private static final Paint galleryPaint = new Paint(Paint.ANTI_ALIAS_FLAG | Paint.FILTER_BITMAP_FLAG);
    private static final Matrix galleryMatrix = new Matrix();
    private static final RectF galleryRect = new RectF();

    private static BreakIterator graphemeIterator;
    private static BreakIterator wordIterator;

    private static final String CLOSING_PUNCTUATION = ")]}»’”,.!?:;…、。，．！？：；」』】〉》）ー";
    private static final String OPENING_PUNCTUATION = "([{«‘“「『【〈《（";

    private AndroidPlatformGraphics() {
    }

    public static boolean isDefaultLocaleRightToLeft() {
        return TextUtils.getLayoutDirectionFromLocale(Locale.getDefault()) == View.LAYOUT_DIRECTION_RTL;
    }

    private static String normalizeFamilyAlias(String family) {
        if (family == null || family.isEmpty()) {
            return null;
        }
        final String lower = family.toLowerCase(Locale.ROOT);
        if (lower.equals("helvetica") || lower.equals("helvetica neue") || lower.equals("arial") || lower.equals("roboto")) {
            return "sans-serif";
        }
        if (lower.equals("times") || lower.equals("times new roman")) {
            return "serif";
        }
        if (lower.equals("courier") || lower.equals("courier new")) {
            return "monospace";
        }
        return family;
    }

    public static synchronized boolean hasNamedFont(String name) {
        if (name == null || name.isEmpty()) {
            return false;
        }
        return KNOWN_FONT_FAMILIES.contains(name.toLowerCase(Locale.ROOT));
    }

    public static synchronized int registerFont(String family, double pointSize, int weight, boolean italic) {
        final String resolvedFamily = normalizeFamilyAlias(family);
        final Typeface base = (resolvedFamily == null)
            ? Typeface.DEFAULT
            : Typeface.create(resolvedFamily, Typeface.NORMAL);
        final int clampedWeight = Math.max(100, Math.min(900, weight));
        final Typeface typeface;
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.P) {
            typeface = Typeface.create(base, clampedWeight, italic);
        } else {
            final boolean bold = clampedWeight >= 600;
            final int style = bold
                ? (italic ? Typeface.BOLD_ITALIC : Typeface.BOLD)
                : (italic ? Typeface.ITALIC : Typeface.NORMAL);
            typeface = Typeface.create(base, style);
        }
        final int index = FONTS.size();
        FONTS.add(new FontEntry(typeface, pointSize));
        return index;
    }

    public static synchronized void fontMetrics(int font, double[] outMetrics) {
        if (outMetrics == null || outMetrics.length < 4) {
            return;
        }
        if (font < 0 || font >= FONTS.size()) {
            outMetrics[0] = 16.0;
            outMetrics[1] = 4.0;
            outMetrics[2] = 12.0;
            outMetrics[3] = 8.5;
            return;
        }
        final FontEntry entry = FONTS.get(font);
        entry.paint.setLetterSpacing(0f);
        final Paint.FontMetrics fm = entry.paint.getFontMetrics();
        final double ascent = Math.max(0.0, -fm.ascent);
        final double descent = Math.max(0.0, fm.descent);

        final TextPaint probePaint = new TextPaint(entry.paint);
        probePaint.setTextSize((float) (entry.pointSize * 16.0));
        final Rect bounds = new Rect();
        probePaint.getTextBounds("H", 0, 1, bounds);
        final double capHeight = bounds.height() > 0 ? (-bounds.top / 16.0) : (entry.pointSize * 0.7);
        probePaint.getTextBounds("x", 0, 1, bounds);
        final double xHeight = bounds.height() > 0 ? (-bounds.top / 16.0) : (entry.pointSize * 0.5);

        outMetrics[0] = ascent;
        outMetrics[1] = descent;
        outMetrics[2] = capHeight > 0.0 ? capHeight : (entry.pointSize * 0.7);
        outMetrics[3] = xHeight > 0.0 ? xHeight : (entry.pointSize * 0.5);
    }

    private static float letterSpacingForKern(FontEntry entry, double kern) {
        if (kern == 0.0 || entry.pointSize <= 0.0) {
            return 0f;
        }
        return (float) (kern / entry.pointSize);
    }

    public static synchronized double measureText(int font, String text, double kern) {
        if (text == null || text.isEmpty() || font < 0 || font >= FONTS.size()) {
            return 0.0;
        }
        final FontEntry entry = FONTS.get(font);
        entry.paint.setLetterSpacing(letterSpacingForKern(entry, kern));
        return entry.paint.measureText(text, 0, text.length());
    }

    private static boolean isSpace(char code) {
        return code == ' ' || code == '\t' || code == 0x3000;
    }

    private static boolean isIdeographic(char code) {
        return (code >= 0x2E80 && code <= 0x9FFF) ||
            (code >= 0xAC00 && code <= 0xD7AF) ||
            (code >= 0xD800 && code <= 0xDFFF) ||
            (code >= 0xF900 && code <= 0xFAFF) ||
            (code >= 0xFF00 && code <= 0xFFEF);
    }

    private static boolean breaksBetween(char before, char after, boolean wordLike) {
        if (isSpace(after)) {
            return false;
        }
        if (isSpace(before)) {
            return true;
        }
        if (CLOSING_PUNCTUATION.indexOf(after) >= 0 || OPENING_PUNCTUATION.indexOf(before) >= 0) {
            return false;
        }
        if (isIdeographic(before) || isIdeographic(after)) {
            return true;
        }
        return wordLike && (before == '-' || before == 0x2013 || before == 0x2014 || before == '/');
    }

    public static synchronized void segmentText(String text, byte[] outFlags) {
        if (text == null || outFlags == null) {
            return;
        }
        final int length = text.length();
        if (outFlags.length < length + 1) {
            return;
        }
        Arrays.fill(outFlags, 0, length + 1, (byte) 0);
        if (graphemeIterator == null) {
            graphemeIterator = BreakIterator.getCharacterInstance(ULocale.ROOT);
            wordIterator = BreakIterator.getWordInstance(ULocale.ROOT);
        }
        graphemeIterator.setText(text);
        for (int pos = graphemeIterator.first(); pos != BreakIterator.DONE; pos = graphemeIterator.next()) {
            if (pos >= 0 && pos <= length) {
                outFlags[pos] |= 1;
            }
        }
        outFlags[0] |= 1;
        outFlags[length] |= 1;

        wordIterator.setText(text);
        int start = wordIterator.first();
        for (int end = wordIterator.next(); end != BreakIterator.DONE; start = end, end = wordIterator.next()) {
            final boolean wordLike = wordIterator.getRuleStatus() != BreakIterator.WORD_NONE;
            if (start > 0 && start < length) {
                if (breaksBetween(text.charAt(start - 1), text.charAt(start), wordLike)) {
                    outFlags[start] |= 2;
                }
            }
        }
        for (int index = 1; index < length; ++index) {
            if ((outFlags[index] & 1) != 0) {
                final char before = text.charAt(index - 1);
                final char after = text.charAt(index);
                if (breaksBetween(before, after, false)) {
                    outFlags[index] |= 2;
                }
            }
        }
    }

    private static int nextPooledDimension(int current, int required) {
        if (current >= required && (current <= 2048 || required > 2048)) {
            return current;
        }
        return required <= 2048 ? ((required + 63) & ~63) : required;
    }

    public static synchronized void beginTextDrawing(
        int width,
        int height,
        double scale,
        double originX,
        double originY,
        double clipWidth,
        double clipHeight
    ) {
        final int targetW = nextPooledDimension(textBitmap != null ? textBitmap.getWidth() : 0, Math.max(1, width));
        final int targetH = nextPooledDimension(textBitmap != null ? textBitmap.getHeight() : 0, Math.max(1, height));
        if (textBitmap == null || textBitmap.getWidth() != targetW || textBitmap.getHeight() != targetH) {
            if (textBitmap != null) {
                textBitmap.recycle();
            }
            textBitmap = Bitmap.createBitmap(targetW, targetH, Bitmap.Config.ARGB_8888);
            textBitmap.setPremultiplied(true);
            textCanvas = new Canvas(textBitmap);
        }
        textCanvas.setMatrix(null);
        textCanvas.save();
        textCanvas.clipRect(0, 0, width, height);
        textCanvas.drawColor(0, PorterDuff.Mode.CLEAR);
        textCanvas.restore();

        textCanvas.save();
        textMatrix.setScale((float) scale, (float) scale);
        textMatrix.postTranslate((float) -originX, (float) -originY);
        textCanvas.setMatrix(textMatrix);
        textCanvas.clipRect(0f, 0f, (float) clipWidth, (float) clipHeight);
    }

    public static synchronized void drawText(
        int font,
        String text,
        double kern,
        double x,
        double y,
        int colorArgb,
        boolean rightToLeft
    ) {
        if (textCanvas == null || text == null || text.isEmpty() || font < 0 || font >= FONTS.size()) {
            return;
        }
        final FontEntry entry = FONTS.get(font);
        entry.paint.setLetterSpacing(letterSpacingForKern(entry, kern));
        entry.paint.setColor(colorArgb);
        final int len = text.length();
        textCanvas.drawTextRun(text, 0, len, 0, len, (float) x, (float) y, rightToLeft, entry.paint);
    }

    public static synchronized Bitmap finishTextDrawing() {
        if (textCanvas != null) {
            textCanvas.restore();
        }
        return textBitmap;
    }

    public static Bitmap decodeBitmap(byte[] bytes) {
        if (bytes == null || bytes.length == 0) {
            return null;
        }
        final BitmapFactory.Options options = new BitmapFactory.Options();
        options.inPreferredConfig = Bitmap.Config.ARGB_8888;
        options.inPremultiplied = true;
        options.inScaled = false;
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O) {
            options.inPreferredColorSpace = ColorSpace.get(ColorSpace.Named.SRGB);
        }
        return BitmapFactory.decodeByteArray(bytes, 0, bytes.length, options);
    }

    public static synchronized void beginPathRasterization(
        int width,
        int height,
        double originX,
        double originY,
        double scaleX,
        double scaleY
    ) {
        final int targetW = nextPooledDimension(pathBitmap != null ? pathBitmap.getWidth() : 0, Math.max(1, width));
        final int targetH = nextPooledDimension(pathBitmap != null ? pathBitmap.getHeight() : 0, Math.max(1, height));
        if (pathBitmap == null || pathBitmap.getWidth() != targetW || pathBitmap.getHeight() != targetH) {
            if (pathBitmap != null) {
                pathBitmap.recycle();
            }
            pathBitmap = Bitmap.createBitmap(targetW, targetH, Bitmap.Config.ALPHA_8);
            pathCanvas = new Canvas(pathBitmap);
        }
        pathCanvas.setMatrix(null);
        pathCanvas.save();
        pathCanvas.clipRect(0, 0, width, height);
        pathPaint.setXfermode(CLEAR_XFER);
        pathCanvas.drawRect(0, 0, width, height, pathPaint);
        pathCanvas.restore();

        pathCanvas.save();
        pathCanvas.clipRect(0, 0, width, height);
        pathMatrix.setValues(new float[]{
            (float) scaleX, 0f, (float) originX,
            0f, (float) -scaleY, (float) (height - originY),
            0f, 0f, 1f
        });
        pathCanvas.setMatrix(pathMatrix);
        pathPaint.setStyle(Paint.Style.FILL);
        pathPaint.setColor(0xFF000000);
    }

    public static synchronized void fillPathLayer(
        byte[] verbs,
        float[] points,
        boolean clear,
        boolean evenOdd
    ) {
        if (pathCanvas == null || verbs == null || points == null) {
            return;
        }
        reusablePath.reset();
        reusablePath.setFillType(evenOdd ? Path.FillType.EVEN_ODD : Path.FillType.WINDING);
        int p = 0;
        for (int i = 0; i < verbs.length; ++i) {
            switch (verbs[i]) {
                case 0:
                    if (p + 1 < points.length) {
                        reusablePath.moveTo(points[p], points[p + 1]);
                        p += 2;
                    }
                    break;
                case 1:
                    if (p + 1 < points.length) {
                        reusablePath.lineTo(points[p], points[p + 1]);
                        p += 2;
                    }
                    break;
                case 2:
                    if (p + 3 < points.length) {
                        reusablePath.quadTo(points[p], points[p + 1], points[p + 2], points[p + 3]);
                        p += 4;
                    }
                    break;
                case 3:
                    if (p + 5 < points.length) {
                        reusablePath.cubicTo(
                            points[p],
                            points[p + 1],
                            points[p + 2],
                            points[p + 3],
                            points[p + 4],
                            points[p + 5]
                        );
                        p += 6;
                    }
                    break;
                default:
                    reusablePath.close();
                    break;
            }
        }
        pathPaint.setXfermode(clear ? DST_OUT_XFER : SRC_OVER_XFER);
        pathCanvas.drawPath(reusablePath, pathPaint);
    }

    public static synchronized Bitmap finishPathRasterization() {
        if (pathCanvas != null) {
            pathCanvas.restore();
        }
        pathPaint.setXfermode(null);
        return pathBitmap;
    }

    public static synchronized void beginGalleryCanvas(int width, int height, double scale) {
        final int w = Math.max(1, width);
        final int h = Math.max(1, height);
        if (galleryBitmap == null || galleryBitmap.getWidth() != w || galleryBitmap.getHeight() != h) {
            if (galleryBitmap != null) {
                galleryBitmap.recycle();
            }
            galleryBitmap = Bitmap.createBitmap(w, h, Bitmap.Config.ARGB_8888);
            galleryBitmap.setPremultiplied(true);
            galleryCanvas = new Canvas(galleryBitmap);
        }
        galleryCanvas.setMatrix(null);
        galleryCanvas.drawColor(0, PorterDuff.Mode.CLEAR);
        galleryCanvas.save();
        galleryMatrix.setScale((float) scale, (float) scale);
        galleryCanvas.setMatrix(galleryMatrix);
    }

    public static synchronized void fillGalleryShape(
        boolean ellipse,
        double x,
        double y,
        double width,
        double height,
        int colorArgb
    ) {
        if (galleryCanvas == null) {
            return;
        }
        galleryPaint.setStyle(Paint.Style.FILL);
        galleryPaint.setColor(colorArgb);
        galleryRect.set((float) x, (float) y, (float) (x + width), (float) (y + height));
        if (ellipse) {
            galleryCanvas.drawOval(galleryRect, galleryPaint);
        } else {
            galleryCanvas.drawRect(galleryRect, galleryPaint);
        }
    }

    public static synchronized void drawGalleryImage(
        Bitmap source,
        double x,
        double y,
        double width,
        double height
    ) {
        if (galleryCanvas == null || source == null) {
            return;
        }
        galleryRect.set((float) x, (float) y, (float) (x + width), (float) (y + height));
        galleryCanvas.drawBitmap(source, null, galleryRect, galleryPaint);
    }

    public static synchronized Bitmap finishGalleryCanvas() {
        if (galleryCanvas != null) {
            galleryCanvas.restore();
        }
        return galleryBitmap;
    }

    public static Bitmap createPremultipliedBitmapFromBGRA(byte[] bgra, int width, int height) {
        if (bgra == null || width <= 0 || height <= 0 || bgra.length < width * height * 4) {
            return null;
        }
        final byte[] rgba = new byte[width * height * 4];
        for (int i = 0; i < width * height * 4; i += 4) {
            rgba[i] = bgra[i + 2];
            rgba[i + 1] = bgra[i + 1];
            rgba[i + 2] = bgra[i];
            rgba[i + 3] = bgra[i + 3];
        }
        final Bitmap bitmap = Bitmap.createBitmap(width, height, Bitmap.Config.ARGB_8888);
        bitmap.setPremultiplied(true);
        bitmap.copyPixelsFromBuffer(ByteBuffer.wrap(rgba));
        return bitmap;
    }
}

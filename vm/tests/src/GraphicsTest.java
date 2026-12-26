// android.graphics drawing, checked pixel by pixel, and the layout, drawing and input of the views.
import android.content.Context;
import android.graphics.*;
import android.graphics.drawable.*;
import android.view.*;
import android.widget.*;

public class GraphicsTest {
    static int failures;

    static void check(String what, boolean ok) {
        System.out.println((ok ? "PASS  " : "FAIL  ") + what);
        if (!ok) failures++;
    }
    static void color(String what, Bitmap b, int x, int y, int want) {
        int got = b.getPixel(x, y);
        boolean ok = true;
        for (int shift = 0; shift < 32; shift += 8) ok &= Math.abs((got >>> shift & 255) - (want >>> shift & 255)) <= 2;
        check(what + (ok ? "" : ": " + Integer.toHexString(got) + " instead of " + Integer.toHexString(want)), ok);
    }

    static final byte[] PNG = {-119, 80, 78, 71, 13, 10, 26, 10, 0, 0, 0, 13, 73, 72, 68, 82, 0, 0, 0, 2, 0, 0, 0, 2, 8, 6, 0, 0, 0, 114, -74, 13, 36, 0, 0, 0, 19, 73, 68, 65, 84, 120, -100, 99, -8, -49, -64, -16, 31, 12, -127, 52, -120, 96, 0, 0, 63, -46, 5, -5, -53, 23, -90, -50, 0, 0, 0, 0, 73, 69, 78, 68, -82, 66, 96, -126}; // red, green / blue, clear

    public static int run() {
        failures = 0;
        shapes();
        state();
        colors();
        text();
        bitmaps();
        layout();
        widgets();
        input();
        collect();
        return failures;
    }

    static Bitmap bitmap(int w, int h) { return Bitmap.createBitmap(w, h, Bitmap.Config.ARGB_8888); }
    static Paint paint(int color) { Paint p = new Paint(); p.setColor(color); return p; }

    static void shapes() {
        Bitmap b = bitmap(40, 20);
        Canvas c = new Canvas(b);
        c.drawRect(2, 3, 10, 8, paint(Color.RED));
        check("rectangle edges", b.getPixel(2, 3) == Color.RED && b.getPixel(9, 7) == Color.RED && b.getPixel(1, 3) == 0
            && b.getPixel(2, 2) == 0 && b.getPixel(10, 7) == 0 && b.getPixel(9, 8) == 0);
        c.drawCircle(30, 10, 8, paint(Color.BLUE));
        check("circle", b.getPixel(30, 10) == Color.BLUE && b.getPixel(23, 3) == 0);
        Paint line = paint(Color.GREEN);
        line.setStrokeWidth(2);
        c.drawLine(0, 15, 20, 15, line);
        check("line", b.getPixel(5, 14) == Color.GREEN && b.getPixel(5, 15) == Color.GREEN && b.getPixel(5, 16) == 0);
        Path p = new Path();
        p.addRect(0, 0, 9, 9, Path.Direction.CW);
        p.addRect(3, 3, 6, 6, Path.Direction.CW);
        p.setFillType(Path.FillType.EVEN_ODD);
        b.eraseColor(0);
        c.drawPath(p, paint(Color.WHITE));
        check("even-odd path", b.getPixel(1, 1) == Color.WHITE && b.getPixel(4, 4) == 0 && b.getPixel(7, 7) == Color.WHITE);
        b.eraseColor(0);
        Paint both = paint(Color.RED);
        both.setStyle(Paint.Style.STROKE);
        both.setStrokeWidth(2);
        c.drawRect(5, 5, 15, 15, both);
        check("stroke", b.getPixel(4, 10) == Color.RED && b.getPixel(5, 10) == Color.RED && b.getPixel(10, 10) == 0);
        b.eraseColor(0);
        c.drawPoints(new float[] {3, 3, 8, 8}, line);
        check("points", b.getPixel(3, 3) == Color.GREEN && b.getPixel(8, 8) == Color.GREEN && b.getPixel(5, 5) == 0);
    }

    static void state() {
        Bitmap b = bitmap(20, 20);
        Canvas c = new Canvas(b);
        int before = c.save();
        c.translate(5, 5);
        c.scale(2, 3);
        c.drawRect(0, 0, 1, 1, paint(Color.RED));
        check("translate and scale", b.getPixel(6, 7) == Color.RED && b.getPixel(7, 7) == 0 && b.getPixel(6, 8) == 0 && b.getPixel(4, 5) == 0);
        c.restoreToCount(before);
        check("save and restore", c.getSaveCount() == 1);
        c.save();
        c.rotate(90, 10, 10);
        c.drawRect(10, 0, 12, 4, paint(Color.BLUE)); // the top goes to the right
        c.restore();
        check("rotate", b.getPixel(18, 11) == Color.BLUE && b.getPixel(18, 9) == 0);
        c.save();
        check("clip", c.clipRect(0, 0, 3, 3) && !c.clipRect(5, 5, 9, 9));
        c.drawColor(Color.GREEN);
        c.restore();
        check("nothing is drawn outside the clip", b.getPixel(1, 1) == 0 && b.getPixel(6, 6) == Color.RED);
        Rect bounds = c.getClipBounds();
        check("clip bounds", bounds.width() == 20 && bounds.height() == 20);
        Matrix m = new Matrix();
        m.setRotate(90);
        m.postTranslate(4, 0);
        float[] at = {1, 2};
        m.mapPoints(at);
        check("matrix", Math.abs(at[0] - 2) < 1e-4f && Math.abs(at[1] - 1) < 1e-4f && m.invert(m));
        c.setMatrix(m);
        Matrix read = new Matrix();
        c.getMatrix(read);
        float[] v = new float[9], w = new float[9];
        m.getValues(v);
        read.getValues(w);
        boolean same = true;
        for (int i = 0; i < 9; i++) same &= Math.abs(v[i] - w[i]) < 1e-4f;
        check("setMatrix", same);
    }

    static void colors() {
        Bitmap b = bitmap(10, 10);
        Canvas c = new Canvas(b);
        c.drawColor(0xff0000ff);
        c.drawRect(0, 0, 10, 10, paint(0x80ff0000));
        color("source over", b, 5, 5, 0xff80007f);
        Paint clear = new Paint();
        clear.setXfermode(new PorterDuffXfermode(PorterDuff.Mode.CLEAR));
        c.drawRect(0, 0, 5, 10, clear);
        check("clear", b.getPixel(2, 2) == 0 && b.getPixel(7, 7) != 0);
        c.drawColor(Color.RED, PorterDuff.Mode.SRC_ATOP);
        check("source atop", b.getPixel(2, 2) == 0 && b.getPixel(7, 7) == Color.RED);
        b.eraseColor(0x40ffffff);
        color("half transparent pixels", b, 0, 0, 0x40ffffff);
        Bitmap g = bitmap(100, 4);
        Paint p = new Paint();
        p.setShader(new LinearGradient(20, 0, 80, 0, Color.BLACK, Color.WHITE, Shader.TileMode.CLAMP));
        new Canvas(g).drawPaint(p);
        color("gradient start", g, 5, 1, Color.BLACK);
        color("gradient middle", g, 50, 1, 0xff818181);
        color("gradient end", g, 95, 1, Color.WHITE);
        b.eraseColor(0);
        c.saveLayerAlpha(new RectF(0, 0, 10, 10), 128);
        c.drawRect(0, 0, 6, 10, paint(Color.RED));
        c.drawRect(4, 0, 10, 10, paint(Color.RED));
        c.restore();
        color("a layer blends as a whole", b, 5, 5, 0x80ff0000);
        check("color parsing", Color.parseColor("#80ff0001") == 0x80ff0001 && Color.parseColor("red") == Color.RED);
    }

    static int inked(Bitmap b, int x0, int x1) {
        int n = 0;
        for (int y = 0; y < b.getHeight(); y++) for (int x = x0; x < x1; x++) if (b.getPixel(x, y) != 0) n++;
        return n;
    }
    static void text() {
        Paint p = new Paint(Paint.ANTI_ALIAS_FLAG);
        p.setTextSize(20);
        float one = p.measureText("m"), five = p.measureText("mmmmm");
        check("text width", one > 8 && Math.abs(five - 5 * one) < 1);
        Paint.FontMetrics fm = p.getFontMetrics();
        check("font metrics", fm.ascent < -10 && fm.descent > 2 && fm.descent < 10);
        Rect r = new Rect();
        p.getTextBounds("x", 0, 1, r);
        check("text bounds", r.top < -6 && r.bottom >= 0 && r.bottom <= 1 && r.width() > 5);
        Bitmap b = bitmap(100, 40);
        Canvas c = new Canvas(b);
        c.drawText("H", 10, 30, p);
        check("text stands on its baseline", inked(b, 10, 30) > 40 && inked(b, 40, 100) == 0 && b.getPixel(12, 33) == 0 && Color.alpha(b.getPixel(12, 20)) > 100);
        b.eraseColor(0);
        p.setTextAlign(Paint.Align.RIGHT);
        c.drawText("H", 90, 30, p);
        check("text alignment", inked(b, 70, 90) > 40 && inked(b, 91, 100) == 0);
        p.setTypeface(Typeface.MONOSPACE);
        check("monospace", Math.abs(p.measureText("i") - p.measureText("m")) < 0.01f);
    }

    static void bitmaps() {
        BitmapFactory.Options size = new BitmapFactory.Options();
        size.inJustDecodeBounds = true;
        check("decoding only the size", BitmapFactory.decodeByteArray(PNG, 0, PNG.length, size) == null && size.outWidth == 2 && size.outHeight == 2);
        Bitmap b = BitmapFactory.decodeByteArray(PNG, 0, PNG.length);
        check("PNG", b.getPixel(0, 0) == Color.RED && b.getPixel(1, 0) == Color.GREEN && b.getPixel(0, 1) == Color.BLUE && b.getPixel(1, 1) == 0);
        check("garbage is no image", BitmapFactory.decodeByteArray(new byte[20], 0, 20) == null);
        Bitmap big = bitmap(8, 8);
        Canvas c = new Canvas(big);
        c.drawBitmap(b, null, new Rect(0, 0, 8, 8), null);
        check("scaled bitmap", big.getPixel(1, 1) == Color.RED && big.getPixel(6, 1) == Color.GREEN && big.getPixel(1, 6) == Color.BLUE && big.getPixel(6, 6) == 0);
        big.eraseColor(0);
        c.drawBitmap(b, new Rect(1, 0, 2, 1), new Rect(0, 0, 4, 4), null);
        check("part of a bitmap", big.getPixel(1, 1) == Color.GREEN && big.getPixel(3, 3) == Color.GREEN && big.getPixel(5, 5) == 0);
        big.eraseColor(0);
        Paint tint = new Paint();
        tint.setColorFilter(new PorterDuffColorFilter(Color.WHITE, PorterDuff.Mode.SRC_ATOP));
        c.drawBitmap(b, 0, 0, tint);
        check("tinted bitmap", big.getPixel(0, 0) == Color.WHITE && big.getPixel(1, 1) == 0);
        int[] pixels = new int[4];
        b.getPixels(pixels, 0, 2, 0, 0, 2, 2);
        check("getPixels", pixels[0] == Color.RED && pixels[3] == 0);
        check("getPixels checks its range", throwsFor(b));
    }
    static boolean throwsFor(Bitmap b) {
        try { b.getPixels(new int[3], 0, 2, 0, 0, 2, 2); return false; } catch (RuntimeException e) { return true; }
    }

    static final Context CONTEXT = new android.app.Activity();

    static void show(View v, int w, int h) {
        v.measure(View.MeasureSpec.makeMeasureSpec(w, View.MeasureSpec.EXACTLY), View.MeasureSpec.makeMeasureSpec(h, View.MeasureSpec.EXACTLY));
        v.layout(0, 0, w, h);
    }
    static String box(View v) { return v.getLeft() + "," + v.getTop() + " " + v.getWidth() + "x" + v.getHeight(); }
    static View sized(int w, int h) { View v = new View(CONTEXT); v.setMinimumWidth(w); v.setMinimumHeight(h); return v; }

    static void layout() {
        LinearLayout column = new LinearLayout(CONTEXT);
        column.setOrientation(LinearLayout.VERTICAL);
        column.setPadding(5, 5, 5, 5);
        View fixed = new View(CONTEXT), rest = new View(CONTEXT), third = new View(CONTEXT);
        LinearLayout.LayoutParams p = new LinearLayout.LayoutParams(30, 20);
        p.gravity = Gravity.RIGHT;
        p.bottomMargin = 10;
        column.addView(fixed, p);
        column.addView(rest, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, 0, 2));
        column.addView(third, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, 0, 1));
        show(column, 100, 100);
        check("LinearLayout: " + box(fixed) + " / " + box(rest) + " / " + box(third),
            box(fixed).equals("65,5 30x20") && box(rest).equals("5,35 90x40") && box(third).equals("5,75 90x20"));

        FrameLayout frame = new FrameLayout(CONTEXT);
        View centered = new View(CONTEXT);
        frame.addView(centered, new FrameLayout.LayoutParams(20, 10, Gravity.CENTER));
        show(frame, 100, 60);
        check("FrameLayout: " + box(centered), box(centered).equals("40,25 20x10"));
        fixed.setVisibility(View.GONE);
        show(column, 100, 100);
        check("GONE takes no room: " + box(rest), box(rest).equals("5,5 90x60"));

        RelativeLayout relative = new RelativeLayout(CONTEXT);
        View a = new View(CONTEXT), b = new View(CONTEXT);
        a.setId(7);
        RelativeLayout.LayoutParams pa = new RelativeLayout.LayoutParams(20, 20), pb = new RelativeLayout.LayoutParams(10, 10);
        pa.addRule(RelativeLayout.CENTER_IN_PARENT);
        pb.addRule(RelativeLayout.BELOW, 7);
        pb.addRule(RelativeLayout.ALIGN_PARENT_RIGHT);
        relative.addView(a, pa);
        relative.addView(b, pb);
        show(relative, 100, 100);
        check("RelativeLayout: " + box(a) + " / " + box(b), box(a).equals("40,40 20x20") && box(b).equals("90,60 10x10"));
        check("findViewById", relative.findViewById(7) == a && relative.findViewById(8) == null);
    }

    static void widgets() {
        TextView t = new TextView(CONTEXT);
        t.setTextSize(android.util.TypedValue.COMPLEX_UNIT_PX, 20);
        t.setText("word word word word");
        int unlimited = View.MeasureSpec.makeMeasureSpec(0, View.MeasureSpec.UNSPECIFIED);
        t.measure(unlimited, unlimited);
        int width = t.getMeasuredWidth(), height = t.getMeasuredHeight();
        t.measure(View.MeasureSpec.makeMeasureSpec(width / 2 + 5, View.MeasureSpec.EXACTLY), unlimited);
        check("TextView breaks lines", width > 100 && height >= 20 && t.getMeasuredHeight() > height * 3 / 2);

        FrameLayout frame = new FrameLayout(CONTEXT);
        GradientDrawable round = new GradientDrawable();
        round.setColor(Color.RED);
        round.setCornerRadius(20);
        frame.setBackground(round);
        View half = new View(CONTEXT);
        half.setBackgroundColor(Color.BLUE);
        half.setAlpha(0.5f);
        frame.addView(half, new FrameLayout.LayoutParams(10, 10, Gravity.CENTER));
        show(frame, 60, 60);
        Bitmap b = bitmap(60, 60);
        frame.draw(new Canvas(b));
        check("rounded background", b.getPixel(0, 0) == 0 && b.getPixel(30, 5) == Color.RED);
        color("alpha of a view", b, 30, 30, 0xff80007f);
    }

    static MotionEvent event(int action, float x, float y) { return MotionEvent.obtain(0, 0, action, x, y, 0); }

    static void input() {
        final int[] clicks = new int[2];
        ScrollView scroll = new ScrollView(CONTEXT);
        LinearLayout column = new LinearLayout(CONTEXT);
        column.setOrientation(LinearLayout.VERTICAL);
        scroll.addView(column);
        for (int i = 0; i < 2; i++) {
            final int index = i;
            View v = new View(CONTEXT);
            v.setOnClickListener(new View.OnClickListener() { public void onClick(View w) { clicks[index]++; } });
            column.addView(v, new LinearLayout.LayoutParams(100, 100));
        }
        show(scroll, 100, 100);
        scroll.dispatchTouchEvent(event(MotionEvent.ACTION_DOWN, 50, 80));
        scroll.dispatchTouchEvent(event(MotionEvent.ACTION_UP, 50, 80));
        check("click", clicks[0] == 1 && clicks[1] == 0);
        scroll.dispatchTouchEvent(event(MotionEvent.ACTION_DOWN, 50, 80));
        for (int y = 70; y >= 20; y -= 10) scroll.dispatchTouchEvent(event(MotionEvent.ACTION_MOVE, 50, y));
        scroll.dispatchTouchEvent(event(MotionEvent.ACTION_UP, 50, 20));
        check("dragging scrolls instead of clicking: " + scroll.getScrollY(), clicks[0] == 1 && scroll.getScrollY() > 30 && scroll.getScrollY() <= 60);
        scroll.dispatchTouchEvent(event(MotionEvent.ACTION_DOWN, 50, 90));
        scroll.dispatchTouchEvent(event(MotionEvent.ACTION_UP, 50, 90));
        check("touches follow the scroll position", clicks[0] == 1 && clicks[1] == 1);

        SeekBar seek = new SeekBar(CONTEXT);
        seek.setMax(100);
        show(seek, 200, 40);
        seek.dispatchTouchEvent(event(MotionEvent.ACTION_DOWN, 100, 20));
        seek.dispatchTouchEvent(event(MotionEvent.ACTION_UP, 100, 20));
        check("SeekBar: " + seek.getProgress(), Math.abs(seek.getProgress() - 50) <= 2);
        CheckBox box = new CheckBox(CONTEXT);
        box.performClick();
        check("CheckBox", box.isChecked());
    }

    /** Canvases and fonts hold native memory, which the collector releases. */
    static void collect() {
        Bitmap b = bitmap(16, 16);
        for (int i = 0; i < 20000; i++) new Canvas(b).drawColor(0xff000000 | i);
        System.gc();
        check("20000 canvases", b.getPixel(3, 3) == (0xff000000 | 19999));
    }
}

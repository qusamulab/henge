package android.widget;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Typeface;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.View;
import java.util.ArrayList;

/** Plain text, broken into lines at spaces. */
public class TextView extends View {
    private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final ArrayList<String> lines = new ArrayList<String>();
    private CharSequence text = "";
    private int color = 0xde000000, gravity = Gravity.TOP | Gravity.LEFT, maxLines = Integer.MAX_VALUE, brokenFor = -1;
    private float spacingAdd, spacingMultiplier = 1;
    private boolean singleLine;

    public TextView(Context c) { super(c); setTextSize(14); }
    public TextView(Context c, android.util.AttributeSet attrs) { this(c); }
    public TextView(Context c, android.util.AttributeSet attrs, int style) { this(c); }

    private void changed() { brokenFor = -1; requestLayout(); }
    public CharSequence getText() { return text; }
    public final void setText(CharSequence t) {
        String now = t == null ? "" : t.toString();
        if (now.equals(text.toString())) return;
        text = now;
        changed();
    }
    public final void setText(int resource) { throw new android.content.res.Resources.NotFoundException("String resource ID #0x" + Integer.toHexString(resource)); }
    public void append(CharSequence more) { setText(text.toString() + more); }
    public final void append(CharSequence more, int start, int end) { append(more.toString().substring(start, end)); }
    public int length() { return text.length(); }

    public float getTextSize() { return paint.getTextSize(); }
    public void setTextSize(float sp) { setTextSize(TypedValue.COMPLEX_UNIT_SP, sp); }
    public void setTextSize(int unit, float size) { paint.setTextSize(TypedValue.applyDimension(unit, size, getResources().getDisplayMetrics())); changed(); }
    public void setTextColor(int c) { color = c; invalidate(); }
    public final int getCurrentTextColor() { return color; }
    public Typeface getTypeface() { return paint.getTypeface(); }
    public void setTypeface(Typeface t) { paint.setTypeface(t); changed(); }
    public void setTypeface(Typeface t, int style) { setTypeface(Typeface.create(t, style)); }
    public int getGravity() { return gravity; }
    public void setGravity(int g) {
        if ((g & Gravity.HORIZONTAL_GRAVITY_MASK) == 0) g |= Gravity.LEFT;
        if ((g & Gravity.VERTICAL_GRAVITY_MASK) == 0) g |= Gravity.TOP;
        gravity = g;
        invalidate();
    }
    public void setSingleLine() { setSingleLine(true); }
    public void setSingleLine(boolean on) { singleLine = on; changed(); }
    public void setLines(int n) { setMaxLines(n); }
    public void setMaxLines(int n) { maxLines = n; changed(); }
    public int getMaxLines() { return maxLines; }
    public void setLineSpacing(float add, float multiplier) { spacingAdd = add; spacingMultiplier = multiplier; changed(); }
    public int getLineHeight() { return Math.round(paint.getFontMetricsInt(null) * spacingMultiplier + spacingAdd); }
    public int getLineCount() { return lines.size(); }

    private void add(String line) { if (lines.size() < maxLines) lines.add(line); }
    private void breakLines(int width) {
        if (brokenFor == width) return;
        brokenFor = width;
        lines.clear();
        String all = text.toString();
        if (singleLine) { add(all.replace('\n', ' ')); return; }
        for (int start = 0; start <= all.length(); ) {
            int end = all.indexOf('\n', start);
            if (end < 0) end = all.length();
            String rest = all.substring(start, end);
            while (rest.length() > 0 && lines.size() < maxLines) {
                int fits = Math.max(1, paint.breakText(rest, true, width, null));
                if (fits >= rest.length()) break;
                int space = rest.lastIndexOf(' ', fits);
                int cut = space > 0 ? space : fits;
                add(rest.substring(0, cut));
                rest = rest.substring(space > 0 ? cut + 1 : cut);
            }
            add(rest);
            start = end + 1;
        }
    }

    /** Room left of the text, for a check box. */
    int henge_markWidth() { return 0; }

    protected void onMeasure(int widthSpec, int heightSpec) {
        int padding = getPaddingLeft() + getPaddingRight() + henge_markWidth();
        boolean unlimited = MeasureSpec.getMode(widthSpec) == MeasureSpec.UNSPECIFIED;
        breakLines(unlimited ? Integer.MAX_VALUE : Math.max(0, MeasureSpec.getSize(widthSpec) - padding));
        float widest = 0;
        for (int i = 0; i < lines.size(); i++) widest = Math.max(widest, paint.measureText(lines.get(i)));
        int w = Math.max((int) Math.ceil(widest) + padding, getSuggestedMinimumWidth());
        int h = Math.max(lines.size() * getLineHeight() + getPaddingTop() + getPaddingBottom(), getSuggestedMinimumHeight());
        setMeasuredDimension(resolveSize(w, widthSpec), resolveSize(h, heightSpec));
    }
    protected void onDraw(Canvas c) {
        int left = getPaddingLeft() + henge_markWidth(), right = getWidth() - getPaddingRight();
        breakLines(Math.max(0, right - left));
        int lineHeight = getLineHeight();
        float y = Gravity.henge_y(gravity, getPaddingTop(), getHeight() - getPaddingBottom(), lines.size() * lineHeight) - paint.ascent();
        paint.setColor(color);
        if (!isEnabled()) paint.setAlpha(paint.getAlpha() * 38 / 100);
        for (int i = 0; i < lines.size(); i++, y += lineHeight) {
            int width = (int) Math.ceil(paint.measureText(lines.get(i)));
            c.drawText(lines.get(i), Gravity.henge_x(gravity, left, right, width), y, paint);
        }
    }
}

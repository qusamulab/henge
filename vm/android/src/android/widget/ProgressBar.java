package android.widget;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.view.View;

/** Always the horizontal bar. */
public class ProgressBar extends View {
    static final int TRACK = 0x42000000, FILL = 0xff009688;
    final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
    private int max = 100, progress;

    public ProgressBar(Context c) { super(c); }
    public ProgressBar(Context c, android.util.AttributeSet attrs) { super(c); }
    public ProgressBar(Context c, android.util.AttributeSet attrs, int style) { super(c); }

    public int getMax() { return max; }
    public void setMax(int m) { max = Math.max(0, m); setProgress(progress); invalidate(); }
    public int getProgress() { return progress; }
    public void setProgress(int p) { progress = Math.max(0, Math.min(max, p)); invalidate(); }
    public final void incrementProgressBy(int d) { setProgress(progress + d); }
    public boolean isIndeterminate() { return false; }
    public void setIndeterminate(boolean on) {}

    protected void onMeasure(int widthSpec, int heightSpec) {
        float dp = getResources().getDisplayMetrics().density;
        setMeasuredDimension(resolveSize(Math.max((int) (48 * dp), getSuggestedMinimumWidth()), widthSpec),
                             resolveSize(Math.max((int) (32 * dp) + getPaddingTop() + getPaddingBottom(), getSuggestedMinimumHeight()), heightSpec));
    }
    /** Where the bar starts and how long it is. */
    float henge_start() { return getPaddingLeft(); }
    float henge_length() { return getWidth() - getPaddingLeft() - getPaddingRight(); }
    float henge_filled() { return max == 0 ? 0 : henge_length() * progress / max; }
    protected void onDraw(Canvas c) {
        float half = 2 * getResources().getDisplayMetrics().density, y = getHeight() / 2f, x = henge_start();
        paint.setColor(TRACK);
        c.drawRect(x, y - half, x + henge_length(), y + half, paint);
        paint.setColor(FILL);
        c.drawRect(x, y - half, x + henge_filled(), y + half, paint);
    }
}

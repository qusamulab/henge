package android.widget;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Path;

public class CheckBox extends CompoundButton {
    private static final int OFF = 0x8a000000, ON = 0xff009688;
    private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);

    public CheckBox(Context c) { super(c); }
    public CheckBox(Context c, android.util.AttributeSet attrs) { super(c); }
    public CheckBox(Context c, android.util.AttributeSet attrs, int style) { super(c); }

    int henge_markWidth() { return (int) (32 * getResources().getDisplayMetrics().density); }
    protected void onDraw(Canvas c) {
        super.onDraw(c);
        float dp = getResources().getDisplayMetrics().density, l = getPaddingLeft() + 7 * dp, t = getHeight() / 2f - 9 * dp;
        paint.setStrokeWidth(2 * dp);
        paint.setColor(isChecked() ? ON : OFF);
        paint.setStyle(isChecked() ? Paint.Style.FILL_AND_STROKE : Paint.Style.STROKE);
        c.drawRoundRect(l + dp, t + dp, l + 17 * dp, t + 17 * dp, dp, dp, paint);
        if (!isChecked()) return;
        Path tick = new Path();
        tick.moveTo(l + 4 * dp, t + 9 * dp);
        tick.lineTo(l + 8 * dp, t + 13 * dp);
        tick.lineTo(l + 14 * dp, t + 5 * dp);
        paint.setStyle(Paint.Style.STROKE);
        paint.setColor(0xffffffff);
        c.drawPath(tick, paint);
    }
}

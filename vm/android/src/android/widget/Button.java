package android.widget;

import android.content.Context;
import android.graphics.drawable.GradientDrawable;
import android.view.Gravity;

public class Button extends TextView {
    private static final int FACE = 0xffd6d7d7, PRESSED = 0xffb5b6b6;
    private final GradientDrawable face = new GradientDrawable();

    public Button(Context c) {
        super(c);
        float dp = getResources().getDisplayMetrics().density;
        setGravity(Gravity.CENTER);
        setClickable(true);
        setFocusable(true);
        setMinimumWidth((int) (88 * dp));
        setMinimumHeight((int) (48 * dp));
        setPadding((int) (12 * dp), (int) (10 * dp), (int) (12 * dp), (int) (10 * dp));
        face.setColor(FACE);
        face.setCornerRadius(4 * dp);
        setBackground(face);
    }
    public Button(Context c, android.util.AttributeSet attrs) { this(c); }
    public Button(Context c, android.util.AttributeSet attrs, int style) { this(c); }

    public void setPressed(boolean on) {
        super.setPressed(on);
        face.setColor(on ? PRESSED : FACE);
    }
}

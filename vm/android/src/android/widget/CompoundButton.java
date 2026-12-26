package android.widget;

import android.content.Context;
import android.view.Gravity;

public abstract class CompoundButton extends Button {
    public interface OnCheckedChangeListener { void onCheckedChanged(CompoundButton button, boolean checked); }

    private boolean checked;
    private OnCheckedChangeListener listener;

    public CompoundButton(Context c) {
        super(c);
        setBackground(null);
        setMinimumWidth(0);
        setPadding(0, 0, 0, 0);
        setGravity(Gravity.LEFT | Gravity.CENTER_VERTICAL);
    }
    public CompoundButton(Context c, android.util.AttributeSet attrs) { this(c); }
    public CompoundButton(Context c, android.util.AttributeSet attrs, int style) { this(c); }

    public boolean isChecked() { return checked; }
    public void setChecked(boolean on) {
        if (on == checked) return;
        checked = on;
        invalidate();
        if (listener != null) listener.onCheckedChanged(this, on);
    }
    public void toggle() { setChecked(!checked); }
    public void setOnCheckedChangeListener(OnCheckedChangeListener l) { listener = l; }
    public boolean performClick() { toggle(); return super.performClick(); }
}

package android.widget;

import android.content.Context;
import android.graphics.Canvas;
import android.view.MotionEvent;

public class SeekBar extends ProgressBar {
    public interface OnSeekBarChangeListener {
        void onProgressChanged(SeekBar bar, int progress, boolean fromUser);
        void onStartTrackingTouch(SeekBar bar);
        void onStopTrackingTouch(SeekBar bar);
    }
    private OnSeekBarChangeListener listener;
    private boolean fromUser;

    public SeekBar(Context c) { super(c); }
    public SeekBar(Context c, android.util.AttributeSet attrs) { super(c); }
    public SeekBar(Context c, android.util.AttributeSet attrs, int style) { super(c); }

    public void setOnSeekBarChangeListener(OnSeekBarChangeListener l) { listener = l; }
    public void setProgress(int p) {
        int old = getProgress();
        super.setProgress(p);
        if (listener != null && getProgress() != old) listener.onProgressChanged(this, getProgress(), fromUser);
    }

    private float thumb() { return 8 * getResources().getDisplayMetrics().density; }
    float henge_start() { return super.henge_start() + thumb(); }
    float henge_length() { return super.henge_length() - 2 * thumb(); }
    protected void onDraw(Canvas c) {
        super.onDraw(c);
        c.drawCircle(henge_start() + henge_filled(), getHeight() / 2f, thumb(), paint);
    }
    public boolean onTouchEvent(MotionEvent e) {
        if (!isEnabled()) return false;
        int action = e.getActionMasked();
        if (action == MotionEvent.ACTION_DOWN) {
            if (getParent() != null) getParent().requestDisallowInterceptTouchEvent(true);
            if (listener != null) listener.onStartTrackingTouch(this);
        }
        if (action != MotionEvent.ACTION_CANCEL && henge_length() > 0) {
            fromUser = true;
            setProgress(Math.round((e.getX() - henge_start()) / henge_length() * getMax()));
            fromUser = false;
        }
        if ((action == MotionEvent.ACTION_UP || action == MotionEvent.ACTION_CANCEL) && listener != null) listener.onStopTrackingTouch(this);
        return true;
    }
}

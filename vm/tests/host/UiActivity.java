package dev.henge.hosttest;

import android.content.Context;
import android.graphics.*;
import android.graphics.drawable.GradientDrawable;
import android.util.Log;
import android.view.*;
import android.widget.*;

/**
 * samples/apk-ui: a screen built in code from the standard views, a view that paints itself, and a SurfaceView
 * that a thread draws with a Canvas. tests/test_vm_host.c presses the button and compares pixels.
 */
public class UiActivity extends android.app.Activity {
    static void log(String line) { Log.i("ui", line); }

    private int presses;

    protected void onCreate(android.os.Bundle state) {
        super.onCreate(state);
        final float dp = getResources().getDisplayMetrics().density;
        int pad = (int) (16 * dp);
        LinearLayout column = new LinearLayout(this);
        column.setOrientation(LinearLayout.VERTICAL);
        column.setPadding(pad, pad * 3, pad, pad);
        column.setBackgroundColor(0xffe8eef7);

        TextView title = new TextView(this);
        title.setText("Canvas and views");
        title.setTextSize(24);
        title.setTextColor(0xff1a237e);
        title.setTypeface(Typeface.DEFAULT_BOLD);
        column.addView(title);

        final TextView body = new TextView(this);
        body.setText("Text is measured, broken into lines at spaces and drawn by the host's Core Text, as this long line shows.");
        LinearLayout.LayoutParams wide = new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        wide.topMargin = pad / 2;
        column.addView(body, wide);

        LinearLayout row = new LinearLayout(this);
        row.setGravity(Gravity.CENTER_VERTICAL);
        final Button button = new Button(this);
        button.setId(1);
        button.setText("Press");
        final ProgressBar progress = new ProgressBar(this, null, android.R.attr.progressBarStyleHorizontal);
        progress.setMax(10);
        button.setOnClickListener(new View.OnClickListener() { public void onClick(View v) {
            presses++;
            button.setText("Pressed " + presses);
            progress.setProgress(presses);
            log("clicked " + presses);
        } });
        row.addView(button);
        CheckBox box = new CheckBox(this);
        box.setText("Check");
        box.setOnCheckedChangeListener(new CompoundButton.OnCheckedChangeListener() {
            public void onCheckedChanged(CompoundButton b, boolean on) { log("checked " + on); }
        });
        row.addView(box);
        column.addView(row);
        column.addView(progress, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, (int) (16 * dp)));
        SeekBar seek = new SeekBar(this);
        seek.setProgress(40);
        column.addView(seek, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));

        column.addView(new Shapes(this), new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, 0, 1));
        SurfaceView bouncing = new SurfaceView(this);
        bouncing.getHolder().addCallback(new Bouncer());
        column.addView(bouncing, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, 0, 1));
        setContentView(column);
    }

    public void onWindowFocusChanged(boolean focus) {
        View button = findViewById(1);
        int[] at = new int[2];
        button.getLocationInWindow(at);
        if (focus) log("button " + (at[0] + button.getWidth() / 2) + "," + (at[1] + button.getHeight() / 2));
    }

    /** Paints itself, and a dot where it is touched. */
    static class Shapes extends View {
        private final Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
        private final Path star = new Path();
        private float dotX = -1, dotY;

        Shapes(Context c) { super(c); }
        protected void onSizeChanged(int w, int h, int oldW, int oldH) {
            star.reset();
            float r = Math.min(w / 8f, h / 2f) * 0.9f;
            for (int i = 0; i < 5; i++) {
                double a = Math.PI * (0.8 * i - 0.5);
                float x = (float) (w * 0.625 + r * Math.cos(a)), y = (float) (h / 2.0 + r * Math.sin(a));
                if (i == 0) star.moveTo(x, y); else star.lineTo(x, y);
            }
            star.close();
        }
        protected void onDraw(Canvas c) {
            float w = getWidth(), h = getHeight(), r = Math.min(w / 8, h / 2) * 0.9f;
            c.drawColor(Color.WHITE);
            paint.setStyle(Paint.Style.FILL);
            paint.setShader(new RadialGradient(w / 8, h / 2, r, 0xffffeb3b, 0xfff44336, Shader.TileMode.CLAMP));
            c.drawCircle(w / 8, h / 2, r, paint);
            paint.setShader(null);
            c.save();
            c.rotate(20, w * 0.375f, h / 2);
            paint.setColor(0xff3f51b5);
            c.drawRoundRect(new RectF(w * 0.375f - r * 0.8f, h / 2 - r * 0.6f, w * 0.375f + r * 0.8f, h / 2 + r * 0.6f), r / 4, r / 4, paint);
            c.restore();
            paint.setColor(0xff009688);
            c.drawPath(star, paint);
            paint.setStyle(Paint.Style.STROKE);
            paint.setStrokeWidth(r / 8);
            paint.setColor(0x80e91e63);
            c.drawArc(new RectF(w * 0.875f - r * 0.8f, h / 2 - r * 0.8f, w * 0.875f + r * 0.8f, h / 2 + r * 0.8f), 30, 270, false, paint);
            if (dotX < 0) return;
            paint.setStyle(Paint.Style.FILL);
            paint.setColor(Color.BLACK);
            c.drawCircle(dotX, dotY, r / 6, paint);
        }
        public boolean onTouchEvent(MotionEvent e) {
            dotX = e.getX();
            dotY = e.getY();
            invalidate();
            return true;
        }
    }

    /** The classic lockCanvas loop. */
    static class Bouncer implements SurfaceHolder.Callback, Runnable {
        private SurfaceHolder holder;
        private Thread thread;
        private volatile boolean running;

        public void surfaceCreated(SurfaceHolder h) {
            holder = h;
            running = true;
            thread = new Thread(this, "bouncer");
            thread.start();
        }
        public void surfaceChanged(SurfaceHolder h, int format, int w, int height) { log("surface " + w + "x" + height); }
        public void surfaceDestroyed(SurfaceHolder h) {
            running = false;
            try { thread.join(); } catch (InterruptedException e) {}
            log("bouncer ended");
        }
        public void run() {
            Paint paint = new Paint(Paint.ANTI_ALIAS_FLAG);
            paint.setTextAlign(Paint.Align.CENTER);
            for (int frame = 0; running; frame++) {
                Canvas c = holder.lockCanvas();
                if (c == null) continue;
                float w = c.getWidth(), h = c.getHeight(), r = h / 8;
                c.drawColor(0xff263238);
                paint.setColor(0xffffc107);
                c.drawCircle(r + (w - 2 * r) * Math.abs(frame % 240 - 120) / 120f, h - r - (h - 2 * r) * Math.abs((float) Math.sin(frame / 20.0)), r, paint);
                paint.setColor(Color.WHITE);
                paint.setTextSize(h / 6);
                c.drawText("lockCanvas " + frame, w / 2, h / 2, paint);
                holder.unlockCanvasAndPost(c);
            }
        }
    }
}

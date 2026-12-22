package android.os;

public class Handler {
    public interface Callback { boolean handleMessage(Message m); }

    private final Looper looper;
    private final Callback callback;

    public Handler() { this(Looper.myLooper(), null); }
    public Handler(Callback cb) { this(Looper.myLooper(), cb); }
    public Handler(Looper looper) { this(looper, null); }
    public Handler(Looper looper, Callback cb) {
        if (looper == null) throw new RuntimeException("Can't create handler inside thread that has not called Looper.prepare()");
        this.looper = looper;
        callback = cb;
    }

    public final Looper getLooper() { return looper; }
    public void handleMessage(Message m) {}
    public void dispatchMessage(Message m) {
        if (m.callback != null) m.callback.run();
        else if (callback == null || !callback.handleMessage(m)) handleMessage(m);
    }

    public final boolean post(Runnable r) { return postDelayed(r, 0); }
    public final boolean postDelayed(Runnable r, long delay) { return sendMessageDelayed(Message.obtain(this, r), delay); }
    public final boolean postAtTime(Runnable r, long when) { return sendMessageAtTime(Message.obtain(this, r), when); }
    public final boolean sendMessage(Message m) { return sendMessageDelayed(m, 0); }
    public final boolean sendMessageDelayed(Message m, long delay) {
        return sendMessageAtTime(m, SystemClock.uptimeMillis() + (delay < 0 ? 0 : delay));
    }
    public boolean sendMessageAtTime(Message m, long when) {
        m.target = this;
        m.when = when;
        return looper.enqueue(m);
    }
    public final boolean sendEmptyMessage(int what) { return sendMessage(obtainMessage(what)); }
    public final boolean sendEmptyMessageDelayed(int what, long delay) { return sendMessageDelayed(obtainMessage(what), delay); }

    public final Message obtainMessage() { return Message.obtain(this); }
    public final Message obtainMessage(int what) { return Message.obtain(this, what); }
    public final Message obtainMessage(int what, Object obj) { return Message.obtain(this, what, obj); }
    public final Message obtainMessage(int what, int arg1, int arg2) { return Message.obtain(this, what, arg1, arg2); }
    public final Message obtainMessage(int what, int arg1, int arg2, Object obj) { return Message.obtain(this, what, arg1, arg2, obj); }

    public final boolean hasMessages(int what) { return looper.has(this, what); }
    public final void removeMessages(int what) { looper.remove(this, null, true, what, null); }
    public final void removeMessages(int what, Object obj) { looper.remove(this, null, true, what, obj); }
    public final void removeCallbacks(Runnable r) { if (r != null) looper.remove(this, r, false, 0, null); }
    public final void removeCallbacksAndMessages(Object token) { looper.remove(this, null, false, 0, token); }

    /** Called by the host on the main thread. */
    public static void runPending() {
        long now = SystemClock.uptimeMillis();
        for (Message m; (m = Looper.getMainLooper().poll(now)) != null; ) m.target.dispatchMessage(m);
    }
}

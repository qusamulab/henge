package android.os;

public class HandlerThread extends Thread {
    private Looper looper;

    public HandlerThread(String name) { super(name); }
    public HandlerThread(String name, int priority) { super(name); }

    protected void onLooperPrepared() {}
    public void run() {
        Looper.prepare();
        synchronized (this) {
            looper = Looper.myLooper();
            notifyAll();
        }
        onLooperPrepared();
        Looper.loop();
    }
    /** Waits until the thread has a looper; null if it is not running. */
    public synchronized Looper getLooper() {
        while (isAlive() && looper == null) {
            try { wait(); } catch (InterruptedException e) {}
        }
        return looper;
    }
    public boolean quit() { Looper l = getLooper(); if (l != null) l.quit(); return l != null; }
    public boolean quitSafely() { Looper l = getLooper(); if (l != null) l.quitSafely(); return l != null; }
}

package android.os;

import java.util.ArrayList;

/** A thread's message queue. The host drains the main one once per frame (Handler.runPending). */
public class Looper {
    private static final Looper MAIN = new Looper(Thread.henge_mainThread());
    private static final ThreadLocal<Looper> current = new ThreadLocal<Looper>();

    private final Thread thread;
    private final ArrayList<Message> queue = new ArrayList<Message>(); // by time, then by arrival
    private boolean quit;

    private Looper(Thread t) { thread = t; }

    public static Looper getMainLooper() { return MAIN; }
    public static Looper myLooper() { return Thread.currentThread() == MAIN.thread ? MAIN : current.get(); }
    public static void prepare() {
        if (myLooper() != null) throw new RuntimeException("Only one Looper may be created per thread");
        current.set(new Looper(Thread.currentThread()));
    }
    public static void loop() {
        Looper me = myLooper();
        if (me == null) throw new RuntimeException("No Looper; Looper.prepare() wasn't called on this thread.");
        if (me == MAIN) throw new RuntimeException("The host runs the main looper");
        for (Message m; (m = me.next()) != null; ) m.target.dispatchMessage(m);
    }

    public Thread getThread() { return thread; }
    public boolean isCurrentThread() { return Thread.currentThread() == thread; }
    public synchronized void quit() {
        if (this == MAIN) throw new IllegalStateException("Main thread not allowed to quit.");
        quit = true;
        queue.clear();
        notifyAll();
    }
    /** Messages that are already due still run. */
    public synchronized void quitSafely() {
        if (this == MAIN) throw new IllegalStateException("Main thread not allowed to quit.");
        quit = true;
        long now = SystemClock.uptimeMillis();
        while (!queue.isEmpty() && queue.get(queue.size() - 1).when > now) queue.remove(queue.size() - 1);
        notifyAll();
    }

    synchronized boolean enqueue(Message m) {
        if (quit) return false;
        int i = queue.size();
        while (i > 0 && queue.get(i - 1).when > m.when) i--;
        queue.add(i, m);
        notifyAll();
        return true;
    }

    /** The next message that is due by now, or null. */
    synchronized Message poll(long now) {
        return queue.isEmpty() || queue.get(0).when > now ? null : queue.remove(0);
    }

    /** Waits for the next message; null once the looper has quit. */
    private synchronized Message next() {
        for (;;) {
            long now = SystemClock.uptimeMillis();
            Message m = poll(now);
            if (m != null) return m;
            if (quit) return null;
            try {
                wait(queue.isEmpty() ? 0 : queue.get(0).when - now);
            } catch (InterruptedException e) {
                // the queue decides when to stop
            }
        }
    }

    /** Removes h's messages: those with this callback, this what, or (neither given) all; token null matches any. */
    synchronized void remove(Handler h, Runnable callback, boolean byWhat, int what, Object token) {
        for (int i = queue.size() - 1; i >= 0; i--) {
            Message m = queue.get(i);
            if (m.target != h || (token != null && m.obj != token)) continue;
            if (callback != null ? m.callback == callback : !byWhat || (m.callback == null && m.what == what)) queue.remove(i);
        }
    }
    /** For View.removeCallbacks: every View.post makes its own Handler. */
    public synchronized void henge_removeCallbacks(Runnable callback) {
        for (int i = queue.size() - 1; i >= 0; i--) if (callback != null && queue.get(i).callback == callback) queue.remove(i);
    }
    synchronized boolean has(Handler h, int what) {
        for (int i = 0; i < queue.size(); i++) {
            Message m = queue.get(i);
            if (m.target == h && m.callback == null && m.what == what) return true;
        }
        return false;
    }
}

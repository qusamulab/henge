package java.lang;

import java.util.HashMap;

/** A native thread. The VM's global lock lets one run at a time and switches at calls and loops. */
public class Thread implements Runnable {
    public static final int MIN_PRIORITY = 1, NORM_PRIORITY = 5, MAX_PRIORITY = 10;

    public interface UncaughtExceptionHandler { void uncaughtException(Thread t, Throwable e); }

    private static UncaughtExceptionHandler defaultHandler;
    private static long lastId;

    private final Runnable target;
    private final long id;
    private String name;
    private boolean started, alive, daemon;
    private int priority = NORM_PRIORITY;
    private UncaughtExceptionHandler handler;
    HashMap<ThreadLocal<?>, java.lang.Object> locals; // only this thread uses it

    public Thread() { this(null, null); }
    public Thread(Runnable r) { this(r, null); }
    public Thread(String name) { this(null, name); }
    public Thread(Runnable r, String name) {
        target = r;
        id = ++lastId;
        this.name = name != null ? name : "Thread-" + id;
    }

    /** Called by the VM for threads Java did not create. */
    private static Thread henge_attach(boolean main) {
        Thread t = new Thread(null, main ? "main" : null);
        t.started = t.alive = true;
        return t;
    }

    public static native Thread currentThread();
    public static native Thread henge_mainThread();
    public static native void yield();
    public static native boolean interrupted();
    public static native boolean holdsLock(java.lang.Object o);
    public native void interrupt();
    public native boolean isInterrupted();

    public static void sleep(long millis) throws InterruptedException {
        if (millis < 0) throw new IllegalArgumentException("negative timeout");
        nSleep(millis);
    }
    public static void sleep(long millis, int nanos) throws InterruptedException { sleep(nanos > 0 ? millis + 1 : millis); }
    private static native void nSleep(long millis);
    private native boolean nStart();
    private static native void nUncaught(String message);

    public void run() { if (target != null) target.run(); }

    public synchronized void start() {
        if (started) throw new IllegalThreadStateException("already started");
        started = alive = true;
        if (!nStart()) {
            alive = false;
            throw new OutOfMemoryError("could not create a thread");
        }
    }

    /** The new thread's entry point. */
    private void henge_run() {
        try {
            run();
        } catch (Throwable e) {
            UncaughtExceptionHandler h = handler != null ? handler : defaultHandler;
            if (h != null) h.uncaughtException(this, e);
            else nUncaught("uncaught exception in thread " + name + ": " + e);
        } finally {
            synchronized (this) {
                alive = false;
                notifyAll();
            }
        }
    }

    public final void join() throws InterruptedException { join(0); }
    public final synchronized void join(long millis) throws InterruptedException {
        long end = System.nanoTime() + millis * 1000000L;
        while (alive) {
            if (millis == 0) { wait(); continue; }
            long left = (end - System.nanoTime() + 999999L) / 1000000L;
            if (left <= 0) return;
            wait(left);
        }
    }

    public final boolean isAlive() { return alive; }
    public final void setDaemon(boolean d) { daemon = d; }
    public final boolean isDaemon() { return daemon; }
    public final String getName() { return name; }
    public final void setName(String n) { name = n; }
    public final int getPriority() { return priority; }
    public final void setPriority(int p) { priority = p; }
    public long getId() { return id; }
    public StackTraceElement[] getStackTrace() { return new StackTraceElement[0]; }
    public UncaughtExceptionHandler getUncaughtExceptionHandler() { return handler; }
    public void setUncaughtExceptionHandler(UncaughtExceptionHandler h) { handler = h; }
    public static UncaughtExceptionHandler getDefaultUncaughtExceptionHandler() { return defaultHandler; }
    public static void setDefaultUncaughtExceptionHandler(UncaughtExceptionHandler h) { defaultHandler = h; }
    public String toString() { return "Thread[" + name + "," + priority + "]"; }
}

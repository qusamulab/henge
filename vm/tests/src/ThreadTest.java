import android.os.Handler;
import android.os.HandlerThread;
import android.os.Looper;
import android.os.Message;
import java.util.ArrayList;
import java.util.Iterator;
import java.util.concurrent.ConcurrentHashMap;
import java.util.concurrent.atomic.AtomicInteger;

/** java.lang.Thread, monitors, and loopers. */
public class ThreadTest {
    static int failures;
    static void check(String what, boolean ok) {
        System.out.println((ok ? "PASS  " : "FAIL  ") + what);
        if (!ok) failures++;
    }

    static int counter, unsafeMax, inside;
    static final Object lock = new Object();
    static synchronized void add() { for (int i = 0; i < 3; i++) counter++; }

    static class Slow {
        static int value;
        static { try { Thread.sleep(50); } catch (InterruptedException e) {} value = 7; }
    }
    static class Box { Object item; }

    static Thread start(Runnable r) { Thread t = new Thread(r); t.start(); return t; }

    static void spin(final boolean[] flag) { while (!flag[0]) {} }

    public static int run() throws Exception {
        final Thread main = Thread.currentThread();
        check("current thread", main.getName().equals("main") && main.isAlive() && Thread.currentThread() == main);

        // start() returns before the body has finished, and a busy thread does not starve the others
        final boolean[] flag = new boolean[1];
        Thread busy = start(new Runnable() { public void run() { spin(flag); } });
        check("start is asynchronous", busy.isAlive());
        flag[0] = true;
        busy.join();
        check("join", !busy.isAlive());
        try { busy.start(); check("restart", false); } catch (IllegalThreadStateException e) { check("restart is rejected", true); }

        Thread[] all = new Thread[8];
        for (int n = 0; n < all.length; n++) all[n] = start(new Runnable() { public void run() {
            for (int i = 0; i < 5000; i++) {
                add();
                synchronized (lock) {
                    synchronized (lock) { inside++; if (inside > unsafeMax) unsafeMax = inside; }
                    String garbage = "g" + i; // collections while other threads are stopped mid-method
                    inside -= garbage.length() > 0 ? 1 : 0;
                }
            }
        } });
        for (Thread t : all) t.join();
        check("synchronized", counter == 8 * 5000 * 3 && unsafeMax == 1 && inside == 0);

        // producer / consumer
        final Box box = new Box();
        final long[] sum = new long[1];
        Thread consumer = start(new Runnable() { public void run() {
            try {
                for (int i = 0; i < 2000; i++) synchronized (box) {
                    while (box.item == null) box.wait();
                    sum[0] += ((Integer) box.item).intValue();
                    box.item = null;
                    box.notifyAll();
                }
            } catch (InterruptedException e) {}
        } });
        for (int i = 0; i < 2000; i++) synchronized (box) {
            while (box.item != null) box.wait();
            box.item = Integer.valueOf(i);
            box.notifyAll();
        }
        consumer.join();
        check("wait / notify", sum[0] == 1999000);

        long before = System.nanoTime();
        synchronized (box) { box.wait(30); }
        long waited = (System.nanoTime() - before) / 1000000;
        check("wait timeout", waited >= 29 && waited < 2000);
        try { box.notify(); check("unowned notify", false); } catch (IllegalMonitorStateException e) { check("notify needs the monitor", true); }
        try { synchronized (box) { throw new RuntimeException(); } } catch (RuntimeException e) {}
        check("an exception releases the monitor", !Thread.holdsLock(box));

        final int[] interrupted = new int[2];
        Thread sleeper = start(new Runnable() { public void run() {
            try { Thread.sleep(60000); } catch (InterruptedException e) { interrupted[0] = Thread.currentThread().isInterrupted() ? 2 : 1; }
            try { synchronized (this) { wait(); } } catch (InterruptedException e) { interrupted[1] = 1; }
        } });
        while (interrupted[0] == 0) { sleeper.interrupt(); Thread.sleep(1); }
        while (interrupted[1] == 0) { sleeper.interrupt(); Thread.sleep(1); }
        sleeper.join();
        check("interrupt sleep and wait", interrupted[0] == 1);

        final int[] seen = new int[4];
        for (int n = 0; n < 4; n++) { final int k = n; all[n] = start(new Runnable() { public void run() { seen[k] = Slow.value; } }); }
        for (int n = 0; n < 4; n++) all[n].join();
        check("one thread initializes a class, the others wait", seen[0] + seen[1] + seen[2] + seen[3] == 28);

        final ThreadLocal<String> local = new ThreadLocal<String>() { protected String initialValue() { return "init"; } };
        local.set("main");
        final String[] other = new String[1];
        start(new Runnable() { public void run() { other[0] = local.get(); } }).join();
        check("ThreadLocal", local.get().equals("main") && other[0].equals("init"));

        final String[] caught = new String[1];
        Thread bad = new Thread(new Runnable() { public void run() { throw new IllegalStateException("boom"); } });
        bad.setUncaughtExceptionHandler(new Thread.UncaughtExceptionHandler() {
            public void uncaughtException(Thread t, Throwable e) { caught[0] = e.getMessage(); }
        });
        bad.start();
        bad.join();
        check("uncaught exception", "boom".equals(caught[0]));

        final ConcurrentHashMap<Integer, Integer> map = new ConcurrentHashMap<Integer, Integer>();
        final AtomicInteger hits = new AtomicInteger();
        for (int n = 0; n < 4; n++) { final int k = n; all[n] = start(new Runnable() { public void run() {
            for (int i = 0; i < 500; i++) { map.put(i * 4 + k, i); hits.incrementAndGet(); for (Integer v : map.values()) if (v > 3) break; }
        } }); }
        for (int n = 0; n < 4; n++) all[n].join();
        for (Iterator<Integer> it = map.keySet().iterator(); it.hasNext(); ) if (it.next() >= 1000) it.remove();
        check("concurrent collections", hits.get() == 2000 && map.size() == 1000);

        // loopers
        final ArrayList<String> log = new ArrayList<String>();
        HandlerThread worker = new HandlerThread("worker");
        worker.start();
        Handler h = new Handler(worker.getLooper()) {
            public void handleMessage(Message m) { synchronized (log) { log.add(Thread.currentThread().getName() + m.what); } }
        };
        h.sendEmptyMessageDelayed(3, 40);
        h.sendMessage(h.obtainMessage(1));
        h.sendEmptyMessage(9);
        h.post(new Runnable() { public void run() { synchronized (log) { log.add("run"); } } });
        h.sendEmptyMessageDelayed(8, 20);
        h.removeMessages(8);
        Thread.sleep(80);
        worker.quitSafely();
        worker.join();
        check("Handler on a HandlerThread", log.toString().equals("[worker1, worker9, run, worker3]") && !h.sendEmptyMessage(1));
        check("main looper", Looper.myLooper() == Looper.getMainLooper() && Looper.getMainLooper().getThread() == main);

        // left running: destroying the VM must end them in every state
        start(new Runnable() { public void run() { try { for (;;) spin(new boolean[1]); } catch (Throwable e) { for (;;) {} } } });
        start(new Runnable() { public void run() { synchronized (lock) { for (;;) try { lock.wait(); } catch (InterruptedException e) {} } } });
        start(new Runnable() { public void run() { for (;;) try { Thread.sleep(100000); } catch (InterruptedException e) {} } });
        final Object held = new Object();
        start(new Runnable() { public void run() { synchronized (held) { spin(new boolean[1]); } } });
        Thread.sleep(5);
        start(new Runnable() { public void run() { synchronized (held) { } } });
        Thread.sleep(5);
        return failures;
    }
}

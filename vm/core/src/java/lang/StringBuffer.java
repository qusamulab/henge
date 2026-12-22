package java.lang;

public final class StringBuffer implements CharSequence {
    private final StringBuilder sb;
    public StringBuffer() { sb = new StringBuilder(); }
    public StringBuffer(String s) { sb = new StringBuilder(s); }
    public synchronized StringBuffer append(String s) { sb.append(s); return this; }
    public synchronized StringBuffer append(Object o) { sb.append(o); return this; }
    public synchronized StringBuffer append(char c) { sb.append(c); return this; }
    public synchronized StringBuffer append(int i) { sb.append(i); return this; }
    public synchronized StringBuffer append(long l) { sb.append(l); return this; }
    public synchronized StringBuffer append(float f) { sb.append(f); return this; }
    public synchronized StringBuffer append(double d) { sb.append(d); return this; }
    public synchronized StringBuffer append(boolean b) { sb.append(b); return this; }
    public synchronized StringBuffer reverse() { sb.reverse(); return this; }
    public synchronized int length() { return sb.length(); }
    public synchronized char charAt(int i) { return sb.charAt(i); }
    public synchronized CharSequence subSequence(int s, int e) { return sb.substring(s, e); }
    public synchronized String toString() { return sb.toString(); }
}

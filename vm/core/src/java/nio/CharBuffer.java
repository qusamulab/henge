package java.nio;

public class CharBuffer extends Buffer {
    private CharBuffer(char[] a, int off, int len) { super(a, 0, 0, 1, a.length, false); limit(off + len); position(off); }
    CharBuffer(Buffer b, int from, int cap) { super(b, from, 1, cap); }

    public static CharBuffer allocate(int n) { return new CharBuffer(new char[n], 0, n); }
    public static CharBuffer wrap(char[] a) { return new CharBuffer(a, 0, a.length); }
    public static CharBuffer wrap(char[] a, int off, int len) { return new CharBuffer(a, off, len); }

    public CharBuffer slice() { return new CharBuffer(this, position << 1, remaining()); }
    public CharBuffer duplicate() { CharBuffer b = new CharBuffer(this, 0, capacity); b.limit(limit); b.position(position); return b; }
    public ByteOrder order() { return big ? ByteOrder.BIG_ENDIAN : ByteOrder.LITTLE_ENDIAN; }
    public boolean hasArray() { return hb instanceof char[]; }
    public char[] array() { if (!hasArray()) throw new UnsupportedOperationException(); return (char[]) hb; }

    public char get() { return (char) load(take(1), 2); }
    public char get(int i) { return (char) load(at(i, 1), 2); }
    public CharBuffer put(char v) { store(room(1), 2, v); return this; }
    public CharBuffer put(int i, char v) { store(at(i, 1), 2, v); return this; }
    public CharBuffer get(char[] a) { return get(a, 0, a.length); }
    public CharBuffer get(char[] a, int off, int len) { ByteBuffer.range(a.length, off, len); read(take(len), a, off, len); return this; }
    public CharBuffer put(char[] a) { return put(a, 0, a.length); }
    public CharBuffer put(char[] a, int off, int len) { ByteBuffer.range(a.length, off, len); write(room(len), a, off, len); return this; }
    public CharBuffer put(CharBuffer src) { super.put(src); return this; }
}

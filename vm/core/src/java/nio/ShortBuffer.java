package java.nio;

public class ShortBuffer extends Buffer {
    private ShortBuffer(short[] a, int off, int len) { super(a, 0, 0, 1, a.length, false); limit(off + len); position(off); }
    ShortBuffer(Buffer b, int from, int cap) { super(b, from, 1, cap); }

    public static ShortBuffer allocate(int n) { return new ShortBuffer(new short[n], 0, n); }
    public static ShortBuffer wrap(short[] a) { return new ShortBuffer(a, 0, a.length); }
    public static ShortBuffer wrap(short[] a, int off, int len) { return new ShortBuffer(a, off, len); }

    public ShortBuffer slice() { return new ShortBuffer(this, position << 1, remaining()); }
    public ShortBuffer duplicate() { ShortBuffer b = new ShortBuffer(this, 0, capacity); b.limit(limit); b.position(position); return b; }
    public ByteOrder order() { return big ? ByteOrder.BIG_ENDIAN : ByteOrder.LITTLE_ENDIAN; }
    public boolean hasArray() { return hb instanceof short[]; }
    public short[] array() { if (!hasArray()) throw new UnsupportedOperationException(); return (short[]) hb; }

    public short get() { return (short) load(take(1), 2); }
    public short get(int i) { return (short) load(at(i, 1), 2); }
    public ShortBuffer put(short v) { store(room(1), 2, v); return this; }
    public ShortBuffer put(int i, short v) { store(at(i, 1), 2, v); return this; }
    public ShortBuffer get(short[] a) { return get(a, 0, a.length); }
    public ShortBuffer get(short[] a, int off, int len) { ByteBuffer.range(a.length, off, len); read(take(len), a, off, len); return this; }
    public ShortBuffer put(short[] a) { return put(a, 0, a.length); }
    public ShortBuffer put(short[] a, int off, int len) { ByteBuffer.range(a.length, off, len); write(room(len), a, off, len); return this; }
    public ShortBuffer put(ShortBuffer src) { super.put(src); return this; }
}

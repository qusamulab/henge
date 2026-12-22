package java.nio;

public class IntBuffer extends Buffer {
    private IntBuffer(int[] a, int off, int len) { super(a, 0, 0, 2, a.length, false); limit(off + len); position(off); }
    IntBuffer(Buffer b, int from, int cap) { super(b, from, 2, cap); }

    public static IntBuffer allocate(int n) { return new IntBuffer(new int[n], 0, n); }
    public static IntBuffer wrap(int[] a) { return new IntBuffer(a, 0, a.length); }
    public static IntBuffer wrap(int[] a, int off, int len) { return new IntBuffer(a, off, len); }

    public IntBuffer slice() { return new IntBuffer(this, position << 2, remaining()); }
    public IntBuffer duplicate() { IntBuffer b = new IntBuffer(this, 0, capacity); b.limit(limit); b.position(position); return b; }
    public ByteOrder order() { return big ? ByteOrder.BIG_ENDIAN : ByteOrder.LITTLE_ENDIAN; }
    public boolean hasArray() { return hb instanceof int[]; }
    public int[] array() { if (!hasArray()) throw new UnsupportedOperationException(); return (int[]) hb; }

    public int get() { return (int) load(take(1), 4); }
    public int get(int i) { return (int) load(at(i, 1), 4); }
    public IntBuffer put(int v) { store(room(1), 4, v); return this; }
    public IntBuffer put(int i, int v) { store(at(i, 1), 4, v); return this; }
    public IntBuffer get(int[] a) { return get(a, 0, a.length); }
    public IntBuffer get(int[] a, int off, int len) { ByteBuffer.range(a.length, off, len); read(take(len), a, off, len); return this; }
    public IntBuffer put(int[] a) { return put(a, 0, a.length); }
    public IntBuffer put(int[] a, int off, int len) { ByteBuffer.range(a.length, off, len); write(room(len), a, off, len); return this; }
    public IntBuffer put(IntBuffer src) { super.put(src); return this; }
}

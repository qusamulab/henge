package java.nio;

public class FloatBuffer extends Buffer {
    private FloatBuffer(float[] a, int off, int len) { super(a, 0, 0, 2, a.length, false); limit(off + len); position(off); }
    FloatBuffer(Buffer b, int from, int cap) { super(b, from, 2, cap); }

    public static FloatBuffer allocate(int n) { return new FloatBuffer(new float[n], 0, n); }
    public static FloatBuffer wrap(float[] a) { return new FloatBuffer(a, 0, a.length); }
    public static FloatBuffer wrap(float[] a, int off, int len) { return new FloatBuffer(a, off, len); }

    public FloatBuffer slice() { return new FloatBuffer(this, position << 2, remaining()); }
    public FloatBuffer duplicate() { FloatBuffer b = new FloatBuffer(this, 0, capacity); b.limit(limit); b.position(position); return b; }
    public ByteOrder order() { return big ? ByteOrder.BIG_ENDIAN : ByteOrder.LITTLE_ENDIAN; }
    public boolean hasArray() { return hb instanceof float[]; }
    public float[] array() { if (!hasArray()) throw new UnsupportedOperationException(); return (float[]) hb; }

    public float get() { return Float.intBitsToFloat((int) load(take(1), 4)); }
    public float get(int i) { return Float.intBitsToFloat((int) load(at(i, 1), 4)); }
    public FloatBuffer put(float v) { store(room(1), 4, Float.floatToRawIntBits(v)); return this; }
    public FloatBuffer put(int i, float v) { store(at(i, 1), 4, Float.floatToRawIntBits(v)); return this; }
    public FloatBuffer get(float[] a) { return get(a, 0, a.length); }
    public FloatBuffer get(float[] a, int off, int len) { ByteBuffer.range(a.length, off, len); read(take(len), a, off, len); return this; }
    public FloatBuffer put(float[] a) { return put(a, 0, a.length); }
    public FloatBuffer put(float[] a, int off, int len) { ByteBuffer.range(a.length, off, len); write(room(len), a, off, len); return this; }
    public FloatBuffer put(FloatBuffer src) { super.put(src); return this; }
}

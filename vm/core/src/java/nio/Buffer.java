package java.nio;

/** A view of memory: the primitive array hb, or (hb == null) raw memory at address, starting byteOffset
 * bytes in. elemShift is log2 of the element size. Native code reads these fields by name. */
public abstract class Buffer {
    final Object hb;
    final long address;
    final int byteOffset;
    final int elemShift;
    final boolean direct;
    boolean big;
    int position, limit, capacity;
    private int mark = -1;

    Buffer(Object hb, long address, int byteOffset, int elemShift, int capacity, boolean direct) {
        this.hb = hb;
        this.address = address;
        this.byteOffset = byteOffset;
        this.elemShift = elemShift;
        this.capacity = capacity;
        this.limit = capacity;
        this.direct = direct;
    }
    /** A view of another buffer's memory from byte offset `from` of its start. */
    Buffer(Buffer b, int from, int elemShift, int capacity) {
        this(b.hb, b.address, b.byteOffset + from, elemShift, capacity, b.direct);
        big = b.big;
    }

    public final int capacity() { return capacity; }
    public final int position() { return position; }
    public final int limit() { return limit; }
    public Buffer position(int p) {
        if (p < 0 || p > limit) throw new IllegalArgumentException("position " + p);
        position = p;
        if (mark > p) mark = -1;
        return this;
    }
    public Buffer limit(int l) {
        if (l < 0 || l > capacity) throw new IllegalArgumentException("limit " + l);
        limit = l;
        if (position > l) position = l;
        if (mark > l) mark = -1;
        return this;
    }
    public Buffer mark() { mark = position; return this; }
    public Buffer reset() { if (mark < 0) throw new IllegalStateException("no mark"); position = mark; return this; }
    public Buffer clear() { position = 0; limit = capacity; mark = -1; return this; }
    public Buffer flip() { limit = position; position = 0; mark = -1; return this; }
    public Buffer rewind() { position = 0; mark = -1; return this; }
    public final int remaining() { return limit - position; }
    public final boolean hasRemaining() { return position < limit; }
    public boolean isDirect() { return direct; }
    public boolean isReadOnly() { return false; }
    public abstract boolean hasArray();
    public abstract Object array();
    public int arrayOffset() { array(); return byteOffset >> elemShift; }

    /** Byte offset of element i, which must leave room for n elements below the limit. */
    final int at(int i, int n) {
        if (i < 0 || n > limit - i) throw new IndexOutOfBoundsException("index " + i);
        return i << elemShift;
    }
    /** Advances by n elements and returns the byte offset they start at. */
    final int take(int n) { if (n > limit - position) throw new BufferUnderflowException(); return advance(n); }
    final int room(int n) { if (n > limit - position) throw new BufferOverflowException(); return advance(n); }
    private int advance(int n) { int at = position << elemShift; position += n; return at; }

    /** Offsets are in bytes from the buffer's start and were checked by the caller. */
    final native long load(int at, int size);
    final native void store(int at, int size, long value);
    /** Moves n elements between this buffer at byte offset `at` and array[from...], in this buffer's byte order. */
    final native void read(int at, Object array, int from, int n);
    final native void write(int at, Object array, int from, int n);
    /** Copies src's remaining elements (same type and byte order) to byte offset `at`. */
    final native void move(int at, Buffer src);
    final void put(Buffer src) {
        if (src == this) throw new IllegalArgumentException();
        int n = src.remaining();
        int at = room(n);
        if (src.big == big || elemShift == 0) move(at, src);
        else for (int i = 0, size = 1 << elemShift; i < n; i++) store(at + (i << elemShift), size, src.load((src.position + i) << elemShift, size));
        src.position += n;
    }
}

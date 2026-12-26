package java.nio.charset;

/** The charsets every Java platform must have. String(byte[], Charset) decodes in the VM (string_init_bytes_charset). */
public final class Charset implements Comparable<Charset> {
    static final int KIND_UTF_8 = 0, KIND_ASCII = 1, KIND_LATIN_1 = 2, KIND_UTF_16 = 3, KIND_UTF_16BE = 4, KIND_UTF_16LE = 5;
    static final Charset UTF_8 = new Charset("UTF-8", KIND_UTF_8), US_ASCII = new Charset("US-ASCII", KIND_ASCII),
        ISO_8859_1 = new Charset("ISO-8859-1", KIND_LATIN_1), UTF_16 = new Charset("UTF-16", KIND_UTF_16),
        UTF_16BE = new Charset("UTF-16BE", KIND_UTF_16BE), UTF_16LE = new Charset("UTF-16LE", KIND_UTF_16LE);
    private static final Charset[] ALL = {UTF_8, US_ASCII, ISO_8859_1, UTF_16, UTF_16BE, UTF_16LE};
    private final String name;
    private final int kind; // read by the VM

    private Charset(String name, int kind) { this.name = name; this.kind = kind; }
    private static Charset find(String name) {
        for (Charset c : ALL) if (c.name.equalsIgnoreCase(name)) return c;
        return name.equalsIgnoreCase("UTF8") ? UTF_8 : name.equalsIgnoreCase("ASCII") ? US_ASCII
            : name.equalsIgnoreCase("ISO8859_1") || name.equalsIgnoreCase("latin1") ? ISO_8859_1 : null;
    }

    public static Charset defaultCharset() { return UTF_8; }
    public static boolean isSupported(String name) { return find(name) != null; }
    public static Charset forName(String name) {
        Charset c = find(name);
        if (c == null) throw new UnsupportedCharsetException(name);
        return c;
    }
    public String name() { return name; }
    public String displayName() { return name; }
    public int compareTo(Charset other) { return name.compareToIgnoreCase(other.name); }
    public String toString() { return name; }

    /** For String.getBytes(Charset), which is in another package: not part of the Java API. */
    public static byte[] encode$henge(Charset charset, String s) {
        int kind = charset.kind, n = s.length();
        if (kind == KIND_UTF_8) return s.getBytes();
        if (kind == KIND_ASCII || kind == KIND_LATIN_1) return encodeSingle(s, n, kind == KIND_ASCII ? 0x7f : 0xff);
        int at = kind == KIND_UTF_16 && n > 0 ? 2 : 0; // UTF-16 is big-endian after a byte order mark
        byte[] out = new byte[at + n * 2];
        if (at > 0) { out[0] = (byte) 0xfe; out[1] = (byte) 0xff; }
        for (int i = 0; i < n; i++, at += 2) {
            char c = s.charAt(i);
            out[at] = (byte) (kind == KIND_UTF_16LE ? c : c >> 8);
            out[at + 1] = (byte) (kind == KIND_UTF_16LE ? c >> 8 : c);
        }
        return out;
    }

    /** One byte per character; anything above max, and a surrogate pair as a whole, becomes '?'. */
    private static byte[] encodeSingle(String s, int n, int max) {
        byte[] out = new byte[n];
        int count = 0;
        for (int i = 0; i < n; i++) {
            char c = s.charAt(i);
            out[count++] = (byte) (c <= max ? c : '?');
            if (c >= 0xd800 && c < 0xdc00 && i + 1 < n && s.charAt(i + 1) >= 0xdc00 && s.charAt(i + 1) < 0xe000) i++;
        }
        if (count == n) return out;
        byte[] exact = new byte[count];
        System.arraycopy(out, 0, exact, 0, count);
        return exact;
    }
}

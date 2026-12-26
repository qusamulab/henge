package android.opengl;

public abstract class EGLObjectHandle {
    private final long handle;

    protected EGLObjectHandle(long handle) { this.handle = handle; }
    public long getNativeHandle() { return handle; }
    public int hashCode() { return (int) (handle ^ handle >>> 32); }
}

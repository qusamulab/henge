package com.google.android.gles_jni;

import javax.microedition.khronos.egl.EGLContext;
import javax.microedition.khronos.opengles.GL;

public class EGLContextImpl extends EGLContext {
    private static final GLImpl GL_TOKEN = new GLImpl();
    final long handle;

    public EGLContextImpl(long handle) { this.handle = handle; }
    public GL getGL() { return GL_TOKEN; }
    public boolean equals(Object o) { return o instanceof EGLContextImpl && ((EGLContextImpl) o).handle == handle; }
    public int hashCode() { return (int) (handle ^ handle >>> 32); }
}

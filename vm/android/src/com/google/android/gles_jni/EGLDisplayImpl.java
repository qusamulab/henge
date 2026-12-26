package com.google.android.gles_jni;

import javax.microedition.khronos.egl.EGLDisplay;

public class EGLDisplayImpl extends EGLDisplay {
    final long handle;

    public EGLDisplayImpl(long handle) { this.handle = handle; }
    public boolean equals(Object o) { return o instanceof EGLDisplayImpl && ((EGLDisplayImpl) o).handle == handle; }
    public int hashCode() { return (int) (handle ^ handle >>> 32); }
}

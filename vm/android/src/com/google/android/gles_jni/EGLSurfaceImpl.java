package com.google.android.gles_jni;

import javax.microedition.khronos.egl.EGLSurface;

public class EGLSurfaceImpl extends EGLSurface {
    final long handle;

    public EGLSurfaceImpl(long handle) { this.handle = handle; }
    public boolean equals(Object o) { return o instanceof EGLSurfaceImpl && ((EGLSurfaceImpl) o).handle == handle; }
    public int hashCode() { return (int) (handle ^ handle >>> 32); }
}

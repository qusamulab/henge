package com.google.android.gles_jni;

import javax.microedition.khronos.egl.EGLConfig;

public class EGLConfigImpl extends EGLConfig {
    final long handle;

    public EGLConfigImpl(long handle) { this.handle = handle; }
    public boolean equals(Object o) { return o instanceof EGLConfigImpl && ((EGLConfigImpl) o).handle == handle; }
    public int hashCode() { return (int) (handle ^ handle >>> 32); }
}

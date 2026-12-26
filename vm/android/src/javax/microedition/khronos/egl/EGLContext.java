package javax.microedition.khronos.egl;

import com.google.android.gles_jni.EGLImpl;
import javax.microedition.khronos.opengles.GL;

public abstract class EGLContext {
    private static final EGL INSTANCE = new EGLImpl();

    public static EGL getEGL() { return INSTANCE; }
    public abstract GL getGL();
}

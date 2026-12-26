package javax.microedition.khronos.opengles;

/** Only a token for renderers' parameters: iOS offers GLES 2 and 3, not the fixed-function pipeline. */
public interface GL10 extends GL {
    int GL_COLOR_BUFFER_BIT = 0x4000;
    int GL_DEPTH_BUFFER_BIT = 0x100;
}

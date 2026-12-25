/* android.media.AudioTrack, on the runtime's AAudio (AudioUnit on iOS; absent in the macOS tests). */
#include "natives.h"
#include "../../runtime/shim.h"

#define FRAMES_TIMEOUT_NS 1000000000LL

typedef int (*stream_fn)(void *stream);
typedef void (*builder_set_fn)(void *builder, int value);

/* The AAudioStream a Java long holds. */
static void *stream_of(const uint32_t *a) { return (void *)(uintptr_t)vm_wide(a); }

NATIVE(audio_create)
{
    UNUSED;
    int (*create)(void **) = henge_shim_lookup("AAudio_createStreamBuilder");
    int (*open)(void *, void **) = henge_shim_lookup("AAudioStreamBuilder_openStream");
    if (!create || !open) return 0;
    void *builder = NULL, *stream = NULL;
    if (create(&builder) != 0) return 0;
    ((builder_set_fn)henge_shim_lookup("AAudioStreamBuilder_setSampleRate"))(builder, (int)a[0]);
    ((builder_set_fn)henge_shim_lookup("AAudioStreamBuilder_setChannelCount"))(builder, (int)a[1]);
    ((builder_set_fn)henge_shim_lookup("AAudioStreamBuilder_setFormat"))(builder, (int)a[2]);
    int rc = open(builder, &stream);
    ((stream_fn)henge_shim_lookup("AAudioStreamBuilder_delete"))(builder);
    return rc == 0 ? (uint64_t)(uintptr_t)stream : 0;
}

static uint64_t stream_call(const char *name, const uint32_t *a)
{
    stream_fn f = (stream_fn)henge_shim_lookup(name);
    if (f) f(stream_of(a));
    return 0;
}

NATIVE(audio_start) { (void)t; return stream_call("AAudioStream_requestStart", a); }
NATIVE(audio_stop) { (void)t; return stream_call("AAudioStream_requestStop", a); }
NATIVE(audio_close) { (void)t; return stream_call("AAudioStream_close", a); }

/* (stream, array, offset, count): returns the elements written. */
static uint64_t audio_write(Thread *t, uint32_t *a, size_t element_size)
{
    int (*write)(void *, const void *, int, long long) = henge_shim_lookup("AAudioStream_write");
    Object *array = obj(t, a[2]);
    if (!write || !array) return 0;
    /* the frame count depends on the channel count, which the stream knows */
    stream_fn channel_count = (stream_fn)henge_shim_lookup("AAudioStream_getChannelCount");
    int channels = channel_count ? channel_count(stream_of(a)) : 1;
    int frames = (int)a[4] / (channels ? channels : 1);
    const uint8_t *data = array->u.bytes + (size_t)(int)a[3] * element_size;
    unsigned depth = vm_suspend(t); /* blocks until there is room; the array is rooted and never moves */
    int done = write(stream_of(a), data, frames, FRAMES_TIMEOUT_NS);
    vm_resume(t, depth);
    return (uint32_t)(done * channels);
}

NATIVE(audio_write_shorts) { return audio_write(t, a, 2); }
NATIVE(audio_write_floats) { return audio_write(t, a, 4); }
NATIVE(audio_write_bytes) { return audio_write(t, a, 1); }

void vm_register_audio_natives(VM *vm)
{
#define AU(name, proto, fn) R("Landroid/media/AudioTrack;", name, proto, fn)
    AU("nCreate", "(III)J", audio_create); AU("nStart", "(J)V", audio_start); AU("nStop", "(J)V", audio_stop);
    AU("nClose", "(J)V", audio_close);
    AU("nWriteShorts", "(J[SII)I", audio_write_shorts); AU("nWriteFloats", "(J[FII)I", audio_write_floats);
    AU("nWriteBytes", "(J[BII)I", audio_write_bytes);
}

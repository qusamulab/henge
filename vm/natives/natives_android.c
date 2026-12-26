/* android.util.Log, AssetManager and ViewRoot, and the registration of all android.* natives (vm/android/src). */
#include "natives.h"

#include <stdio.h>
#include <stdlib.h>

void (*vm_android_log)(int prio, const char *tag, const char *msg);
void (*vm_asset_reader)(const char *name, uint8_t **data, size_t *size);

/* ---- logging ---- */

NATIVE(log_write)
{
    char *tag = a[1] ? vm_string_utf8(t->vm, a[1]) : strdup("");
    char *msg = a[2] ? vm_string_utf8(t->vm, a[2]) : strdup("null");
    if (vm_android_log) vm_android_log((int)a[0], tag, msg);
    else fprintf(stderr, "[%s] %s\n", tag, msg);
    free(tag);
    free(msg);
    return 0;
}

/* ---- assets ---- */

NATIVE(asset_read)
{
    if (!a[0] || !vm_asset_reader) return 0;
    char *name = vm_string_utf8(t->vm, a[0]);
    uint8_t *data = NULL;
    size_t size = 0;
    vm_asset_reader(name, &data, &size);
    free(name);
    if (!data) return 0;
    Ref r = vm_new_array(t, vm_array_class(t->vm, "[B"), (uint32_t)size);
    if (!t->exception) memcpy(obj(t, r)->u.bytes, data, size);
    free(data);
    return t->exception ? 0 : r;
}

/* ---- the window ---- */

const struct vm_window *vm_window;

NATIVE(window_place_surface)
{
    const struct vm_window *w = vm_window;
    if (!w) return 0;
    unsigned depth = vm_suspend(t); /* may wait for the main thread */
    w->place_surface((int)a[0], (int)a[1], (int)a[2], (int)a[3]);
    vm_resume(t, depth);
    return 0;
}

/* (plane, pixels, width, height) */
NATIVE(window_show)
{
    const struct vm_window *w = vm_window;
    if (!w || !w->can_show()) return 0;
    Object *pixels = obj(t, a[1]);
    unsigned depth = vm_suspend(t); /* may wait for the display; the array is rooted and never moves */
    w->show((int)a[0], pixels ? (const uint32_t *)pixels->u.bytes : NULL, (int)a[2], (int)a[3]);
    vm_resume(t, depth);
    return 0;
}

NATIVE(window_can_show) { UNUSED; return vm_window && vm_window->can_show(); }

void vm_register_android_natives(VM *vm)
{
    R("Landroid/view/ViewRoot;", "placeSurface", "(IIII)V", window_place_surface);
    R("Landroid/view/ViewRoot;", "show", "(I[III)V", window_show);
    R("Landroid/view/ViewRoot;", "canShow", "()Z", window_can_show);
    R("Landroid/util/Log;", "write", "(ILjava/lang/String;Ljava/lang/String;)V", log_write);
    R("Landroid/content/res/AssetManager;", "read", "(Ljava/lang/String;)[B", asset_read);
    vm_register_gles_natives(vm);
    vm_register_egl_natives(vm);
    vm_register_canvas_natives(vm);
    vm_register_audio_natives(vm);
}

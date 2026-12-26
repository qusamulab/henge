/* Shared contract between henge-convert and the runtime. See docs/m1-elf-to-macho.md. */
#ifndef HENGE_H
#define HENGE_H

#include <stddef.h>
#include <stdint.h>

/* Every ELF vaddr V lives at Mach-O vmaddr V + H, where H is the address of the __TEXT,__elf
 * section. H is HENGE_SHIFT unless the image has a patch island, which grows the header area
 * to a larger multiple of HENGE_PAGE. */
#define HENGE_SHIFT 0x4000u
#define HENGE_PAGE 0x4000u

/* ---- patch island (converter -> runtime contract, docs/m2-patching.md) ----
 * Images whose code was patched carry a __TEXT,__henge section that starts with this header,
 * followed by the trampolines. The slots live in __DATA after the ELF image and are filled
 * by henge_link before any patched code runs. */
#define HENGE_ISLAND_MAGIC 0x45474e48u /* "HNGE" */
#define HENGE_ISLAND_VERSION 2u

enum henge_slot {
    HENGE_SLOT_SVC = 0,    /* address of the runtime's Linux syscall entry */
    HENGE_SLOT_TP_KEY = 1, /* byte offset of the thread-pointer key in Darwin's TSD array */
    HENGE_SLOT_TP_SLOW = 2, /* address of the runtime's thread-pointer allocator */
    HENGE_SLOT_MISSING = 3, /* reports an unsupported function and aborts */
    HENGE_NSLOTS = 4,
};

struct henge_island_hdr {
    uint32_t magic;
    uint32_t version;
    uint64_t slots_vmaddr; /* Mach-O vmaddr (relative to the header) of HENGE_NSLOTS words */
    uint32_t svc_sites;
    uint32_t tpidr_sites;
    uint32_t nstubs;
    uint32_t stubs_offset; /* from this header, to henge_function_stub[nstubs] */
};

struct henge_function_stub { uint64_t name_vmaddr, entry_vmaddr; };

/* ---- converter (convert/) ---- */

enum henge_platform {
    HENGE_PLATFORM_IOS = 2,   /* PLATFORM_IOS */
    HENGE_PLATFORM_MACOS = 1, /* PLATFORM_MACOS; used by tests on Apple Silicon Macs */
    HENGE_PLATFORM_IOSSIM = 7, /* PLATFORM_IOSSIMULATOR; arm64 iOS Simulator on Apple Silicon */
};

struct henge_convert_opts {
    enum henge_platform platform;
    const char *install_name; /* LC_ID_DYLIB, e.g. "@rpath/<package>/libadd.dylib" */
    int link_libsystem;       /* nonzero: add LC_LOAD_DYLIB /usr/lib/libSystem.B.dylib (V5 fallback) */
};

struct henge_symbol {
    char *name;
    int weak;
    unsigned type; /* ELF STT_*; function stubs are permitted only for STT_FUNC */
};

struct henge_convert_result {
    uint8_t *macho; /* free with henge_convert_result_free */
    size_t macho_size;
    char *manifest_json;
    unsigned svc_count;   /* svc #0, each rewritten to call the runtime */
    unsigned tpidr_count; /* mrs xN, tpidr_el0, each rewritten to load henge's thread pointer */
    unsigned x18_count;   /* instructions using x18 (Darwin's platform register); warning only */
    int shadow_call_stack; /* the x18 uses look like Shadow Call Stack prologues */
    int has_tls;          /* PT_TLS present */
    struct henge_symbol *imports; /* undefined dynamic symbols */
    size_t nimports;
    struct henge_symbol *exports; /* defined global/weak dynamic symbols */
    size_t nexports;
    int macho_mapped; /* private ownership flag; use henge_convert_result_free */
};

/* Returns 0 on success. On failure, writes a message to err and returns -1. */
int henge_convert(const uint8_t *elf, size_t elf_size, const struct henge_convert_opts *opts,
                  struct henge_convert_result *out, char *err, size_t errlen);
void henge_convert_result_free(struct henge_convert_result *res);
/* File-backed equivalents. Outputs replace their destination atomically on success; on failure,
 * existing files are preserved. convert_file returns metadata, with macho == NULL. */
int henge_convert_file(const char *input, const char *output, const struct henge_convert_opts *opts,
                       struct henge_convert_result *result, char *err, size_t errlen);

/* Ad-hoc signs a thin arm64 Mach-O (like `codesign -s -`), replacing any existing
 * signature. identifier goes into the CodeDirectory. *out is malloc'd; caller frees.
 * Returns 0 on success, -1 with a message in err on failure. */
int henge_sign_adhoc(const uint8_t *macho, size_t size, const char *identifier, uint8_t **out,
                     size_t *out_size, char *err, size_t errlen);

/* Signing with a developer identity (what `codesign -s <identity>` does for a dylib). The private key
 * stays behind the sign callback, so this core does not depend on Security.framework. */
struct henge_signer {
    const uint8_t *cert; /* the signer's X.509 certificate, DER; its issuer must be Apple's WWDR CA (G3) */
    size_t cert_len;
    size_t signature_len; /* RSA modulus size in bytes (256 for 2048-bit keys) */
    /* RSASSA-PKCS1-v1_5 with SHA-256 over data; writes exactly signature_len bytes to sig.
     * Returns 0, or -1 with a message in err. */
    int (*sign)(void *user, const uint8_t *data, size_t len, uint8_t *sig, char *err, size_t errlen);
    void *user;
};

/* Like henge_sign_adhoc, but signs with the identity: CodeDirectory with the certificate's team ID
 * and a CMS signature with Apple's attributes. */
int henge_sign_identity(const uint8_t *macho, size_t size, const char *identifier,
                        const struct henge_signer *signer, uint8_t **out, size_t *out_size, char *err,
                        size_t errlen);

/* Signer backed by Security.framework (macOS and iOS). Free with henge_signer_free. */
struct henge_signer *henge_signer_from_pkcs12(const uint8_t *p12, size_t len, const char *password, char *err,
                                              size_t errlen);
/* macOS: the keychain identity whose certificate common name contains `name`. */
struct henge_signer *henge_signer_from_keychain(const char *name, char *err, size_t errlen);
void henge_signer_free(struct henge_signer *signer);
int henge_sign_file(const char *input, const char *output, const char *identifier,
                    const struct henge_signer *signer, char *err, size_t errlen);

/* ---- runtime (runtime/) ---- */

typedef struct henge_image henge_image;

/* Call after dlopen(path). Finds the image in dyld's list, loads DT_NEEDED dependencies
 * (henge_set_library_path), applies relocations, and runs DT_INIT / DT_INIT_ARRAY.
 * Returns NULL on failure (see err). */
henge_image *henge_link(const char *path, char *err, size_t errlen);

/* Colon-separated directories searched for converted dependencies: DT_NEEDED or dlopen of
 * "libfoo.so" loads "<dir>/libfoo.dylib". */
void henge_set_library_path(const char *dirs);
/* Optional host conversion/signing hook for a file whose magic is ELF. The hook writes a
 * persistent signed Mach-O path to output (capacity bytes), returning 0 or -1 with err.
 * Called under the recursive linker lock. Callback and user must live until process exit. */
typedef int (*henge_elf_prepare)(const char *input, char *output, size_t capacity, void *user,
                                char *err, size_t errlen);
void henge_set_elf_prepare(henge_elf_prepare prepare, void *user);

/* dlopen + henge_link by path or by Android library name ("libfoo.so", searched along the
 * library path). Already linked images are returned as-is. */
henge_image *henge_load(const char *name, char *err, size_t errlen);

/* Looks up an exported symbol via DT_GNU_HASH (or DT_HASH). */
void *henge_dlsym(henge_image *image, const char *name);

/* ---- NativeActivity host (runtime/android/activity.c) ---- */

typedef struct henge_activity henge_activity;

struct henge_activity_opts {
    const char *data_path; /* internal, external and OBB data path */
    const char *apk_path;  /* the APK served by AAssetManager (assets/), or NULL for none */
    void *layer;           /* platform surface for the window (a CAEAGLLayer on iOS); NULL = placeholder */
    int width, height;     /* window size in pixels */
};

/* Runs an Android NativeActivity library (one exporting ANativeActivity_onCreate, e.g. built with
 * native_app_glue): creates a stand-in ANativeActivity (stub JNI, assets from the APK), calls onCreate,
 * then onStart / onResume, hands it the window and an input queue, and gives it focus.
 * native_app_glue's onCreate returns once the app thread (android_main) is running.
 * Returns NULL on failure (see err). */
henge_activity *henge_activity_start(henge_image *lib, const struct henge_activity_opts *opts, char *err,
                                     size_t errlen);

/* The surface changed size (rotation, layout). */
void henge_activity_resize(henge_activity *activity, int width, int height);

enum henge_touch_phase { HENGE_TOUCH_BEGAN, HENGE_TOUCH_MOVED, HENGE_TOUCH_ENDED, HENGE_TOUCH_CANCELLED };

/* Delivers one touch (id identifies the finger; x, y in window pixels) as Android motion events. */
void henge_activity_touch(henge_activity *activity, enum henge_touch_phase phase, int id, float x, float y);

/* The Android key code (KEYCODE_*) for a USB HID keyboard usage, or 0. */
int henge_key_code(unsigned hid_usage);
#define HENGE_KEY_BACK 4

/* Delivers a key going down or up; modifier keys also set the meta state of the keys after them. */
void henge_activity_key(henge_activity *activity, int key_code, int down);

/* ---- game controllers (runtime/android/gamepad.c) ----
 * The platform keeps the registry of connected controllers up to date, whether a guest runs or not, and
 * delivers their input to the guest. Android sees controller `pad` as input device pad + 1. */
#define HENGE_PADS 4
#define HENGE_PAD_NAME 64

/* Sticks and hat from -1 (left, up) to 1; triggers from 0 to 1. */
enum henge_pad_axis {
    HENGE_PAD_LX, HENGE_PAD_LY, HENGE_PAD_RX, HENGE_PAD_RY, HENGE_PAD_LT, HENGE_PAD_RT, HENGE_PAD_HAT_X, HENGE_PAD_HAT_Y,
    HENGE_PAD_AXES
};

void henge_pad_connect(int pad, const char *name); /* name NULL: disconnected */
int henge_pad_name(int pad, char name[HENGE_PAD_NAME]); /* nonzero if connected */

/* A button (KEYCODE_BUTTON_*), and the values of all axes after one of them changed. Those the app leaves
 * unhandled act as on Android: B is Back, A is the D-pad's center, and the hat and left stick are arrow keys. */
void henge_activity_pad_button(henge_activity *activity, int pad, int key_code, int down);
void henge_activity_pad_axes(henge_activity *activity, int pad, const float axes[HENGE_PAD_AXES]);

/* Nonzero once the app called ANativeActivity_finish or left the Back key unhandled. The host should
 * then call henge_activity_stop. */
int henge_activity_finished(henge_activity *activity);

/* Registers extra shim entries (name -> implementation), e.g. the platform's EGL and AAudio. Call
 * before loading any library. The table must stay valid. */
struct henge_shim_entry {
    const char *name;
    void *addr;
};
void henge_shim_register(const struct henge_shim_entry *entries, size_t count);

/* Receives every __android_log_print / __android_log_write line from Android code (prio is an
 * ANDROID_LOG_* value). Called on the logging thread. Pass NULL to remove. */
void henge_set_log_sink(void (*sink)(int prio, const char *tag, const char *msg, void *user), void *user);
void henge_log_message(int priority, const char *tag, const char *message);

/* Drives the activity down (focus lost, window / queue destroyed, onPause, onStop, onDestroy) and
 * frees it. native_app_glue's onDestroy waits for android_main to return. */
void henge_activity_stop(henge_activity *activity);

/* Nonzero if the bionic shim implements `name` (for compatibility reports). */
int henge_shim_provides(const char *name);
int henge_is_system_library(const char *name);
/* henge-vm binds its live JavaVM / current thread's JNIEnv; NULL restores NativeActivity stubs. */
void henge_jni_bind(void *java_vm, void *env);

/* Claim this process for one guest, immediately before its first load. The claim is permanent,
 * including after a failed load (dependencies/initializers may already have run). */
int henge_guest_begin(char *err, size_t errlen);
int henge_guest_started(void);
/* Select a GLES implementation (EAGL by default, or e.g. ANGLE's resolver). Set before loading
 * any guest. Every returned entry point passes through the generated AAPCS64 boundary. */
void henge_gl_set_backend(void *(*resolve)(const char *name));

/* Read the previous crash before installing a new recorder. Returns 1 if read, 0 if absent,
 * -1 on malformed data/error. The record is consumed only after a successful read. */
int henge_crash_read(const char *path, char *report, size_t reportlen);
int henge_crash_install(const char *path, char *err, size_t errlen);

#endif

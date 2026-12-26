/* henge-vm: a small Dalvik bytecode interpreter, enough to run simple Kotlin / Java apps whose
 * java.* and android.* classes are provided by henge itself (vm/core). Not ART: no JIT, no AOT, no
 * full class library, one global lock (threads take turns, see threads.c).
 *
 * Object references are 32-bit handles into a table (dex registers are 32 bits wide). */
#ifndef HENGE_VM_H
#define HENGE_VM_H

#include <pthread.h>
#include <stdatomic.h>
#include <stddef.h>
#include <stdint.h>

#include "henge/vm_host.h"

typedef uint32_t Ref; /* 0 = null */

typedef struct Dex Dex;
typedef struct Class Class;
typedef struct Method Method;
typedef struct Field Field;
typedef struct Object Object;
typedef struct Thread Thread;
typedef struct VM VM;

/* ---- DEX file ---- */

struct Dex {
    const uint8_t *data;
    size_t size;
    uint32_t nstrings, ntypes, nprotos, nfields, nmethods, nclasses;
    const uint8_t *string_ids, *type_ids, *proto_ids, *field_ids, *method_ids, *class_defs;
    const char **strings; /* decoded lazily: MUTF-8 data pointers */
    Class **classes_by_type; /* per type_idx cache of resolved classes */
    Method **res_methods;    /* per method_idx: the declared method it names */
    const char **msigs;      /* per method_idx: interned signature */
    Field **res_fields;      /* per field_idx */
    Ref *res_strings;        /* per string_idx: interned java.lang.String, once created */
};

int dex_open(Dex *dex, const uint8_t *data, size_t size, char *err, size_t errlen);
void dex_close(Dex *dex); /* releases caches, never the borrowed input buffer */
const char *dex_string(Dex *dex, uint32_t idx); /* MUTF-8 */
const char *dex_type(Dex *dex, uint32_t type_idx);
uint32_t dex_uleb(const uint8_t **p);
int32_t dex_sleb(const uint8_t **p);

/* ---- classes ---- */

enum {
    ACC_PUBLIC = 0x1, ACC_PRIVATE = 0x2, ACC_PROTECTED = 0x4, ACC_STATIC = 0x8, ACC_FINAL = 0x10,
    ACC_SYNCHRONIZED = 0x20, ACC_NATIVE = 0x100, ACC_INTERFACE = 0x200, ACC_ABSTRACT = 0x400,
    ACC_CONSTRUCTOR = 0x10000,
};

struct Field {
    Class *cls;
    const char *name;
    char type;        /* descriptor first char: Z B S C I J F D L [ */
    const char *type_desc;
    uint32_t access;
    uint32_t offset;  /* in 32-bit words, within the instance or the statics block */
};

typedef uint64_t (*NativeFn)(Thread *t, uint32_t *args);

struct Method {
    Class *cls;
    const char *name;
    const char *sig;    /* interned "name(params)ret": identity comparable */
    const char *shorty;
    uint32_t access;
    uint16_t registers, ins, outs, tries;
    const uint16_t *insns;
    uint32_t insns_size; /* in 16-bit units */
    const uint8_t *tries_data;   /* try_items followed by encoded_catch_handler_list */
    NativeFn native;
    void *jni_native;   /* AAPCS64 function registered by JNI / Java_* lookup */
    Dex *dex;
    uint16_t arg_words;  /* receiver + parameter words */
};

/* In order: every state from CLASS_INITIALIZED on is final. */
enum class_state { CLASS_LOADED, CLASS_LINKED, CLASS_INITIALIZING, CLASS_INITIALIZED, CLASS_ERROR };

struct Class {
    VM *vm;
    const char *name;     /* descriptor, e.g. "Lfoo/Bar;" */
    Dex *dex;
    const uint8_t *class_def;
    Class *super;
    Class **interfaces;
    uint16_t ninterfaces;
    uint32_t access;
    enum class_state state;
    Thread *init_thread;  /* while CLASS_INITIALIZING */
    Field *fields;        /* instance fields declared here, then static ones */
    uint16_t nfields, ninstance;
    uint32_t inst_words;  /* instance size in words, including inherited */
    uint32_t *ref_offsets; /* word offsets of reference fields, including inherited */
    uint16_t nref;
    uint32_t *statics;    /* static storage */
    uint32_t static_words;
    Method *methods;      /* declared methods */
    uint16_t nmethods;
    Method **vtable;      /* all callable methods by signature (declared, inherited, defaults) */
    uint16_t nvtable;
    char array_kind;      /* for array classes: element descriptor first char; 0 otherwise */
    Class *component;     /* array element class (or NULL for primitives) */
    Ref class_obj;        /* java.lang.Class mirror */
    const uint8_t *static_values; /* encoded_array of initial static values, or NULL */
};

/* ---- objects ---- */

/* The monitor in each object header: the owning Thread's id (0 = free) and how often it was entered. */
#define OBJ_OWNER_BITS 14
#define OBJ_COUNT_BITS 13

enum { OBJ_INSTANCE = 0, OBJ_ARRAY = 1, OBJ_STRING = 2 };

struct Object {
    Class *cls;
    uint32_t kind : 4;
    uint32_t mark : 1;
    uint32_t lock_owner : OBJ_OWNER_BITS;
    uint32_t lock_count : OBJ_COUNT_BITS;
    uint32_t length;     /* arrays: element count; strings: UTF-16 code units */
    uint32_t hash;       /* strings: cached hash; others: identity hash once assigned */
    union {
        uint32_t words[1];  /* instance fields */
        uint8_t bytes[1];   /* array elements (size by array_kind) */
        uint16_t chars[1];  /* string data */
    } u;
};

/* ---- VM ---- */

#define VM_STACK_WORDS (1u << 20)

struct Thread {
    VM *vm;
    uint32_t *stack, *sp;
    uint32_t *stack_end;
    Ref exception;
    pthread_t pthread;
    Ref thread_obj;
    int depth;
    unsigned lock_depth;
    void *jni_env;
    int jni_detached; /* a retained host main thread may already have exited */
    uint32_t id;      /* owner id in object headers */
    int java;         /* created by java.lang.Thread.start */
    int interrupted;
    unsigned yield_ticks, monitors; /* monitors: how many it owns */
    pthread_mutex_t park_lock;
    pthread_cond_t park_cond;
    int permit;
    Thread *next;
};

struct class_index {
    struct class_entry *entries;
    size_t count, capacity;
};

#define VM_METHOD_CACHE_SIZE 8192
struct method_cache_entry {
    Class *cls;
    const char *sig;
    Method *method;
};

struct VM {
    Class *cls_object, *cls_string, *cls_class, *cls_throwable;
    pthread_mutex_t lock;     /* the global interpreter lock */
    Dex **dexes;
    size_t ndex;
    Object **table;           /* handle table */
    uint32_t table_size, table_cap, free_head;
    size_t live_bytes, gc_threshold;
    int gc_wanted;
    int stopping;             /* Java-created threads must end */
    atomic_int lock_waiters;  /* threads blocked on the lock */
    Ref stop_error;           /* what a stopped thread unwinds with */
    struct wait_node *waiters; /* threads entering or waiting on a monitor */
    unsigned class_waiters;
    Thread *finished;         /* ended Java threads to join */
    Thread *stop_waiter;
    Class **classes;          /* loaded classes */
    size_t nclasses, cap_classes;
    struct class_index class_index;
    Class *primitives[128];
    struct method_cache_entry method_cache[VM_METHOD_CACHE_SIZE];
    Thread *threads;
    Thread *main_thread;
    void *jni;
    Ref *pins; size_t npins, cap_pins, pin_hint; /* native roots; 0 = free, none below pin_hint */
    char **interned; size_t ninterned, cap_interned;
    Ref *string_pool; size_t nstring_pool, cap_string_pool; /* interned String objects (GC roots) */
    Ref *string_index; size_t cap_string_index;             /* open-addressed by vm_string_hash */
    const char *sig_to_string;                              /* interned "toString()Ljava/lang/String;" */
    struct peer *peers; size_t npeers, cap_peers;           /* vm_attach_peer */
    struct native_entry *natives;
    size_t nnatives, cap_natives;
    char errbuf[512];
};

/* ---- lifecycle ---- */

VM *vm_create(void); /* NULL if the process already has a live VM */
int vm_add_dex(VM *vm, const uint8_t *data, size_t size, char *err, size_t errlen); /* takes a borrowed buffer */
/* Frees pure-Java VMs. A VM that has loaded native libraries is retained until process exit:
 * native code can keep JavaVM pointers. Its caller-owned DEX buffers must remain alive too. */
void vm_destroy(VM *vm);

const uint8_t *vm_core_dex(size_t *size);    /* henge-core.dex, embedded */
const uint8_t *vm_android_dex(size_t *size); /* henge-android.dex, embedded */

/* ---- threads and the interpreter lock ---- */

Thread *vm_main_thread(VM *vm);
Thread *vm_attach_thread(VM *vm);
void vm_enter(Thread *t);
void vm_leave(Thread *t);
unsigned vm_suspend(Thread *t);
void vm_resume(Thread *t, unsigned depth);
/* Slow path of vm_wants_attention: collects, stops the thread (an exception is then pending), or lets
 * another thread run. Every live Ref must be rooted. */
void vm_safepoint(Thread *t);
/* Ends all threads created by Java code, e.g. before the VM goes away. Returns how many are still
 * running (in native code) after timeout_ms; the VM must then be kept. */
int vm_stop_java_threads(Thread *self, int timeout_ms);

/* ---- classes and members ---- */

Class *vm_find_class(VM *vm, const char *descriptor); /* NULL if missing; applies the java.* remap */
Class *vm_array_class(VM *vm, const char *descriptor); /* "[I", "[Ljava/lang/String;" */
Class *vm_primitive_class(VM *vm, char desc); /* "int" -> 'I' ... */
int vm_init_class(Thread *t, Class *cls);
Ref vm_class_object(Thread *t, Class *cls);
int vm_instance_of(Class *obj_cls, Class *target);

Method *vm_find_method(Class *cls, const char *name, const char *proto); /* proto "(II)V"; searches supers */
Method *vm_lookup_virtual(Class *cls, const char *sig);
uint32_t vm_field_offset(Class *cls, const char *name); /* instance field word offset, or UINT32_MAX */

const char *vm_intern(VM *vm, const char *s);
uint16_t vm_sig_arg_words(const char *sig, int is_static);

/* The slow paths of vm_resolve_* below. */
Class *vm_resolve_type_slow(Thread *t, Dex *dex, uint32_t type_idx);
Method *vm_resolve_method_slow(Thread *t, Dex *dex, uint32_t method_idx);
Field *vm_resolve_field_slow(Thread *t, Dex *dex, uint32_t field_idx);

/* ---- calls and exceptions ---- */

uint64_t vm_invoke(Thread *t, Method *m, uint32_t *args); /* args: receiver + params as words */
uint64_t vm_call_static(Thread *t, const char *cls, const char *name, const char *proto, uint32_t *args);
void vm_throw(Thread *t, const char *exception_class, const char *message);

/* ---- the heap ---- */

Ref vm_new_object(Thread *t, Class *cls);
Ref vm_new_array(Thread *t, Class *array_cls, uint32_t length);
size_t vm_pin(VM *vm, Ref r); /* keeps r alive; the result is for vm_unpin */
void vm_unpin(VM *vm, size_t pin);
void vm_gc(Thread *t);
/* Ties native data to a Java object: released when the object is collected or the VM is destroyed.
 * `cost` in bytes counts towards the next collection. */
void vm_attach_peer(VM *vm, Ref owner, void *data, void (*release)(void *data), size_t cost);
void vm_release_peers(VM *vm); /* for vm_destroy */

Ref vm_new_string_utf8(Thread *t, const char *s);
Ref vm_new_string_utf16(Thread *t, const uint16_t *chars, uint32_t n);
uint32_t vm_string_hash(Object *s); /* Java String.hashCode, cached */
char *vm_string_utf8(VM *vm, Ref r); /* malloc'd */
Ref vm_intern_string(Thread *t, Ref s);
void vm_string_set(VM *vm, Ref r, const uint16_t *chars, uint32_t n); /* String constructors: replace a placeholder's contents */

/* java.nio.Buffer memory: where the next element is, and where a direct buffer starts (NULL and
 * capacity -1 for any other object). */
void *vm_buffer_position(Thread *t, Ref buffer);
void *vm_direct_buffer(Thread *t, Ref buffer, int64_t *capacity);

/* ---- JNI ---- */

int vm_jni_init(VM *vm);
void vm_jni_destroy(VM *vm);
int vm_jni_load(Thread *t, const char *name);
int vm_jni_has_libraries(VM *vm);
uint64_t vm_jni_invoke(Thread *t, Method *method, uint32_t *args);
void vm_jni_sweep_weak(VM *vm);
void vm_jni_thread_exit(Thread *t); /* drops its local references */
void *vm_jni_env(Thread *t);
void *vm_java_vm(VM *vm);

/* ---- built-in native methods ---- */

void vm_register_native(VM *vm, const char *cls, const char *name, const char *proto, NativeFn fn);
void vm_register_core_natives(VM *vm);
void vm_register_android_natives(VM *vm);

#define VM_ARG_I(args, i) ((int32_t)(args)[i])
static inline uint64_t vm_wide(const uint32_t *a) { return (uint64_t)a[0] | ((uint64_t)a[1] << 32); }

/* Provided by the host. */
enum { VM_LOG_WARN = 5, VM_LOG_ERROR = 6 }; /* android.util.Log priorities */
extern void (*vm_android_log)(int prio, const char *tag, const char *msg);
extern void (*vm_asset_reader)(const char *name, uint8_t **data, size_t *size); /* assets/<name> of the running APK */
/* The window of the running Activity (android.view.ViewRoot), or NULL. Called without the interpreter lock,
 * except native_window. */
struct vm_window {
    void *(*native_window)(void);                         /* struct ANativeWindow* behind the shown SurfaceView */
    void (*place_surface)(int x, int y, int width, int height);
    void (*show)(int plane, const uint32_t *argb, int width, int height); /* argb NULL hides the plane */
    int (*can_show)(void);
};
extern const struct vm_window *vm_window;

/* ---- hot-path helpers (inline: called on nearly every opcode) ---- */

/* Freed handle-table slots hold a tagged free-list link (low bit set). */
static inline Object *vm_obj(VM *vm, Ref r)
{
    if (r == 0 || r >= vm->table_size)
        return NULL;
    Object *o = vm->table[r];
    return ((uintptr_t)o & 1) ? NULL : o;
}

static inline int vm_wants_attention(VM *vm)
{
    return vm->gc_wanted | vm->stopping | atomic_load_explicit(&vm->lock_waiters, memory_order_relaxed);
}

/* Resolution caches first; the slow paths look the entry up and fill the cache (or throw). */
static inline Class *vm_resolve_type(Thread *t, Dex *dex, uint32_t i)
{
    Class *c = dex->classes_by_type[i];
    return c ? c : vm_resolve_type_slow(t, dex, i);
}
static inline Method *vm_resolve_method(Thread *t, Dex *dex, uint32_t i)
{
    Method *m = dex->res_methods[i];
    return m ? m : vm_resolve_method_slow(t, dex, i);
}
static inline Field *vm_resolve_field(Thread *t, Dex *dex, uint32_t i)
{
    Field *f = dex->res_fields[i];
    return f ? f : vm_resolve_field_slow(t, dex, i);
}

/* Array element size in bytes for an array_kind. */
static inline uint32_t vm_elem_size(char kind)
{
    switch (kind) {
    case 'Z': case 'B': return 1;
    case 'S': case 'C': return 2;
    case 'J': case 'D': return 8;
    default: return 4;
    }
}

/* Registers (32-bit words) a value of this type takes; `type` starts its descriptor. */
static inline uint32_t vm_type_words(char type) { return type == 'J' || type == 'D' ? 2 : 1; }

/* Register bits <-> float / double. */
static inline float u2f(uint32_t v) { float f; __builtin_memcpy(&f, &v, 4); return f; }
static inline uint32_t f2u(float f) { uint32_t v; __builtin_memcpy(&v, &f, 4); return v; }
static inline uint64_t d2u(double d) { uint64_t v; __builtin_memcpy(&v, &d, 8); return v; }

#endif

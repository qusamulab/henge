# Libraries omit the command-line entry points. Keep the runtime root explicit so
# local, unfinished shim replacements stay out of both production builds.
CONVERT_LIB_SRCS := $(filter-out convert/main.c,$(wildcard convert/*.c))
APK_LIB_SRCS     := $(filter-out apk/main.c,$(wildcard apk/*.c))
RUNTIME_SRCS := runtime/cpu.c runtime/crash.c runtime/entry.S runtime/linux.c \
                runtime/session.c runtime/syscall.c runtime/thread.c \
                $(wildcard runtime/android/*.c runtime/linker/*.c runtime/shim/*.c runtime/generated/*.c)
VM_SRCS := $(wildcard vm/*.c vm/dex/*.c vm/host/*.c vm/jni/*.c vm/jni/*.S vm/natives/*.c)
VM_DEX_SRCS := $(B)/vm/core_dex.c $(B)/vm/android_dex.c

# Mirror the source tree inside B, including nested modules.
objects = $(addprefix $(B)/,$(addsuffix .o,$(basename $(1))))
CONVERT_LIB_OBJS := $(call objects,$(CONVERT_LIB_SRCS))
APK_LIB_OBJS := $(call objects,$(APK_LIB_SRCS))
RUNTIME_OBJS := $(call objects,$(RUNTIME_SRCS))
VM_OBJS := $(call objects,$(VM_SRCS)) $(VM_DEX_SRCS:.c=.o)
ALL_OBJS := $(CONVERT_LIB_OBJS) $(APK_LIB_OBJS) $(RUNTIME_OBJS) $(VM_OBJS)

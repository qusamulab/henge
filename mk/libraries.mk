# ---- host compilation and archives ----
$(B)/%.o: %.c
	@mkdir -p $(@D)
	$(COMPILE.c) -c $< -o $@

$(B)/%.o: %.S
	@mkdir -p $(@D)
	$(CC) $(CPPFLAGS) $(CFLAGS) $(DEPFLAGS) -c $< -o $@

$(B)/vm/core_dex.c: vm/core/henge-core.dex
$(B)/vm/android_dex.c: vm/android/henge-android.dex
$(VM_DEX_SRCS): scripts/embed-dex.py
	@mkdir -p $(@D)
	python3 scripts/embed-dex.py $(filter %.dex,$^) $@ vm_$(basename $(@F))

$(VM_DEX_SRCS:.c=.o): %.o: %.c
	$(COMPILE.c) -c $< -o $@

$(ALL_OBJS): mk/config.mk mk/libraries.mk mk/sources.mk

$(B)/libhenge-convert.a: $(CONVERT_LIB_OBJS)
$(B)/libhenge-apk.a: $(APK_LIB_OBJS)
$(B)/libhenge-runtime.a: $(RUNTIME_OBJS)
$(B)/libhenge-vm.a: $(VM_OBJS)

# Recreate each archive so removed or renamed members cannot survive a rebuild.
$(addprefix $(B)/libhenge-,convert.a apk.a runtime.a vm.a): mk/sources.mk
	rm -f $@
	$(AR) rcs $@ $(filter %.o,$^)

# ---- command-line tools ----
RUNTIME_LIBS := $(B)/libhenge-runtime.a $(B)/libhenge-apk.a
CONVERT_LIBS := $(B)/libhenge-convert.a $(RUNTIME_LIBS)
CONVERT_LDLIBS := -lz -framework Security -framework CoreFoundation

# The CLI links the runtime only for henge_shim_provides (--check reports).
$(B)/henge-convert: convert/main.c $(CONVERT_LIBS)
	$(COMPILE.c) $< $(CONVERT_LIBS) $(CONVERT_LDLIBS) $(LDFLAGS) $(LDLIBS) -o $@

$(B)/henge-apk: apk/main.c $(B)/libhenge-apk.a
	$(COMPILE.c) $< $(B)/libhenge-apk.a -lz $(LDFLAGS) $(LDLIBS) -o $@

$(B)/henge-convert $(B)/henge-apk: mk/config.mk mk/libraries.mk

# ---- tests (macOS) ----
VM_TESTS := test_vm test_vm_ops test_vm_lifecycle test_vm_host test_jni test_vm_jni_host
APK_TESTS := test_apk test_apk_index
TESTS := $(VM_TESTS) $(APK_TESTS) test_layout test_m1 test_patch test_dl test_scope \
         test_shim test_cxx test_activity test_gl test_library test_gamepad test_files test_runtime_features
TEST_TARGETS := test-layout test-m1 test-patch test-dl test-scope test-shim test-cxx test-activity \
                test-vm test-vm-ops test-vm-lifecycle test-vm-host test-jni test-vm-jni-host test-apk test-library test-gamepad \
                test-gl test-files test-runtime-features test-generated test-sign

.PHONY: tests test $(TEST_TARGETS)
tests: $(addprefix $(B)/tests/,$(TESTS))

$(B)/tests/test_files: tests/test_files.c $(CONVERT_LIBS)
	@mkdir -p $(@D)
	$(COMPILE.c) $< $(CONVERT_LIBS) $(CONVERT_LDLIBS) $(LDFLAGS) $(LDLIBS) -o $@

test-files: $(B)/tests/test_files $(B)/samples/libadd.so $(B)/samples/libmissing.so ## file-backed conversion, signing and on-demand loading
	$(B)/tests/test_files $(B)/samples/libadd.so $(B)/samples/libmissing.so

test-runtime-features: $(B)/tests/test_runtime_features $(B)/tests/libmissing.dylib $(B)/tests/libmissingdata.dylib ## guest guard, function stubs and persisted crash reports
	$(B)/tests/test_runtime_features $(B)/tests/libmissing.dylib $(B)/tests/libmissingdata.dylib

test-generated: ## verify generated boundaries and the DEX reference scanner
	python3 scripts/generate-libc.py --check
	python3 scripts/generate-gl.py --check
	python3 scripts/generate-jni.py --check
	python3 tests/test_dex_check.py

# android.graphics draws with these.
VM_LDLIBS := -framework CoreFoundation -framework CoreGraphics -framework CoreText -framework ImageIO

# Most tests drive converted code through the runtime (+ the APK reader for assets).
$(B)/tests/test_%: tests/test_%.c $(RUNTIME_LIBS)
	@mkdir -p $(@D)
	$(COMPILE.c) $< $(RUNTIME_LIBS) -lz $(LDFLAGS) $(LDLIBS) -o $@

$(addprefix $(B)/tests/,$(VM_TESTS)): $(B)/tests/%: tests/%.c $(B)/libhenge-vm.a $(RUNTIME_LIBS)
	@mkdir -p $(@D)
	$(COMPILE.c) -I. $< $(B)/libhenge-vm.a $(RUNTIME_LIBS) -lz -lm $(VM_LDLIBS) $(LDFLAGS) $(LDLIBS) -o $@

$(B)/tests/test_layout: tests/test_layout.c
	@mkdir -p $(@D)
	$(COMPILE.c) $< $(LDFLAGS) $(LDLIBS) -o $@

$(addprefix $(B)/tests/,$(APK_TESTS)): $(B)/tests/%: tests/%.c $(B)/libhenge-apk.a
	@mkdir -p $(@D)
	$(COMPILE.c) -Iapk $< $(B)/libhenge-apk.a -lz $(LDFLAGS) $(LDLIBS) -o $@

LIBRARY_SWIFT_SRCS := tests/test_library_features.swift \
                      $(filter-out %/APKType.swift,$(wildcard app/HengeHost/Core/APK/*.swift)) \
                      $(wildcard app/HengeHost/Features/Library/Data/*.swift)
BRIDGING_HEADER := app/HengeHost/Core/henge-Bridging-Header.h

$(B)/tests/test_library: tests/test_library.swift $(LIBRARY_SWIFT_SRCS) $(B)/libhenge-vm.a $(CONVERT_LIBS) $(BRIDGING_HEADER) $(wildcard include/henge/*.h)
	@mkdir -p $(@D)
	xcrun swiftc -parse-as-library -Iinclude -import-objc-header $(BRIDGING_HEADER) \
	  tests/test_library.swift $(LIBRARY_SWIFT_SRCS) $(B)/libhenge-vm.a $(CONVERT_LIBS) -lz -framework Security $(VM_LDLIBS) -o $@

$(B)/tests/test_gamepad: tests/test_gamepad.swift app/HengeHost/Core/Launch/GamepadInput.swift $(RUNTIME_LIBS) $(BRIDGING_HEADER) $(wildcard include/henge/*.h)
	@mkdir -p $(@D)
	xcrun swiftc -parse-as-library -Iinclude -import-objc-header $(BRIDGING_HEADER) $(filter %.swift,$^) $(RUNTIME_LIBS) -lz -o $@

# Converted dylibs for the macOS tests, ad-hoc signed by henge-convert's built-in
# signer and checked with Apple's codesign. Always reconverted (FORCE) so CONVERT_FLAGS
# changes take effect.
.PHONY: FORCE
$(B)/tests/%.dylib: $(B)/samples/%.so $(B)/henge-convert FORCE
	@mkdir -p $(@D)
	$(B)/henge-convert --platform macos --sign $(CONVERT_FLAGS) -m $(B)/tests/$*.manifest.json -o $@ $<
	codesign -v $@

test-patch: $(B)/tests/test_patch $(B)/tests/libpatch.dylib ## run patched svc / tpidr_el0 / TLS / IFUNC code on macOS
	$(B)/tests/test_patch $(B)/tests/libpatch.dylib

# Converted libdep + libbase in their own directory (the test's library path).
.PHONY: $(B)/tests/dl
$(B)/tests/dl: $(B)/samples/libdep.so $(B)/samples/libbase.so $(B)/henge-convert
	@mkdir -p $@
	for l in libdep libbase; do \
	  $(B)/henge-convert --platform macos --sign $(CONVERT_FLAGS) -o $@/$$l.dylib $(B)/samples/$$l.so && \
	  codesign -v $@/$$l.dylib || exit 1; \
	done

test-dl: $(B)/tests/test_dl $(B)/tests/dl ## DT_NEEDED loading, APS2 and libdl on macOS
	$(B)/tests/test_dl $(B)/tests/dl

test-scope: $(B)/tests/test_scope ## symbol scopes and breadth-first dependency lookup
	$(B)/tests/test_scope

test-gl: $(B)/tests/test_gl $(B)/tests/libgl.dylib ## Android to Darwin GLES ABI boundary
	python3 scripts/generate-gl.py --check
	$(B)/tests/test_gl $(B)/tests/libgl.dylib

test-jni: $(B)/tests/test_jni $(B)/tests/libjnitest.dylib $(B)/tests/libjnifail.dylib ## native/Java JNI round trips, references and thread attachment
	$(B)/tests/test_jni $(B)/tests vm/tests/vmtest.dex

test-vm-host: $(B)/tests/test_vm_host $(HOST_APKS) ## Activity lifecycle, EGL, views, resize, touches and controllers through the VM host
	$(B)/tests/test_vm_host $(HOST_APKS)

test-vm-jni-host: $(B)/tests/test_vm_jni_host $(B)/samples/jni.apk $(B)/tests/libjnitest.dylib ## APK Java launcher through JNI and lifecycle on macOS
	$(B)/tests/test_vm_jni_host $(B)/samples/jni.apk $(B)/tests

test-shim: $(B)/tests/test_shim $(B)/tests/libshim.dylib ## pthread / errno / fd / ALooper / AConfiguration shims on macOS
	$(B)/tests/test_shim $(B)/tests/libshim.dylib

test-activity: $(B)/tests/test_activity $(B)/tests/libnative.dylib $(B)/samples/sample.apk ## run a native_app_glue NativeActivity through the host on macOS
	$(B)/tests/test_activity $(B)/tests/libnative.dylib $(B)/samples/sample.apk

# Needs a code signing identity in the keychain (Apple Development / Developer ID); skipped without one.
SIGN_IDENTITY ?= Apple Development
test-sign: $(B)/henge-convert $(B)/samples/libadd.so ## sign with a keychain identity and check it with codesign (skipped without one)
	@if security find-identity -v -p codesigning | grep -q "$(SIGN_IDENTITY)"; then \
	  mkdir -p $(B)/tests && \
	  $(B)/henge-convert --platform macos --sign-identity "$(SIGN_IDENTITY)" -o $(B)/tests/libadd.signed.dylib $(B)/samples/libadd.so && \
	  codesign --verify --strict -vvv $(B)/tests/libadd.signed.dylib && \
	  codesign -dvvv $(B)/tests/libadd.signed.dylib 2>&1 | grep -E "TeamIdentifier|Authority" && \
	  echo "PASS: test_sign"; \
	else echo "SKIP: test_sign (no '$(SIGN_IDENTITY)' identity in the keychain)"; fi

test-cxx: $(B)/tests/test_cxx $(B)/tests/libcxx.dylib ## C++ (libc++, exceptions, RTTI, threads) on macOS
	$(B)/tests/test_cxx $(B)/tests/libcxx.dylib

test-vm: $(B)/tests/test_vm ## run Java test code on the henge-vm bytecode interpreter
	$(B)/tests/test_vm vm/tests/vmtest.dex 'LVmTest;'
	$(B)/tests/test_vm vm/tests/kttest.dex 'Lkt/KtTestKt;'
	$(B)/tests/test_vm vm/tests/vmtest.dex 'LAndroidTest;'
	$(B)/tests/test_vm vm/tests/vmtest.dex 'LGraphicsTest;'
	$(B)/tests/test_vm vm/tests/vmtest.dex 'LThreadTest;'
	$(B)/tests/test_vm vm/tests/vmtest.dex 'LReflectTest;'

test-vm-ops: $(B)/tests/test_vm_ops ## check every arithmetic opcode encoding on boundary operands
	$(B)/tests/test_vm_ops

test-vm-lifecycle: $(B)/tests/test_vm_lifecycle $(B)/samples/sample.apk ## check VM restart, GC accounting and failed-start cleanup
	$(B)/tests/test_vm_lifecycle $(B)/samples/sample.apk

test-layout: $(B)/tests/test_layout $(B)/tests/libadd.dylib ## check the converted Mach-O layout
	$(B)/tests/test_layout $(B)/samples/libadd.so $(B)/tests/libadd.dylib

test-m1: $(B)/tests/test_m1 $(B)/tests/libadd.dylib ## dlopen + henge_link + call libadd on macOS
	$(B)/tests/test_m1 $(B)/tests/libadd.dylib

test-apk: $(B)/tests/test_apk $(B)/tests/test_apk_index $(B)/samples/sample.apk $(B)/henge-apk ## read the sample APK (zip + manifest) and verify indexed lookup
	$(B)/tests/test_apk $(B)/samples/sample.apk $(B)/samples/libadd.so samples/apk/hello.txt
	$(B)/tests/test_apk_index
	$(B)/henge-apk info $(B)/samples/sample.apk

test-library: $(B)/tests/test_library $(B)/samples/sample.apk $(B)/tests/labels.apk $(B)/samples/ui.apk ## test imports, search, favorites and compatibility reports
	$(B)/tests/test_library $(B)/samples/sample.apk $(B)/tests/labels.apk $(B)/samples/ui.apk

test-gamepad: $(B)/tests/test_gamepad ## map game controllers to Android buttons and axes
	$(B)/tests/test_gamepad

test: $(TEST_TARGETS) ## run all macOS tests
	@echo "ALL TESTS PASSED"


$(addprefix $(B)/tests/,$(TESTS)): mk/config.mk mk/libraries.mk mk/tests.mk

# Exercise @string labels and aliases with a real Android resource table.
LABEL_FIXTURE := tests/fixtures/labels
$(B)/tests/labels.apk: $(LABEL_FIXTURE)/AndroidManifest.xml $(wildcard $(LABEL_FIXTURE)/res/*/*.xml)
	@mkdir -p $(@D)
	"$(AAPT2)" compile --dir $(LABEL_FIXTURE)/res -o $(@D)/labels.zip
	"$(AAPT2)" link -I "$(ANDROID_JAR)" --manifest $< -o $@ $(@D)/labels.zip

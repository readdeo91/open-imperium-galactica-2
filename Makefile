# Builds the recorder (a 32-bit Windows DLL, with Clang and LLD; no MinGW or
# Windows SDK needed) and runs the native tests.

BUILD := build
CC := clang
WIN_CFLAGS := --target=i686-pc-windows-msvc -O2 -Wall -Wextra -Werror -mgeneral-regs-only \
              -fno-builtin -fno-stack-protector -ffreestanding
HOST_CFLAGS := -O2 -Wall -Wextra -Werror

REC_SRC := recorder/ig2rec.c recorder/hook.c recorder/record.c recorder/replay.c recorder/profile.c
REC_HDR := $(wildcard recorder/*.h)

.PHONY: all recorder test clean port port-test

all: recorder

recorder: $(BUILD)/binkw32.dll

$(BUILD)/libkernel32.a: recorder/kernel32.def | $(BUILD)
	llvm-dlltool -m i386 -k -d $< -l $@

$(BUILD)/%.obj: recorder/%.c $(REC_HDR) | $(BUILD)
	$(CC) $(WIN_CFLAGS) -c $< -o $@

$(BUILD)/binkw32.dll: $(patsubst recorder/%.c,$(BUILD)/%.obj,$(REC_SRC)) $(BUILD)/libkernel32.a recorder/binkw32.def
	lld-link /nologo /dll /nodefaultlib /entry:DllMainCRTStartup /machine:x86 /subsystem:windows \
	  /def:recorder/binkw32.def /out:$@ $(filter %.obj,$^) $(BUILD)/libkernel32.a

$(BUILD)/test_record: tests/test_record.c recorder/record.c recorder/record.h recorder/replay.h | $(BUILD)
	$(CC) $(HOST_CFLAGS) -Irecorder tests/test_record.c recorder/record.c -o $@

$(BUILD)/test_hook: tests/test_hook.c recorder/hook.c recorder/hook.h recorder/win32.h | $(BUILD)
	$(CC) -m32 -no-pie -fms-extensions $(HOST_CFLAGS) -Irecorder tests/test_hook.c recorder/hook.c -o $@

$(BUILD)/test_replay: tests/test_replay.c recorder/replay.c recorder/replay.h recorder/ig2.h recorder/win32.h | $(BUILD)
	$(CC) -m32 -no-pie -fms-extensions $(HOST_CFLAGS) -Irecorder -DREPLAY_ADD_DATA='((uintptr_t)fake_add)' -DREPLAY_GAME_NEW='((uintptr_t)fake_new)' -DREPLAY_GAME_FREE='((uintptr_t)fake_free)' \
	  -include tests/replay_fake.h tests/test_replay.c recorder/replay.c -o $@

test: $(BUILD)/test_record $(BUILD)/test_hook $(BUILD)/test_replay recorder
	$(BUILD)/test_hook
	python3 -m unittest discover -s tests -v

$(BUILD):
	mkdir -p $@

# The port (C++20, SDL3): see port/README.md.
port:
	cmake -S port -B $(BUILD)/port -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo
	cmake --build $(BUILD)/port

port-test: port
	ctest --test-dir $(BUILD)/port --output-on-failure

clean:
	rm -rf $(BUILD)

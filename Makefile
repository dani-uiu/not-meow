# Only for the checks on Linux and for trying a Windows build from Linux.
# On Windows use build.bat, on a Mac build-mac.sh.
CORE = src/model.c src/json.c src/totp.c src/canvas.c src/ical.c src/checks.c src/gfx.c src/font.c src/sprites.c src/bridge.c src/update.c src/shop.c src/groups.c src/repeat.c src/history.c src/notice.c
CFLAGS = -std=c11 -O1 -g -Wall -Wextra -Wno-missing-field-initializers

test: build/unit
	TZ=America/Mexico_City ./build/unit tests/fixtures
	TZ=UTC ./build/unit tests/fixtures
	TZ=Asia/Tokyo ./build/unit tests/fixtures

build/unit: tests/unit.c $(CORE) src/*.h
	mkdir -p build
	$(CC) $(CFLAGS) -fsanitize=address,undefined tests/unit.c $(CORE) -o $@

.PHONY: test

APP = src/app.c src/ui.c src/vendor/qrcodegen.c
shots: tests/shots.c $(CORE) $(APP) src/*.h
	mkdir -p build
	$(CC) $(CFLAGS) -fsanitize=address,undefined tests/shots.c $(CORE) $(APP) -o build/shots-bin
	./build/shots-bin
	python3 tools/topng.py build/shots
.PHONY: shots

# The Canvas self test through real HTTP, against the pretend server.
selftest: tests/selftest_posix.c $(CORE) $(APP) src/*.h
	mkdir -p build
	$(CC) $(CFLAGS) tests/selftest_posix.c $(CORE) $(APP) -o build/selftest
	python3 tests/fake_canvas.py 8765 2>/dev/null & echo $$! > build/fake.pid; sleep 1; \
	./build/selftest http://127.0.0.1:8765; s=$$?; kill `cat build/fake.pid`; exit $$s
.PHONY: selftest

# The groups: the server's own checks, then the app against it on this computer.
groups: tests/selftest_posix.c $(CORE) $(APP) src/*.h server/*.js server/*.mjs server/schema.sql
	mkdir -p build
	node server/test.mjs
	$(CC) $(CFLAGS) tests/selftest_posix.c $(CORE) $(APP) -o build/selftest
	node server/dev.mjs 8788 2>/dev/null & echo $$! > build/groups.pid; sleep 1; \
	./build/selftest --groups http://127.0.0.1:8788/api; s=$$?; kill `cat build/groups.pid`; exit $$s
.PHONY: groups

# The extension's helper for Linux, only for the browser checks (tests/extension).
host: tests/host_posix.c $(CORE) src/*.h
	mkdir -p build
	$(CC) $(CFLAGS) tests/host_posix.c $(CORE) -o build/host_posix
.PHONY: host

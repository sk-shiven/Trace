CC ?= clang
CFLAGS ?= -std=c99 -Wall -Wextra -Werror -pedantic -O2 -Icore

CORE_SRCS = core/crc32.c core/gps_log.c core/state_machine.c core/ble_sync.c core/nmea.c
TEST_BINS = build/test_firmware build/test_nmea

.PHONY: all test clean

all: $(TEST_BINS)

build:
	mkdir -p build

build/test_firmware: $(CORE_SRCS) tests/test_firmware.c | build
	$(CC) $(CFLAGS) $(CORE_SRCS) tests/test_firmware.c -o $@

build/test_nmea: core/nmea.c tests/test_nmea.c | build
	$(CC) $(CFLAGS) core/nmea.c tests/test_nmea.c -o $@

test: $(TEST_BINS)
	./build/test_firmware
	./build/test_nmea

clean:
	rm -rf build

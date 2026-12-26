CC ?= gcc
CFLAGS ?= -O2 -Wall -Wextra -Werror -std=c11 -mbranch-protection=standard
SHLIB_CFLAGS = -fPIC -fvisibility=hidden
SHLIB_LDFLAGS = -Wl,-z,relro,-z,now
LDFLAGS ?=
LDLIBS = -ldl

all: libchrome-nosme.so

libchrome-nosme.so: chrome-nosme.c
	$(CC) $(CFLAGS) $(SHLIB_CFLAGS) -shared $(LDFLAGS) $(SHLIB_LDFLAGS) -o $@ $< $(LDLIBS)

test_chrome_nosme: test_chrome_nosme.c
	$(CC) $(CFLAGS) -o $@ $<

test: libchrome-nosme.so test_chrome_nosme
	./test_chrome_nosme --expect-raw
	LD_PRELOAD="$$PWD/libchrome-nosme.so" ./test_chrome_nosme --expect-masked

clean:
	rm -f libchrome-nosme.so test_chrome_nosme

.PHONY: all test clean

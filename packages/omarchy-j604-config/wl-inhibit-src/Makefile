CC ?= gcc
CFLAGS ?= -O2 -Wall -Wextra -Werror -std=c11
LDFLAGS ?=
LDLIBS = -lwayland-client
WAYLAND_SCANNER ?= wayland-scanner
IDLE_INHIBIT_XML ?= /usr/share/wayland-protocols/unstable/idle-inhibit/idle-inhibit-unstable-v1.xml

PROTO_HDR = idle-inhibit-unstable-v1-client-protocol.h
PROTO_SRC = idle-inhibit-unstable-v1-protocol.c

all: omarchy-j604-wl-inhibit

$(PROTO_HDR): $(IDLE_INHIBIT_XML)
	$(WAYLAND_SCANNER) client-header $< $@

$(PROTO_SRC): $(IDLE_INHIBIT_XML)
	$(WAYLAND_SCANNER) private-code $< $@

omarchy-j604-wl-inhibit.o: omarchy-j604-wl-inhibit.c $(PROTO_HDR)
	$(CC) $(CFLAGS) -c -o $@ $<

idle-inhibit-unstable-v1-protocol.o: $(PROTO_SRC) $(PROTO_HDR)
	$(CC) $(CFLAGS) -c -o $@ $<

omarchy-j604-wl-inhibit: omarchy-j604-wl-inhibit.o idle-inhibit-unstable-v1-protocol.o
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $^ $(LDLIBS)

clean:
	rm -f omarchy-j604-wl-inhibit omarchy-j604-wl-inhibit.o idle-inhibit-unstable-v1-protocol.o $(PROTO_HDR) $(PROTO_SRC)

.PHONY: all clean

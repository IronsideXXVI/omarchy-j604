CC ?= gcc
CFLAGS ?= -O2 -Wall -Wextra -Werror -std=c11
LDFLAGS ?=
LDLIBS = -lgbm -lEGL -lGLESv2 -lm

SRCS = main.c config.c lid_sensor.c v4l2_io.c gpu_pipe.c cpu_pipe.c ave_mctf.c
OBJS = $(SRCS:.c=.o)

all: j604-camerad

j604-camerad: $(OBJS)
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $(OBJS) $(LDLIBS)

%.o: %.c camerad.h
	$(CC) $(CFLAGS) -c -o $@ $<

test_homography: test_homography.c config.c cpu_pipe.c camerad.h
	$(CC) $(CFLAGS) -o $@ test_homography.c config.c cpu_pipe.c -lm

test_gpu_shaders: test_gpu_shaders.c gpu_pipe.c config.c cpu_pipe.c camerad.h
	$(CC) $(CFLAGS) -o $@ test_gpu_shaders.c config.c cpu_pipe.c $(LDLIBS)

test_ave_mctf: test_ave_mctf.c ave_mctf.c camerad.h
	$(CC) $(CFLAGS) -o $@ test_ave_mctf.c ave_mctf.c -lm

check: j604-camerad test_homography test_gpu_shaders test_ave_mctf
	./test_homography
	./test_gpu_shaders
	./test_ave_mctf
	./j604-camerad --self-test

clean:
	rm -f $(OBJS) j604-camerad test_homography test_gpu_shaders test_ave_mctf

.PHONY: all check clean

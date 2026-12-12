/* SPDX-License-Identifier: MIT */
#define _GNU_SOURCE
#include "camerad.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <linux/videodev2.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

/* v4l2loopback 0.15.4 private client-usage event ABI */
#define V4L2LOOPBACK_EVENT_BASE   (V4L2_EVENT_PRIVATE_START)
#define V4L2LOOPBACK_EVENT_OFFSET 0x08E00000u
#define V4L2_EVENT_PRI_CLIENT_USAGE \
	(V4L2LOOPBACK_EVENT_BASE + V4L2LOOPBACK_EVENT_OFFSET + 1u)

struct v4l2_event_client_usage {
	__u32 count;
};

static int xioctl(int fd, unsigned long req, void *arg)
{
	int r;

	do {
		r = ioctl(fd, req, arg);
	} while (r == -1 && errno == EINTR);
	return r;
}

static int read_sysfs_line(const char *path, char *buf, size_t len)
{
	FILE *fp = fopen(path, "r");
	size_t n;

	if (!fp)
		return -1;
	if (!fgets(buf, (int)len, fp)) {
		fclose(fp);
		return -1;
	}
	fclose(fp);
	n = strlen(buf);
	while (n > 0 && (buf[n - 1] == '\n' || buf[n - 1] == '\r'))
		buf[--n] = '\0';
	return 0;
}

static int cmp_int(const void *a, const void *b)
{
	int ia = *(const int *)a;
	int ib = *(const int *)b;

	return (ia > ib) - (ia < ib);
}

static int list_video_indices(int *indices, int max_n)
{
	DIR *dir = opendir("/sys/class/video4linux");
	struct dirent *de;
	int n = 0;

	if (!dir)
		return 0;
	while ((de = readdir(dir)) != NULL && n < max_n) {
		char *end = NULL;
		long idx;

		if (strncmp(de->d_name, "video", 5) != 0)
			continue;
		if (de->d_name[5] < '0' || de->d_name[5] > '9')
			continue;
		idx = strtol(de->d_name + 5, &end, 10);
		if (!end || *end != '\0' || idx < 0 || idx > 255)
			continue;
		indices[n++] = (int)idx;
	}
	closedir(dir);
	qsort(indices, (size_t)n, sizeof(indices[0]), cmp_int);
	return n;
}

static bool sysfs_is_apple_isp(int idx)
{
	char path[256];
	char linkbuf[256];
	ssize_t n;
	const char *base;

	snprintf(path, sizeof(path),
		 "/sys/class/video4linux/video%d/device/driver", idx);
	n = readlink(path, linkbuf, sizeof(linkbuf) - 1);
	if (n <= 0)
		return false;
	linkbuf[n] = '\0';
	base = strrchr(linkbuf, '/');
	base = base ? base + 1 : linkbuf;
	return strcmp(base, "apple-isp") == 0;
}

static bool sysfs_is_virtual_v4l2(int idx)
{
	char path[256];
	char resolved[PATH_MAX];

	snprintf(path, sizeof(path), "/sys/class/video4linux/video%d", idx);
	if (!realpath(path, resolved))
		return false;
	return strstr(resolved, "/virtual/video4linux/") != NULL;
}

int v4l2_discover_raw_isp(char *out, size_t out_len)
{
	int indices[128];
	int n = list_video_indices(indices, 128);
	int fallback_idx = -1;

	/* Pass 1: pure sysfs discovery (zero open() on raw ISP). */
	for (int i = 0; i < n; i++) {
		char name_path[256];
		char name[128];

		if (!sysfs_is_apple_isp(indices[i]))
			continue;
		snprintf(name_path, sizeof(name_path),
			 "/sys/class/video4linux/video%d/name", indices[i]);
		if (read_sysfs_line(name_path, name, sizeof(name)) == 0) {
			if (strcmp(name, "apple-isp") == 0) {
				snprintf(out, out_len, "/dev/video%d", indices[i]);
				return 0;
			}
			if (strstr(name, "Desk View") != NULL)
				continue;
		}
		if (fallback_idx < 0)
			fallback_idx = indices[i];
	}

	/* Pass 2: verify bus_info does not end with ":desk". */
	for (int i = 0; i < n; i++) {
		char devpath[64];
		struct v4l2_capability cap;
		int fd;
		size_t blen;

		if (!sysfs_is_apple_isp(indices[i]))
			continue;
		snprintf(devpath, sizeof(devpath), "/dev/video%d", indices[i]);
		fd = open(devpath, O_RDWR | O_NONBLOCK | O_CLOEXEC);
		if (fd < 0)
			continue;
		memset(&cap, 0, sizeof(cap));
		if (xioctl(fd, VIDIOC_QUERYCAP, &cap) == 0) {
			const char *bus = (const char *)cap.bus_info;
			blen = strlen(bus);
			if (blen < 5 || strcmp(bus + blen - 5, ":desk") != 0) {
				close(fd);
				snprintf(out, out_len, "%s", devpath);
				return 0;
			}
		}
		close(fd);
	}

	if (fallback_idx >= 0) {
		snprintf(out, out_len, "/dev/video%d", fallback_idx);
		return 0;
	}

	snprintf(out, out_len, "/dev/video0");
	return -1;
}

int v4l2_discover_loopback(const char *card_label, const char *fallback,
			   char *out, size_t out_len)
{
	int indices[128];
	int n = list_video_indices(indices, 128);

	for (int i = 0; i < n; i++) {
		char name_path[256];
		char name[128];

		if (!sysfs_is_virtual_v4l2(indices[i]))
			continue;
		snprintf(name_path, sizeof(name_path),
			 "/sys/class/video4linux/video%d/name", indices[i]);
		if (read_sysfs_line(name_path, name, sizeof(name)) == 0 &&
		    strcmp(name, card_label) == 0) {
			snprintf(out, out_len, "/dev/video%d", indices[i]);
			return 0;
		}
	}

	snprintf(out, out_len, "%s", fallback);
	return -1;
}

static int write_all(int fd, const uint8_t *buf, size_t len)
{
	ssize_t n;

	do {
		n = write(fd, buf, len);
	} while (n < 0 && errno == EINTR);
	if (n < 0)
		return -errno;
	if ((size_t)n != len)
		return -EIO;
	return 0;
}

int loopback_open(struct loopback_out *out, const char *path,
		  const char *label, uint32_t width, uint32_t height,
		  uint32_t fps)
{
	struct v4l2_format fmt;
	struct v4l2_streamparm parm;
	struct v4l2_event_subscription sub;
	uint8_t *black = NULL;
	size_t y_size;
	int fd, rc;

	memset(out, 0, sizeof(*out));
	out->fd = -1;
	snprintf(out->path, sizeof(out->path), "%s", path);
	snprintf(out->label, sizeof(out->label), "%s", label);

	fd = open(path, O_RDWR | O_NONBLOCK | O_CLOEXEC);
	if (fd < 0) {
		LOG_ERR("open(%s) failed: %s", path, strerror(errno));
		return -errno;
	}

	memset(&fmt, 0, sizeof(fmt));
	fmt.type = V4L2_BUF_TYPE_VIDEO_OUTPUT;
	fmt.fmt.pix.width = width;
	fmt.fmt.pix.height = height;
	fmt.fmt.pix.pixelformat = V4L2_PIX_FMT_NV12;
	fmt.fmt.pix.field = V4L2_FIELD_NONE;
	fmt.fmt.pix.colorspace = V4L2_COLORSPACE_REC709;
	fmt.fmt.pix.priv = V4L2_PIX_FMT_PRIV_MAGIC;
	fmt.fmt.pix.ycbcr_enc = V4L2_YCBCR_ENC_709;
	fmt.fmt.pix.xfer_func = V4L2_XFER_FUNC_709;
	fmt.fmt.pix.quantization = V4L2_QUANTIZATION_LIM_RANGE;

	if (xioctl(fd, VIDIOC_S_FMT, &fmt) < 0) {
		rc = -errno;
		LOG_ERR("VIDIOC_S_FMT(%s %ux%u NV12) failed: %s",
			path, width, height, strerror(-rc));
		close(fd);
		return rc;
	}

	out->width = fmt.fmt.pix.width;
	out->height = fmt.fmt.pix.height;
	out->stride = fmt.fmt.pix.bytesperline ? fmt.fmt.pix.bytesperline : width;
	out->sizeimage = fmt.fmt.pix.sizeimage ? fmt.fmt.pix.sizeimage :
			 (out->stride * out->height * 3u / 2u);

	memset(&parm, 0, sizeof(parm));
	parm.type = V4L2_BUF_TYPE_VIDEO_OUTPUT;
	parm.parm.output.timeperframe.numerator = 1;
	parm.parm.output.timeperframe.denominator = fps;
	if (xioctl(fd, VIDIOC_S_PARM, &parm) < 0) {
		LOG_WARN("VIDIOC_S_PARM(%s %u fps) failed: %s",
			 path, fps, strerror(errno));
	}

	/*
	 * Prime with one black limited-range NV12 frame (Y=16, UV=128).
	 * In v4l2loopback 0.15.4 with exclusive_caps=1, this acquires the
	 * OUTPUT stream token via start_fileio() so VIDIOC_QUERYCAP immediately
	 * advertises V4L2_CAP_VIDEO_CAPTURE to Chrome/PipeWire/OBS and clients
	 * can STREAMON without -EIO.
	 */
	black = malloc(out->sizeimage);
	if (!black) {
		close(fd);
		return -ENOMEM;
	}
	y_size = (size_t)out->stride * (size_t)out->height;
	if (y_size > out->sizeimage)
		y_size = out->sizeimage;
	memset(black, 16, y_size);
	if (out->sizeimage > y_size)
		memset(black + y_size, 128, out->sizeimage - y_size);

	rc = write_all(fd, black, out->sizeimage);
	free(black);
	if (rc < 0) {
		LOG_ERR("initial prime write(%s) failed: %s",
			path, strerror(-rc));
		close(fd);
		return rc;
	}

	memset(&sub, 0, sizeof(sub));
	sub.type = V4L2_EVENT_PRI_CLIENT_USAGE;
	sub.flags = V4L2_EVENT_SUB_FL_SEND_INITIAL;
	if (xioctl(fd, VIDIOC_SUBSCRIBE_EVENT, &sub) < 0) {
		rc = -errno;
		LOG_ERR("VIDIOC_SUBSCRIBE_EVENT(%s CLIENT_USAGE) failed: %s",
			path, strerror(-rc));
		close(fd);
		return rc;
	}

	out->fd = fd;
	out->active = false;
	(void)loopback_poll_events(out);

	LOG_INFO("virtual '%s' ready on %s (%ux%u NV12 stride=%u size=%u)",
		 out->label, out->path, out->width, out->height,
		 out->stride, out->sizeimage);
	return 0;
}

int loopback_poll_events(struct loopback_out *out)
{
	int changed = 0;

	if (out->fd < 0)
		return 0;

	for (;;) {
		struct v4l2_event ev;

		memset(&ev, 0, sizeof(ev));
		if (xioctl(out->fd, VIDIOC_DQEVENT, &ev) < 0) {
			if (errno == ENOENT || errno == EAGAIN)
				break;
			LOG_WARN("VIDIOC_DQEVENT(%s) failed: %s",
				 out->path, strerror(errno));
			return -errno;
		}
		if (ev.type == V4L2_EVENT_PRI_CLIENT_USAGE) {
			struct v4l2_event_client_usage usage;
			bool now_active;

			memcpy(&usage, ev.u.data, sizeof(usage));
			now_active = (usage.count > 0);
			if (now_active != out->active) {
				out->active = now_active;
				changed = 1;
				LOG_INFO("'%s' client %s (count=%u)",
					 out->label,
					 now_active ? "ACTIVE" : "IDLE",
					 usage.count);
			}
		}
	}

	return changed;
}

int loopback_write_frame(struct loopback_out *out, const uint8_t *nv12,
			 size_t len)
{
	if (out->fd < 0)
		return -EBADF;
	if (len > out->sizeimage)
		len = out->sizeimage;
	return write_all(out->fd, nv12, len);
}

void loopback_close(struct loopback_out *out)
{
	if (out->fd >= 0) {
		close(out->fd);
		out->fd = -1;
	}
	out->active = false;
}

static int isp_try_set_format(int fd, uint32_t req_w, uint32_t req_h,
			      struct v4l2_format *out_fmt)
{
	struct v4l2_format fmt;

	memset(&fmt, 0, sizeof(fmt));
	fmt.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
	fmt.fmt.pix.width = req_w;
	fmt.fmt.pix.height = req_h;
	fmt.fmt.pix.pixelformat = V4L2_PIX_FMT_NV12;
	fmt.fmt.pix.field = V4L2_FIELD_NONE;

	if (xioctl(fd, VIDIOC_S_FMT, &fmt) < 0)
		return -errno;
	if (fmt.fmt.pix.pixelformat != V4L2_PIX_FMT_NV12)
		return -EINVAL;
	*out_fmt = fmt;
	return 0;
}

static int isp_configure_and_stream(struct isp_cap *cap, enum isp_mode mode)
{
	struct v4l2_format fmt;
	struct v4l2_streamparm parm;
	struct v4l2_requestbuffers req;
	enum v4l2_buf_type type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
	int rc;

	if (mode == ISP_MODE_MAIN_1080P) {
		rc = isp_try_set_format(cap->fd, 1920, 1080, &fmt);
		if (rc < 0)
			return rc;
	} else {
		/*
		 * Full-sensor Desk View mode: prefer 3040x2880 full IMX958
		 * sensor; fall back gracefully to 2688x2688 or 1552x1552 if
		 * the running kernel does not expose 3040x2880 yet.
		 */
		rc = isp_try_set_format(cap->fd, 3040, 2880, &fmt);
		if (rc < 0 || fmt.fmt.pix.height < 2400) {
			struct v4l2_format best = fmt;
			int have_best = (rc == 0);
			static const uint32_t fallbacks[][2] = {
				{ 2688, 2688 },
				{ 1552, 1552 },
			};

			for (size_t i = 0; i < sizeof(fallbacks) / sizeof(fallbacks[0]); i++) {
				struct v4l2_format cand;
				if (isp_try_set_format(cap->fd, fallbacks[i][0],
						       fallbacks[i][1], &cand) == 0) {
					if (!have_best ||
					    cand.fmt.pix.height > best.fmt.pix.height) {
						best = cand;
						have_best = 1;
					}
					if (cand.fmt.pix.height >= 2400)
						break;
				}
			}
			if (!have_best)
				return rc < 0 ? rc : -EINVAL;
			/* Ensure driver is actually configured to 'best'. */
			rc = isp_try_set_format(cap->fd, best.fmt.pix.width,
						best.fmt.pix.height, &fmt);
			if (rc < 0)
				return rc;
		}
	}

	cap->width = fmt.fmt.pix.width;
	cap->height = fmt.fmt.pix.height;
	cap->stride = fmt.fmt.pix.bytesperline ? fmt.fmt.pix.bytesperline : cap->width;
	cap->sizeimage = fmt.fmt.pix.sizeimage ? fmt.fmt.pix.sizeimage :
			 (cap->stride * cap->height * 3u / 2u);

	memset(&parm, 0, sizeof(parm));
	parm.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
	parm.parm.capture.timeperframe.numerator = 1;
	parm.parm.capture.timeperframe.denominator = CAMERAD_FPS;
	(void)xioctl(cap->fd, VIDIOC_S_PARM, &parm);

	memset(&req, 0, sizeof(req));
	req.count = 4;
	req.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
	req.memory = V4L2_MEMORY_MMAP;
	if (xioctl(cap->fd, VIDIOC_REQBUFS, &req) < 0)
		return -errno;
	if (req.count < 2 || req.count > 8)
		return -ENOMEM;

	cap->n_bufs = req.count;
	for (uint32_t i = 0; i < cap->n_bufs; i++) {
		struct v4l2_buffer buf;

		memset(&buf, 0, sizeof(buf));
		buf.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
		buf.memory = V4L2_MEMORY_MMAP;
		buf.index = i;
		if (xioctl(cap->fd, VIDIOC_QUERYBUF, &buf) < 0)
			return -errno;
		cap->bufs[i].length = buf.length;
		cap->bufs[i].start = mmap(NULL, buf.length, PROT_READ | PROT_WRITE,
					  MAP_SHARED, cap->fd, buf.m.offset);
		if (cap->bufs[i].start == MAP_FAILED) {
			cap->bufs[i].start = NULL;
			return -errno;
		}
		if (xioctl(cap->fd, VIDIOC_QBUF, &buf) < 0)
			return -errno;
	}

	if (xioctl(cap->fd, VIDIOC_STREAMON, &type) < 0)
		return -errno;

	cap->mode = mode;
	LOG_INFO("raw ISP %s streaming %ux%u NV12 (stride=%u, bufs=%u, mode=%s)",
		 cap->path, cap->width, cap->height, cap->stride, cap->n_bufs,
		 mode == ISP_MODE_FULL_SENSOR ? "full-sensor" : "main-1080p");
	return 0;
}

static void isp_release_buffers(struct isp_cap *cap)
{
	enum v4l2_buf_type type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
	struct v4l2_requestbuffers req;

	if (cap->fd < 0)
		return;

	(void)xioctl(cap->fd, VIDIOC_STREAMOFF, &type);
	for (uint32_t i = 0; i < cap->n_bufs; i++) {
		if (cap->bufs[i].start && cap->bufs[i].start != MAP_FAILED) {
			munmap(cap->bufs[i].start, cap->bufs[i].length);
			cap->bufs[i].start = NULL;
			cap->bufs[i].length = 0;
		}
	}
	cap->n_bufs = 0;

	memset(&req, 0, sizeof(req));
	req.count = 0;
	req.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
	req.memory = V4L2_MEMORY_MMAP;
	(void)xioctl(cap->fd, VIDIOC_REQBUFS, &req);
}

int isp_start(struct isp_cap *cap, const char *path, enum isp_mode mode)
{
	int fd, rc;

	memset(cap, 0, sizeof(*cap));
	cap->fd = -1;
	snprintf(cap->path, sizeof(cap->path), "%s", path);

	fd = open(path, O_RDWR | O_NONBLOCK | O_CLOEXEC);
	if (fd < 0) {
		LOG_ERR("open raw ISP %s failed: %s", path, strerror(errno));
		return -errno;
	}
	cap->fd = fd;

	rc = isp_configure_and_stream(cap, mode);
	if (rc < 0) {
		LOG_ERR("raw ISP %s start failed: %s", path, strerror(-rc));
		isp_stop(cap);
		return rc;
	}
	return 0;
}

int isp_switch_mode(struct isp_cap *cap, enum isp_mode mode)
{
	int rc;

	if (cap->fd < 0)
		return isp_start(cap, cap->path, mode);
	if (cap->mode == mode)
		return 0;

	LOG_INFO("switching raw ISP %s mode: %s -> %s",
		 cap->path,
		 cap->mode == ISP_MODE_FULL_SENSOR ? "full-sensor" : "main-1080p",
		 mode == ISP_MODE_FULL_SENSOR ? "full-sensor" : "main-1080p");

	isp_release_buffers(cap);
	rc = isp_configure_and_stream(cap, mode);
	if (rc < 0) {
		char saved_path[128];

		LOG_WARN("in-place ISP mode switch failed (%s), reopening",
			 strerror(-rc));
		snprintf(saved_path, sizeof(saved_path), "%s", cap->path);
		isp_stop(cap);
		return isp_start(cap, saved_path, mode);
	}
	return 0;
}

void isp_stop(struct isp_cap *cap)
{
	if (cap->fd >= 0) {
		isp_release_buffers(cap);
		close(cap->fd);
		cap->fd = -1;
		LOG_INFO("raw ISP %s closed (idle)", cap->path);
	}
	cap->mode = ISP_MODE_CLOSED;
	cap->width = 0;
	cap->height = 0;
	cap->stride = 0;
	cap->sizeimage = 0;
}

int isp_dqbuf(struct isp_cap *cap, uint32_t *index_out, uint32_t *bytesused_out)
{
	struct v4l2_buffer buf;

	memset(&buf, 0, sizeof(buf));
	buf.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
	buf.memory = V4L2_MEMORY_MMAP;
	if (xioctl(cap->fd, VIDIOC_DQBUF, &buf) < 0)
		return -errno;
	*index_out = buf.index;
	if (bytesused_out)
		*bytesused_out = buf.bytesused;
	return 0;
}

int isp_qbuf(struct isp_cap *cap, uint32_t index)
{
	struct v4l2_buffer buf;

	memset(&buf, 0, sizeof(buf));
	buf.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
	buf.memory = V4L2_MEMORY_MMAP;
	buf.index = index;
	if (xioctl(cap->fd, VIDIOC_QBUF, &buf) < 0)
		return -errno;
	return 0;
}

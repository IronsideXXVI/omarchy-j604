/* SPDX-License-Identifier: MIT */
#define _GNU_SOURCE
#include "camerad.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <linux/videodev2.h>
#include <poll.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>

#ifndef V4L2_PIX_FMT_APPLE_L8V0
#define V4L2_PIX_FMT_APPLE_L8V0 v4l2_fourcc('A', 'L', '8', 'V')
#endif

#define AVE_MCTF_CARD          "Apple AVE MCTF"
#define AVE_MCTF_WIDTH         1920u
#define AVE_MCTF_HEIGHT        1080u
#define AVE_MCTF_NBUF          2u
#define AVE_MCTF_TIMEOUT_MS    200
#define AVE_MCTF_STRENGTH_MAX  24
#define AVE_MCTF_STRENGTH_VAL  24
#define AVE_MCTF_LEVEL_VAL     (-1)

#define AVE_CID_MCTF_LEVEL     (V4L2_CID_USER_BASE + 0x1240u)
#define AVE_CID_MCTF_STRENGTH  (V4L2_CID_USER_BASE + 0x1241u)

struct ave_mctf {
	uint32_t width;
	uint32_t height;
	int strength;

	int sin_fd;
	int mctf_fd;
	int sout_fd;

	uint32_t cid_strength;
	uint32_t cid_level;

	uint32_t sin_nv12_size;
	uint32_t sin_nv12_stride;
	uint32_t sin_l8_size;
	uint32_t mctf_out_size;
	uint32_t mctf_cap_size;
	uint32_t sout_l8_size;
	uint32_t sout_nv12_size;
	uint32_t sout_nv12_stride;

	uint8_t *sin_in_map;
	size_t sin_in_len;
	uint8_t *sout_out_map;
	size_t sout_out_len;

	int in_dmabuf[AVE_MCTF_NBUF];
	int out_dmabuf[AVE_MCTF_NBUF];

	bool streaming;
	uint32_t slot_idx;
};

static int xioctl(int fd, unsigned long req, void *arg)
{
	int r;

	do {
		r = ioctl(fd, req, arg);
	} while (r == -1 && errno == EINTR);
	return r;
}

static int64_t mono_ms(void)
{
	struct timespec ts;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (int64_t)ts.tv_sec * 1000 + (int64_t)(ts.tv_nsec / 1000000L);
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
		dir = opendir("/dev");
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

/*
 * Skip virtual v4l2loopback nodes (to avoid spurious client-usage events) and
 * raw apple-isp capture nodes (to avoid waking or racing the sensor pipeline).
 */
static bool sysfs_should_skip_node(int idx)
{
	char path[256];
	char resolved[PATH_MAX];
	char linkbuf[256];
	ssize_t n;
	const char *base;

	snprintf(path, sizeof(path), "/sys/class/video4linux/video%d", idx);
	if (realpath(path, resolved) &&
	    strstr(resolved, "/virtual/video4linux/") != NULL)
		return true;

	snprintf(path, sizeof(path),
		 "/sys/class/video4linux/video%d/device/driver", idx);
	n = readlink(path, linkbuf, sizeof(linkbuf) - 1);
	if (n > 0) {
		linkbuf[n] = '\0';
		base = strrchr(linkbuf, '/');
		base = base ? base + 1 : linkbuf;
		if (strcmp(base, "apple-isp") == 0)
			return true;
	}
	return false;
}

static bool supports_format(int fd, uint32_t buf_type, uint32_t fourcc)
{
	struct v4l2_fmtdesc desc;

	for (uint32_t idx = 0; idx < 64u; idx++) {
		memset(&desc, 0, sizeof(desc));
		desc.index = idx;
		desc.type = buf_type;
		if (xioctl(fd, VIDIOC_ENUM_FMT, &desc) < 0)
			return false;
		if (desc.pixelformat == fourcc)
			return true;
	}
	return false;
}

static int discover_ave_nodes(char *mctf_path, size_t mctf_len,
			      char *scaler_path, size_t scaler_len)
{
	int indices[128];
	int n = list_video_indices(indices, 128);
	bool found_mctf = false;
	bool found_scaler = false;

	mctf_path[0] = '\0';
	scaler_path[0] = '\0';

	for (int i = 0; i < n && (!found_mctf || !found_scaler); i++) {
		char devpath[64];
		struct v4l2_capability cap;
		uint32_t caps;
		int fd;

		if (sysfs_should_skip_node(indices[i]))
			continue;

		snprintf(devpath, sizeof(devpath), "/dev/video%d", indices[i]);
		fd = open(devpath, O_RDWR | O_NONBLOCK | O_CLOEXEC);
		if (fd < 0)
			continue;

		memset(&cap, 0, sizeof(cap));
		if (xioctl(fd, VIDIOC_QUERYCAP, &cap) == 0) {
			caps = (cap.capabilities & V4L2_CAP_DEVICE_CAPS)
				? cap.device_caps : cap.capabilities;
			if (caps & V4L2_CAP_VIDEO_M2M_MPLANE) {
				bool is_mctf = strcmp((const char *)cap.card,
						      AVE_MCTF_CARD) == 0;
				if (is_mctf && !found_mctf &&
				    supports_format(fd, V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE,
						    V4L2_PIX_FMT_APPLE_L8V0) &&
				    supports_format(fd, V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE,
						    V4L2_PIX_FMT_APPLE_L8V0)) {
					snprintf(mctf_path, mctf_len, "%s", devpath);
					found_mctf = true;
				} else if (!is_mctf && !found_scaler &&
					   supports_format(fd, V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE,
							   V4L2_PIX_FMT_NV12) &&
					   supports_format(fd, V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE,
							   V4L2_PIX_FMT_APPLE_L8V0) &&
					   supports_format(fd, V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE,
							   V4L2_PIX_FMT_APPLE_L8V0) &&
					   supports_format(fd, V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE,
							   V4L2_PIX_FMT_NV12)) {
					snprintf(scaler_path, scaler_len, "%s", devpath);
					found_scaler = true;
				}
			}
		}
		close(fd);
	}

	return (found_mctf && found_scaler) ? 0 : -ENODEV;
}

static uint32_t query_ctrl_id(int fd, const char *name, uint32_t fallback_id)
{
	struct v4l2_queryctrl qc;

	memset(&qc, 0, sizeof(qc));
	qc.id = V4L2_CTRL_FLAG_NEXT_CTRL;
	while (xioctl(fd, VIDIOC_QUERYCTRL, &qc) == 0) {
		if (strcmp((const char *)qc.name, name) == 0)
			return qc.id;
		qc.id |= V4L2_CTRL_FLAG_NEXT_CTRL;
	}
	return fallback_id;
}

static int apply_mctf_ctrls(const struct ave_mctf *m)
{
	struct v4l2_control ctrl;

	memset(&ctrl, 0, sizeof(ctrl));
	ctrl.id = m->cid_strength;
	ctrl.value = m->strength;
	if (xioctl(m->mctf_fd, VIDIOC_S_CTRL, &ctrl) < 0)
		LOG_WARN("AVE MCTF S_CTRL(MCTF Strength=%d) failed: %s",
			 m->strength, strerror(errno));

	memset(&ctrl, 0, sizeof(ctrl));
	ctrl.id = m->cid_level;
	ctrl.value = AVE_MCTF_LEVEL_VAL;
	if (xioctl(m->mctf_fd, VIDIOC_S_CTRL, &ctrl) < 0)
		LOG_WARN("AVE MCTF S_CTRL(MCTF Level=%d) failed: %s",
			 AVE_MCTF_LEVEL_VAL, strerror(errno));
	return 0;
}

static int set_mplane_fmt(int fd, uint32_t buf_type, uint32_t w, uint32_t h,
			  uint32_t fourcc, uint32_t *sizeimage_out,
			  uint32_t *bpl_out)
{
	struct v4l2_format fmt;

	memset(&fmt, 0, sizeof(fmt));
	fmt.type = buf_type;
	fmt.fmt.pix_mp.width = w;
	fmt.fmt.pix_mp.height = h;
	fmt.fmt.pix_mp.pixelformat = fourcc;
	fmt.fmt.pix_mp.num_planes = 1;
	if (fourcc == V4L2_PIX_FMT_NV12)
		fmt.fmt.pix_mp.plane_fmt[0].bytesperline = w;

	if (xioctl(fd, VIDIOC_S_FMT, &fmt) < 0)
		return -errno;
	if (fmt.fmt.pix_mp.width != w || fmt.fmt.pix_mp.height != h ||
	    fmt.fmt.pix_mp.pixelformat != fourcc ||
	    fmt.fmt.pix_mp.num_planes != 1 ||
	    fmt.fmt.pix_mp.plane_fmt[0].sizeimage == 0)
		return -EINVAL;

	if (fourcc == V4L2_PIX_FMT_NV12) {
		uint32_t bpl = fmt.fmt.pix_mp.plane_fmt[0].bytesperline;
		size_t min_sz = (size_t)bpl * (size_t)h * 3u / 2u;

		if (bpl < w || fmt.fmt.pix_mp.plane_fmt[0].sizeimage < min_sz)
			return -EINVAL;
	}

	if (sizeimage_out)
		*sizeimage_out = fmt.fmt.pix_mp.plane_fmt[0].sizeimage;
	if (bpl_out)
		*bpl_out = fmt.fmt.pix_mp.plane_fmt[0].bytesperline;
	return 0;
}

static int reqbufs(int fd, uint32_t buf_type, uint32_t count, uint32_t memory)
{
	struct v4l2_requestbuffers rb;

	memset(&rb, 0, sizeof(rb));
	rb.count = count;
	rb.type = buf_type;
	rb.memory = memory;
	if (xioctl(fd, VIDIOC_REQBUFS, &rb) < 0)
		return -errno;
	if (rb.count < count)
		return -ENOMEM;
	return 0;
}

static int mmap_one_buf(int fd, uint32_t buf_type, uint32_t min_size,
			uint8_t **map_out, size_t *len_out)
{
	struct v4l2_plane planes[1];
	struct v4l2_buffer buf;
	void *ptr;

	memset(planes, 0, sizeof(planes));
	memset(&buf, 0, sizeof(buf));
	buf.type = buf_type;
	buf.memory = V4L2_MEMORY_MMAP;
	buf.index = 0;
	buf.length = 1;
	buf.m.planes = planes;
	if (xioctl(fd, VIDIOC_QUERYBUF, &buf) < 0)
		return -errno;
	if (planes[0].length < min_size)
		return -EINVAL;

	ptr = mmap(NULL, planes[0].length, PROT_READ | PROT_WRITE, MAP_SHARED,
		   fd, (off_t)planes[0].m.mem_offset);
	if (ptr == MAP_FAILED)
		return -errno;

	*map_out = (uint8_t *)ptr;
	*len_out = planes[0].length;
	return 0;
}

static int export_dmabufs(int fd, uint32_t buf_type, int *fds, uint32_t count)
{
	for (uint32_t i = 0; i < count; i++) {
		struct v4l2_exportbuffer eb;

		memset(&eb, 0, sizeof(eb));
		eb.type = buf_type;
		eb.index = i;
		eb.plane = 0;
		eb.flags = O_RDWR | O_CLOEXEC;
		if (xioctl(fd, VIDIOC_EXPBUF, &eb) < 0)
			return -errno;
		fds[i] = eb.fd;
	}
	return 0;
}

static int qbuf_mmap(int fd, uint32_t buf_type, uint32_t index,
		     uint32_t bytesused)
{
	struct v4l2_plane planes[1];
	struct v4l2_buffer buf;

	memset(planes, 0, sizeof(planes));
	memset(&buf, 0, sizeof(buf));
	planes[0].bytesused = bytesused;
	buf.type = buf_type;
	buf.memory = V4L2_MEMORY_MMAP;
	buf.index = index;
	buf.length = 1;
	buf.m.planes = planes;
	if (xioctl(fd, VIDIOC_QBUF, &buf) < 0)
		return -errno;
	return 0;
}

static int qbuf_dmabuf(int fd, uint32_t buf_type, uint32_t index,
		       int dmabuf_fd, uint32_t used, uint64_t pts_ns,
		       bool set_ts)
{
	struct v4l2_plane planes[1];
	struct v4l2_buffer buf;

	memset(planes, 0, sizeof(planes));
	memset(&buf, 0, sizeof(buf));
	planes[0].bytesused = used;
	planes[0].length = used;
	planes[0].m.fd = dmabuf_fd;
	buf.type = buf_type;
	buf.memory = V4L2_MEMORY_DMABUF;
	buf.index = index;
	buf.length = 1;
	buf.m.planes = planes;
	if (set_ts) {
		buf.timestamp.tv_sec = (time_t)(pts_ns / 1000000000ULL);
		buf.timestamp.tv_usec = (suseconds_t)((pts_ns % 1000000000ULL) / 1000ULL);
	}
	if (xioctl(fd, VIDIOC_QBUF, &buf) < 0)
		return -errno;
	return 0;
}

static int dqbuf_wait(int fd, uint32_t buf_type, uint32_t memory,
		      uint32_t *index_out, uint32_t *bytesused_out,
		      uint32_t *flags_out)
{
	const short want_ev = V4L2_TYPE_IS_OUTPUT(buf_type) ? POLLOUT : POLLIN;
	const int64_t deadline = mono_ms() + AVE_MCTF_TIMEOUT_MS;

	for (;;) {
		struct v4l2_plane planes[1];
		struct v4l2_buffer buf;
		int64_t rem;
		struct pollfd pfd;
		int prc;

		memset(planes, 0, sizeof(planes));
		memset(&buf, 0, sizeof(buf));
		buf.type = buf_type;
		buf.memory = memory;
		buf.length = 1;
		buf.m.planes = planes;

		if (xioctl(fd, VIDIOC_DQBUF, &buf) == 0) {
			if (index_out)
				*index_out = buf.index;
			if (bytesused_out)
				*bytesused_out = planes[0].bytesused;
			if (flags_out)
				*flags_out = buf.flags;
			return 0;
		}
		if (errno != EAGAIN)
			return -errno;

		rem = deadline - mono_ms();
		if (rem <= 0)
			return -ETIMEDOUT;

		pfd.fd = fd;
		pfd.events = want_ev;
		pfd.revents = 0;
		do {
			prc = poll(&pfd, 1, (int)rem);
			if (prc < 0 && errno == EINTR) {
				rem = deadline - mono_ms();
				if (rem <= 0)
					return -ETIMEDOUT;
				continue;
			}
			break;
		} while (1);

		if (prc < 0)
			return -errno;
		if (prc == 0)
			return -ETIMEDOUT;
		if ((pfd.revents & (POLLERR | POLLHUP | POLLNVAL)) &&
		    !(pfd.revents & want_ev)) {
			memset(planes, 0, sizeof(planes));
			memset(&buf, 0, sizeof(buf));
			buf.type = buf_type;
			buf.memory = memory;
			buf.length = 1;
			buf.m.planes = planes;
			if (xioctl(fd, VIDIOC_DQBUF, &buf) == 0) {
				if (index_out)
					*index_out = buf.index;
				if (bytesused_out)
					*bytesused_out = planes[0].bytesused;
				if (flags_out)
					*flags_out = buf.flags;
				return 0;
			}
			return (errno == EAGAIN) ? -EIO : -errno;
		}
	}
}

static void streamoff_node(int fd)
{
	int out_type = V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE;
	int cap_type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;

	if (fd < 0)
		return;
	(void)xioctl(fd, VIDIOC_STREAMOFF, &out_type);
	(void)xioctl(fd, VIDIOC_STREAMOFF, &cap_type);
}

static int streamon_node(int fd)
{
	int out_type = V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE;
	int cap_type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE;

	if (xioctl(fd, VIDIOC_STREAMON, &out_type) < 0)
		return -errno;
	if (xioctl(fd, VIDIOC_STREAMON, &cap_type) < 0) {
		int err = -errno;
		(void)xioctl(fd, VIDIOC_STREAMOFF, &out_type);
		return err;
	}
	return 0;
}

static void ave_mctf_stop_all(struct ave_mctf *m)
{
	if (!m)
		return;
	streamoff_node(m->sin_fd);
	streamoff_node(m->mctf_fd);
	streamoff_node(m->sout_fd);
	m->streaming = false;
	m->slot_idx = 0;
}

static int ave_mctf_start_all(struct ave_mctf *m)
{
	int rc;

	(void)apply_mctf_ctrls(m);

	rc = streamon_node(m->sin_fd);
	if (rc < 0)
		goto fail;
	rc = streamon_node(m->mctf_fd);
	if (rc < 0)
		goto fail;
	rc = streamon_node(m->sout_fd);
	if (rc < 0)
		goto fail;

	m->streaming = true;
	m->slot_idx = 0;
	return 0;

fail:
	ave_mctf_stop_all(m);
	return rc;
}

static void copy_nv12(uint8_t *dst, uint32_t dst_stride,
		      const uint8_t *src, uint32_t src_stride,
		      uint32_t w, uint32_t h)
{
	if (dst_stride == src_stride && dst_stride == w) {
		memcpy(dst, src, (size_t)w * (size_t)h * 3u / 2u);
		return;
	}
	for (uint32_t y = 0; y < h; y++)
		memcpy(dst + (size_t)y * dst_stride,
		       src + (size_t)y * src_stride, w);
	const uint8_t *src_uv = src + (size_t)src_stride * h;
	uint8_t *dst_uv = dst + (size_t)dst_stride * h;
	for (uint32_t y = 0; y < h / 2u; y++)
		memcpy(dst_uv + (size_t)y * dst_stride,
		       src_uv + (size_t)y * src_stride, w);
}

int ave_mctf_strength_from_denoise(float main_denoise)
{
	int s;

	if (main_denoise <= 0.001f)
		return 0;
	if (main_denoise >= 0.85f)
		return AVE_MCTF_STRENGTH_MAX;
	s = (int)(main_denoise * ((float)AVE_MCTF_STRENGTH_MAX / 0.85f) + 0.5f);
	if (s < 1)
		s = 1;
	if (s > AVE_MCTF_STRENGTH_MAX)
		s = AVE_MCTF_STRENGTH_MAX;
	return s;
}

struct ave_mctf *ave_mctf_create_with_strength(uint32_t width, uint32_t height,
					       int strength)
{
	struct ave_mctf *m;
	char mctf_path[64];
	char scaler_path[64];

	if (width != AVE_MCTF_WIDTH || height != AVE_MCTF_HEIGHT || strength <= 0)
		return NULL;
	if (strength > AVE_MCTF_STRENGTH_MAX)
		strength = AVE_MCTF_STRENGTH_MAX;

	if (discover_ave_nodes(mctf_path, sizeof(mctf_path),
			       scaler_path, sizeof(scaler_path)) < 0)
		return NULL;

	m = calloc(1, sizeof(*m));
	if (!m)
		return NULL;
	m->width = width;
	m->height = height;
	m->strength = strength;
	m->sin_fd = -1;
	m->mctf_fd = -1;
	m->sout_fd = -1;
	for (uint32_t i = 0; i < AVE_MCTF_NBUF; i++) {
		m->in_dmabuf[i] = -1;
		m->out_dmabuf[i] = -1;
	}

	m->sin_fd = open(scaler_path, O_RDWR | O_NONBLOCK | O_CLOEXEC);
	m->mctf_fd = open(mctf_path, O_RDWR | O_NONBLOCK | O_CLOEXEC);
	m->sout_fd = open(scaler_path, O_RDWR | O_NONBLOCK | O_CLOEXEC);
	if (m->sin_fd < 0 || m->mctf_fd < 0 || m->sout_fd < 0)
		goto fail;

	m->cid_strength = query_ctrl_id(m->mctf_fd, "MCTF Strength",
					AVE_CID_MCTF_STRENGTH);
	m->cid_level = query_ctrl_id(m->mctf_fd, "MCTF Level",
				     AVE_CID_MCTF_LEVEL);

	/* Configure all-hardware NV12 -> AL8V -> AVE MCTF -> AL8V -> NV12 chain */
	if (set_mplane_fmt(m->sin_fd, V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE,
			   width, height, V4L2_PIX_FMT_NV12,
			   &m->sin_nv12_size, &m->sin_nv12_stride) < 0 ||
	    set_mplane_fmt(m->sin_fd, V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE,
			   width, height, V4L2_PIX_FMT_APPLE_L8V0,
			   &m->sin_l8_size, NULL) < 0 ||
	    set_mplane_fmt(m->mctf_fd, V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE,
			   width, height, V4L2_PIX_FMT_APPLE_L8V0,
			   &m->mctf_out_size, NULL) < 0 ||
	    set_mplane_fmt(m->mctf_fd, V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE,
			   width, height, V4L2_PIX_FMT_APPLE_L8V0,
			   &m->mctf_cap_size, NULL) < 0 ||
	    set_mplane_fmt(m->sout_fd, V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE,
			   width, height, V4L2_PIX_FMT_APPLE_L8V0,
			   &m->sout_l8_size, NULL) < 0 ||
	    set_mplane_fmt(m->sout_fd, V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE,
			   width, height, V4L2_PIX_FMT_NV12,
			   &m->sout_nv12_size, &m->sout_nv12_stride) < 0)
		goto fail;

	if (m->sin_l8_size != m->mctf_out_size ||
	    m->mctf_cap_size != m->sout_l8_size)
		goto fail;

	/* Allocate buffers and wire zero-copy DMA-BUF links */
	if (reqbufs(m->sin_fd, V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE,
		    1u, V4L2_MEMORY_MMAP) < 0 ||
	    mmap_one_buf(m->sin_fd, V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE,
			 m->sin_nv12_size, &m->sin_in_map, &m->sin_in_len) < 0 ||
	    reqbufs(m->sin_fd, V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE,
		    AVE_MCTF_NBUF, V4L2_MEMORY_MMAP) < 0 ||
	    export_dmabufs(m->sin_fd, V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE,
			   m->in_dmabuf, AVE_MCTF_NBUF) < 0 ||
	    reqbufs(m->mctf_fd, V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE,
		    AVE_MCTF_NBUF, V4L2_MEMORY_DMABUF) < 0 ||
	    reqbufs(m->mctf_fd, V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE,
		    AVE_MCTF_NBUF, V4L2_MEMORY_MMAP) < 0 ||
	    export_dmabufs(m->mctf_fd, V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE,
			   m->out_dmabuf, AVE_MCTF_NBUF) < 0 ||
	    reqbufs(m->sout_fd, V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE,
		    AVE_MCTF_NBUF, V4L2_MEMORY_DMABUF) < 0 ||
	    reqbufs(m->sout_fd, V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE,
		    1u, V4L2_MEMORY_MMAP) < 0 ||
	    mmap_one_buf(m->sout_fd, V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE,
			 m->sout_nv12_size, &m->sout_out_map, &m->sout_out_len) < 0)
		goto fail;

	if (ave_mctf_start_all(m) < 0)
		goto fail;

	return m;

fail:
	ave_mctf_destroy(m);
	return NULL;
}

struct ave_mctf *ave_mctf_create(uint32_t width, uint32_t height)
{
	return ave_mctf_create_with_strength(width, height, AVE_MCTF_STRENGTH_VAL);
}

int ave_mctf_process(struct ave_mctf *m, uint8_t *nv12_inplace,
		     uint32_t stride, uint64_t pts_ns)
{
	uint32_t idx;
	uint32_t cap_idx = 0;
	uint32_t used = 0;
	uint32_t flags = 0;
	int rc;

	if (!m || !nv12_inplace || stride < m->width)
		return -EINVAL;

	if (!m->streaming) {
		rc = ave_mctf_start_all(m);
		if (rc < 0)
			return rc;
	}

	idx = m->slot_idx % AVE_MCTF_NBUF;

	/* Stage 1: NV12 -> lossless AL8V via hardware scaler (sin_fd) */
	copy_nv12(m->sin_in_map, m->sin_nv12_stride,
		  nv12_inplace, stride, m->width, m->height);

	rc = qbuf_mmap(m->sin_fd, V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE, idx, 0);
	if (rc < 0)
		goto fail;
	rc = qbuf_mmap(m->sin_fd, V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE, 0,
		       m->sin_nv12_size);
	if (rc < 0)
		goto fail;

	rc = dqbuf_wait(m->sin_fd, V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE,
			V4L2_MEMORY_MMAP, NULL, &used, &flags);
	if (rc < 0)
		goto fail;
	if (flags & V4L2_BUF_FLAG_ERROR) {
		rc = -EIO;
		goto fail;
	}
	rc = dqbuf_wait(m->sin_fd, V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE,
			V4L2_MEMORY_MMAP, NULL, NULL, NULL);
	if (rc < 0)
		goto fail;

	/* Stage 2: AL8V -> AL8V zero-copy hardware AVE MCTF (mctf_fd) */
	rc = qbuf_mmap(m->mctf_fd, V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE, idx, 0);
	if (rc < 0)
		goto fail;
	rc = qbuf_dmabuf(m->mctf_fd, V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE, idx,
			 m->in_dmabuf[idx], m->sin_l8_size, pts_ns, true);
	if (rc < 0)
		goto fail;

	rc = dqbuf_wait(m->mctf_fd, V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE,
			V4L2_MEMORY_MMAP, &cap_idx, &used, &flags);
	if (rc < 0)
		goto fail;
	if ((flags & V4L2_BUF_FLAG_ERROR) || used == 0 || cap_idx >= AVE_MCTF_NBUF) {
		rc = -EIO;
		goto fail;
	}
	rc = dqbuf_wait(m->mctf_fd, V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE,
			V4L2_MEMORY_DMABUF, NULL, NULL, NULL);
	if (rc < 0)
		goto fail;

	/* Stage 3: lossless AL8V -> NV12 via hardware scaler (sout_fd) */
	rc = qbuf_mmap(m->sout_fd, V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE, 0, 0);
	if (rc < 0)
		goto fail;
	rc = qbuf_dmabuf(m->sout_fd, V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE, cap_idx,
			 m->out_dmabuf[cap_idx], m->mctf_cap_size, 0, false);
	if (rc < 0)
		goto fail;

	rc = dqbuf_wait(m->sout_fd, V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE,
			V4L2_MEMORY_MMAP, NULL, NULL, &flags);
	if (rc < 0)
		goto fail;
	if (flags & V4L2_BUF_FLAG_ERROR) {
		rc = -EIO;
		goto fail;
	}
	rc = dqbuf_wait(m->sout_fd, V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE,
			V4L2_MEMORY_DMABUF, NULL, NULL, NULL);
	if (rc < 0)
		goto fail;

	copy_nv12(nv12_inplace, stride,
		  m->sout_out_map, m->sout_nv12_stride, m->width, m->height);
	m->slot_idx = (idx + 1u) % AVE_MCTF_NBUF;
	return 0;

fail:
	ave_mctf_stop_all(m);
	return rc;
}

void ave_mctf_reset(struct ave_mctf *m)
{
	if (!m)
		return;
	ave_mctf_stop_all(m);
}

void ave_mctf_destroy(struct ave_mctf *m)
{
	if (!m)
		return;
	ave_mctf_stop_all(m);
	if (m->sin_in_map && m->sin_in_map != MAP_FAILED)
		munmap(m->sin_in_map, m->sin_in_len);
	if (m->sout_out_map && m->sout_out_map != MAP_FAILED)
		munmap(m->sout_out_map, m->sout_out_len);
	for (uint32_t i = 0; i < AVE_MCTF_NBUF; i++) {
		if (m->in_dmabuf[i] >= 0)
			close(m->in_dmabuf[i]);
		if (m->out_dmabuf[i] >= 0)
			close(m->out_dmabuf[i]);
	}
	if (m->sin_fd >= 0)
		close(m->sin_fd);
	if (m->mctf_fd >= 0)
		close(m->mctf_fd);
	if (m->sout_fd >= 0)
		close(m->sout_fd);
	free(m);
}

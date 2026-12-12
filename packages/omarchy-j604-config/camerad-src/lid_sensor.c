/* SPDX-License-Identifier: MIT */
#define _GNU_SOURCE
#include "camerad.h"

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#define LID_POLL_MS          100
#define LID_ERROR_RETRY_MS   500
#define LID_MIN_VALID_DEG    45.0f
#define LID_MAX_VALID_DEG    160.0f
#define LID_SMOOTH_ALPHA     0.169f /* 1 - exp(-1 / (30 fps * 0.18 s)) */
#define LID_SNAP_EPS_DEG     0.02f

static int64_t monotonic_ms(void)
{
	struct timespec ts;

	if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0)
		return 0;
	return (int64_t)ts.tv_sec * 1000 + (int64_t)(ts.tv_nsec / 1000000);
}

static int read_sysfs_str(const char *path, char *buf, size_t buf_len)
{
	int fd;
	ssize_t n;
	size_t len;

	if (!path || !*path || !buf || buf_len < 2)
		return -EINVAL;

	fd = open(path, O_RDONLY | O_CLOEXEC);
	if (fd < 0)
		return -errno;

	n = read(fd, buf, buf_len - 1);
	if (n < 0) {
		int err = errno;
		close(fd);
		return -err;
	}
	close(fd);

	buf[n] = '\0';
	len = (size_t)n;
	while (len > 0 && isspace((unsigned char)buf[len - 1]))
		buf[--len] = '\0';
	return 0;
}

static void load_scale(struct lid_sensor *ls)
{
	char scale_path[300];
	char buf[64];
	char *endptr = NULL;
	double scale;
	int n;

	ls->deg_per_raw = 1.0;
	if (!ls->dev_path[0])
		return;

	n = snprintf(scale_path, sizeof(scale_path), "%s/in_angl_scale",
		     ls->dev_path);
	if (n < 0 || (size_t)n >= sizeof(scale_path))
		return;

	if (read_sysfs_str(scale_path, buf, sizeof(buf)) < 0)
		return;

	errno = 0;
	scale = strtod(buf, &endptr);
	if (errno == 0 && endptr != buf && isfinite(scale) && scale > 0.0)
		ls->deg_per_raw = scale * (180.0 / M_PI);
}

static int setup_device_paths(struct lid_sensor *ls, const char *dev_dir)
{
	int n;

	if (!dev_dir || !*dev_dir)
		return -EINVAL;

	n = snprintf(ls->dev_path, sizeof(ls->dev_path), "%s", dev_dir);
	if (n < 0 || (size_t)n >= sizeof(ls->dev_path))
		return -ENAMETOOLONG;

	n = snprintf(ls->raw_path, sizeof(ls->raw_path), "%s/in_angl_raw",
		     ls->dev_path);
	if (n < 0 || (size_t)n >= sizeof(ls->raw_path))
		return -ENAMETOOLONG;

	if (access(ls->raw_path, R_OK) != 0) {
		ls->dev_path[0] = '\0';
		ls->raw_path[0] = '\0';
		return -ENOENT;
	}

	load_scale(ls);
	ls->discovered = true;
	return 0;
}

int lid_sensor_init(struct lid_sensor *ls, const char *dev_cfg)
{
	DIR *dir;
	struct dirent *de;
	char fallback_dir[256] = "";
	int found_exact = 0;

	if (!ls)
		return -EINVAL;

	memset(ls, 0, sizeof(*ls));
	ls->deg_per_raw = 1.0;

	if (dev_cfg && *dev_cfg && strcmp(dev_cfg, "auto") != 0) {
		static const char suffix[] = "/in_angl_raw";
		size_t len = strlen(dev_cfg);
		size_t slen = sizeof(suffix) - 1;

		if (len > slen && strcmp(dev_cfg + len - slen, suffix) == 0) {
			char dir_buf[256];
			size_t dlen = len - slen;

			if (dlen >= sizeof(dir_buf))
				return -ENAMETOOLONG;
			memcpy(dir_buf, dev_cfg, dlen);
			dir_buf[dlen] = '\0';
			return setup_device_paths(ls, dir_buf);
		}
		return setup_device_paths(ls, dev_cfg);
	}

	dir = opendir("/sys/bus/iio/devices");
	if (!dir)
		return -errno;

	while ((de = readdir(dir)) != NULL) {
		char dev_dir[256];
		char name_path[300];
		char raw_path[300];
		char name[128];
		int n;

		if (strncmp(de->d_name, "iio:device", 10) != 0)
			continue;

		n = snprintf(dev_dir, sizeof(dev_dir), "/sys/bus/iio/devices/%s",
			     de->d_name);
		if (n < 0 || (size_t)n >= sizeof(dev_dir))
			continue;

		n = snprintf(raw_path, sizeof(raw_path), "%s/in_angl_raw", dev_dir);
		if (n < 0 || (size_t)n >= sizeof(raw_path))
			continue;
		if (access(raw_path, R_OK) != 0)
			continue;

		n = snprintf(name_path, sizeof(name_path), "%s/name", dev_dir);
		if (n < 0 || (size_t)n >= sizeof(name_path))
			continue;
		if (read_sysfs_str(name_path, name, sizeof(name)) < 0)
			continue;

		if (strcmp(name, "aop-sensors-las") == 0) {
			if (setup_device_paths(ls, dev_dir) == 0) {
				found_exact = 1;
				break;
			}
		} else if (!fallback_dir[0] &&
			   (strcasestr(name, "las") != NULL ||
			    strcasestr(name, "hinge") != NULL ||
			    strcasestr(name, "lid") != NULL)) {
			snprintf(fallback_dir, sizeof(fallback_dir), "%s", dev_dir);
		}
	}
	closedir(dir);

	if (found_exact)
		return 0;
	if (fallback_dir[0])
		return setup_device_paths(ls, fallback_dir);
	return -ENOENT;
}

void lid_sensor_reset(struct lid_sensor *ls)
{
	if (!ls)
		return;
	ls->initialized = false;
	ls->has_valid = false;
	ls->pending_count = 0;
	ls->next_poll_ms = 0;
}

int lid_sensor_read_deg(const struct lid_sensor *ls, float *angle_deg_out)
{
	char buf[64];
	char *endptr = NULL;
	double raw;
	int rc;

	if (!ls || !ls->discovered || !angle_deg_out)
		return -ENODEV;

	rc = read_sysfs_str(ls->raw_path, buf, sizeof(buf));
	if (rc < 0)
		return rc;

	errno = 0;
	raw = strtod(buf, &endptr);
	if (errno != 0 || endptr == buf || !isfinite(raw))
		return -EINVAL;

	*angle_deg_out = (float)(raw * ls->deg_per_raw);
	return 0;
}

float lid_sensor_start(struct lid_sensor *ls, const struct camerad_config *cfg)
{
	int64_t now_ms = monotonic_ms();
	float deg = 0.0f;
	int rc;

	if (!ls || !cfg)
		return cfg ? cfg->pitch_deg : 10.0f;

	ls->initialized = true;
	ls->pending_count = 0;

	if (!ls->discovered) {
		ls->has_valid = false;
		ls->smooth_pitch_deg = cfg->pitch_deg;
		ls->next_poll_ms = now_ms + LID_ERROR_RETRY_MS;
		return ls->smooth_pitch_deg;
	}

	rc = lid_sensor_read_deg(ls, &deg);
	if (rc == 0 && deg >= LID_MIN_VALID_DEG && deg <= LID_MAX_VALID_DEG) {
		ls->target_angle_deg = deg;
		ls->smooth_pitch_deg = camerad_lid_angle_to_pitch(
			deg, cfg->pitch_offset_deg);
		ls->has_valid = true;
		ls->next_poll_ms = now_ms + LID_POLL_MS;
		LOG_INFO("Desk View lid angle %.1f deg -> pitch %.1f deg",
			 deg, ls->smooth_pitch_deg);
	} else {
		ls->has_valid = false;
		ls->smooth_pitch_deg = cfg->pitch_deg;
		ls->next_poll_ms = now_ms + LID_ERROR_RETRY_MS;
		if (rc < 0)
			LOG_WARN("lid sensor read failed (%s), using static pitch %.1f deg",
				 strerror(-rc), cfg->pitch_deg);
		else
			LOG_WARN("lid angle %.1f deg out of [%.0f, %.0f], using static pitch %.1f deg",
				 deg, LID_MIN_VALID_DEG, LID_MAX_VALID_DEG,
				 cfg->pitch_deg);
	}

	return ls->smooth_pitch_deg;
}

float lid_sensor_step(struct lid_sensor *ls, const struct camerad_config *cfg)
{
	int64_t now_ms;

	if (!ls || !cfg)
		return cfg ? cfg->pitch_deg : 10.0f;

	if (!ls->initialized)
		return lid_sensor_start(ls, cfg);

	now_ms = monotonic_ms();
	if (ls->discovered && now_ms >= ls->next_poll_ms) {
		float raw_deg = 0.0f;
		int rc = lid_sensor_read_deg(ls, &raw_deg);

		if (rc < 0) {
			/* Transient ENODATA/EBUSY/ETIMEDOUT/EIO: hold last angle */
			ls->pending_count = 0;
			ls->next_poll_ms = now_ms + LID_ERROR_RETRY_MS;
		} else if (raw_deg < LID_MIN_VALID_DEG ||
			   raw_deg > LID_MAX_VALID_DEG) {
			ls->pending_count = 0;
			ls->next_poll_ms = now_ms + LID_POLL_MS;
		} else {
			ls->next_poll_ms = now_ms + LID_POLL_MS;
			if (!ls->has_valid) {
				ls->target_angle_deg = raw_deg;
				ls->has_valid = true;
				ls->pending_count = 0;
			} else {
				float delta = raw_deg - ls->target_angle_deg;
				float adelta = fabsf(delta);

				if (adelta >= 2.0f) {
					ls->target_angle_deg = raw_deg;
					ls->pending_count = 0;
				} else if (adelta >= 0.5f) {
					float prev_delta = ls->pending_raw_deg -
							   ls->target_angle_deg;
					if (ls->pending_count > 0 &&
					    prev_delta * delta > 0.0f) {
						ls->pending_count++;
						ls->pending_raw_deg = raw_deg;
						if (ls->pending_count >= 2) {
							ls->target_angle_deg = raw_deg;
							ls->pending_count = 0;
						}
					} else {
						ls->pending_raw_deg = raw_deg;
						ls->pending_count = 1;
					}
				} else {
					ls->pending_count = 0;
				}
			}
		}
	}

	if (ls->has_valid) {
		float target_pitch = camerad_lid_angle_to_pitch(
			ls->target_angle_deg, cfg->pitch_offset_deg);
		float err = target_pitch - ls->smooth_pitch_deg;

		if (fabsf(err) < LID_SNAP_EPS_DEG) {
			ls->smooth_pitch_deg = target_pitch;
		} else {
			ls->smooth_pitch_deg += LID_SMOOTH_ALPHA * err;
			if (fabsf(target_pitch - ls->smooth_pitch_deg) < LID_SNAP_EPS_DEG)
				ls->smooth_pitch_deg = target_pitch;
		}
	} else {
		ls->smooth_pitch_deg = cfg->pitch_deg;
	}

	return ls->smooth_pitch_deg;
}

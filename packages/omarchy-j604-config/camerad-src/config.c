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
#include <unistd.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static float clampf(float x, float lo, float hi)
{
	if (x < lo)
		return lo;
	if (x > hi)
		return hi;
	return x;
}

void camerad_config_defaults(struct camerad_config *cfg)
{
	memset(cfg, 0, sizeof(*cfg));
	snprintf(cfg->raw_dev, sizeof(cfg->raw_dev), "auto");
	snprintf(cfg->main_dev, sizeof(cfg->main_dev), "auto");
	snprintf(cfg->desk_dev, sizeof(cfg->desk_dev), "auto");
	snprintf(cfg->render_node, sizeof(cfg->render_node), "%s",
		 CAMERAD_DEFAULT_RENDER_NODE);
	snprintf(cfg->lid_sensor_dev, sizeof(cfg->lid_sensor_dev), "auto");
	snprintf(cfg->distortion_data, sizeof(cfg->distortion_data), "auto");

	/*
	 * Calibrated for J604 (M4 MacBook Pro 14) IMX958 122-deg ultra-wide
	 * equidistant fisheye sensor (3040x2880 active, optical center cy=1360)
	 * with dynamic lid-angle auto-tilt and illuminated lens-circle guard.
	 */
	cfg->auto_pitch = 1;
	cfg->pitch_deg = 10.0f;
	cfg->pitch_offset_deg = 0.0f;
	cfg->fov_deg = 122.0f;
	cfg->k1 = 0.0f;
	cfg->k2 = 0.0f;
	cfg->desk_near = 1.45f;
	cfg->desk_far = 3.25f;
	cfg->desk_width = 0.0f; /* 0 = auto 4/3 * (desk_far - desk_near) */
	cfg->desk_sharpen = 0.40f;
	cfg->desk_lift = 0.35f;
	cfg->desk_contrast = 0.12f;
	cfg->desk_chroma = 1.05f;
	cfg->main_fov_deg = 68.0f;
	cfg->main_pitch_deg = 0.0f;
	cfg->main_k1 = 0.0f;
	cfg->main_denoise = 0.65f;
	cfg->main_mctf_hw = 1;
	cfg->main_gamma = 1.0f;
	cfg->main_black_floor = 0.0f;
	cfg->force_cpu = 0;
}

static char *trim_ws(char *s)
{
	char *end;

	while (*s && isspace((unsigned char)*s))
		s++;
	end = s + strlen(s);
	while (end > s && isspace((unsigned char)end[-1]))
		*--end = '\0';
	return s;
}

int camerad_config_load(struct camerad_config *cfg, const char *path)
{
	FILE *fp;
	char line[512];
	int lineno = 0;

	camerad_config_defaults(cfg);
	if (!path || !*path)
		return 0;

	fp = fopen(path, "r");
	if (!fp) {
		if (errno == ENOENT)
			return 0;
		LOG_WARN("cannot open %s: %s (using defaults)", path,
			 strerror(errno));
		return -1;
	}

	while (fgets(line, sizeof(line), fp)) {
		char *p, *eq, *key, *val, *endptr;

		lineno++;
		p = strchr(line, '#');
		if (p)
			*p = '\0';
		p = trim_ws(line);
		if (!*p)
			continue;

		eq = strchr(p, '=');
		if (!eq) {
			LOG_WARN("%s:%d: ignoring malformed line", path, lineno);
			continue;
		}
		*eq = '\0';
		key = trim_ws(p);
		val = trim_ws(eq + 1);
		if (!*key || !*val)
			continue;

		if (strcmp(key, "raw_dev") == 0) {
			snprintf(cfg->raw_dev, sizeof(cfg->raw_dev), "%s", val);
		} else if (strcmp(key, "main_dev") == 0) {
			snprintf(cfg->main_dev, sizeof(cfg->main_dev), "%s", val);
		} else if (strcmp(key, "desk_dev") == 0) {
			snprintf(cfg->desk_dev, sizeof(cfg->desk_dev), "%s", val);
		} else if (strcmp(key, "render_node") == 0) {
			snprintf(cfg->render_node, sizeof(cfg->render_node),
				 "%s", val);
		} else if (strcmp(key, "lid_sensor_dev") == 0) {
			snprintf(cfg->lid_sensor_dev, sizeof(cfg->lid_sensor_dev),
				 "%s", val);
		} else if (strcmp(key, "distortion_data") == 0) {
			snprintf(cfg->distortion_data, sizeof(cfg->distortion_data),
				 "%s", val);
		} else if (strcmp(key, "auto_pitch") == 0) {
			cfg->auto_pitch = (atoi(val) != 0);
		} else if (strcmp(key, "pitch_deg") == 0) {
			float v = strtof(val, &endptr);
			if (endptr != val)
				cfg->pitch_deg = clampf(v, -30.0f, 45.0f);
		} else if (strcmp(key, "pitch_offset_deg") == 0) {
			float v = strtof(val, &endptr);
			if (endptr != val)
				cfg->pitch_offset_deg = clampf(v, -30.0f, 30.0f);
		} else if (strcmp(key, "fov_deg") == 0) {
			float v = strtof(val, &endptr);
			if (endptr != val)
				cfg->fov_deg = clampf(v, 60.0f, 150.0f);
		} else if (strcmp(key, "k1") == 0) {
			float v = strtof(val, &endptr);
			if (endptr != val)
				cfg->k1 = clampf(v, -0.50f, 0.50f);
		} else if (strcmp(key, "k2") == 0) {
			float v = strtof(val, &endptr);
			if (endptr != val)
				cfg->k2 = clampf(v, -0.20f, 0.20f);
		} else if (strcmp(key, "desk_near") == 0) {
			float v = strtof(val, &endptr);
			if (endptr != val)
				cfg->desk_near = clampf(v, 0.50f, 10.0f);
		} else if (strcmp(key, "desk_far") == 0) {
			float v = strtof(val, &endptr);
			if (endptr != val)
				cfg->desk_far = clampf(v, 0.80f, 20.0f);
		} else if (strcmp(key, "desk_width") == 0) {
			float v = strtof(val, &endptr);
			if (endptr != val)
				cfg->desk_width = clampf(v, 0.0f, 20.0f);
		} else if (strcmp(key, "desk_sharpen") == 0) {
			float v = strtof(val, &endptr);
			if (endptr != val)
				cfg->desk_sharpen = clampf(v, 0.0f, 1.5f);
		} else if (strcmp(key, "desk_lift") == 0) {
			float v = strtof(val, &endptr);
			if (endptr != val)
				cfg->desk_lift = clampf(v, 0.0f, 1.0f);
		} else if (strcmp(key, "desk_contrast") == 0) {
			float v = strtof(val, &endptr);
			if (endptr != val)
				cfg->desk_contrast = clampf(v, 0.0f, 0.6f);
		} else if (strcmp(key, "desk_chroma") == 0) {
			float v = strtof(val, &endptr);
			if (endptr != val)
				cfg->desk_chroma = clampf(v, 0.5f, 1.6f);
		} else if (strcmp(key, "main_fov_deg") == 0) {
			float v = strtof(val, &endptr);
			if (endptr != val) {
				if (v < 1.0f)
					cfg->main_fov_deg = 0.0f;
				else
					cfg->main_fov_deg = clampf(v, 45.0f, 105.0f);
			}
		} else if (strcmp(key, "main_pitch_deg") == 0) {
			float v = strtof(val, &endptr);
			if (endptr != val)
				cfg->main_pitch_deg = clampf(v, -20.0f, 20.0f);
		} else if (strcmp(key, "main_k1") == 0) {
			float v = strtof(val, &endptr);
			if (endptr != val)
				cfg->main_k1 = clampf(v, -0.35f, 0.35f);
		} else if (strcmp(key, "main_denoise") == 0) {
			float v = strtof(val, &endptr);
			if (endptr != val)
				cfg->main_denoise = clampf(v, 0.0f, 0.85f);
		} else if (strcmp(key, "main_mctf_hw") == 0) {
			cfg->main_mctf_hw = (atoi(val) != 0) ? 1 : 0;
		} else if (strcmp(key, "main_gamma") == 0) {
			float v = strtof(val, &endptr);
			if (endptr != val)
				cfg->main_gamma = clampf(v, 0.70f, 1.60f);
		} else if (strcmp(key, "main_black_floor") == 0) {
			float v = strtof(val, &endptr);
			if (endptr != val)
				cfg->main_black_floor = clampf(v, 0.00f, 0.12f);
		} else if (strcmp(key, "force_cpu") == 0) {
			cfg->force_cpu = (atoi(val) != 0);
		} else {
			LOG_WARN("%s:%d: unknown key '%s'", path, lineno, key);
		}
	}
	fclose(fp);

	if (cfg->desk_far <= cfg->desk_near + 0.1f)
		cfg->desk_far = cfg->desk_near + 1.0f;

	return 0;
}

static void read_le(const uint8_t *buf, size_t off, void *dst, size_t n)
{
	memcpy(dst, buf + off, n);
}

/*
 * Parse Apple H17 ISP factory radial distortion calibration blob (opcode
 * 0x7002, 4376 bytes, exposed read-only via apple-isp distortion_data sysfs).
 *
 * Known offsets (ver 0xc306):
 *   +0x0010 (u32):    version (0xc306)
 *   +0x0014 (f64):    fx_mm
 *   +0x001c (f64):    fy_mm
 *   +0x0024 (f64):    cx_mm (optical center offset from sensor center)
 *   +0x002c (f64):    cy_mm
 *   +0x0044 (f64[8]): fwd_poly[0..7] (even radial polynomial in r_u^2 mm^2)
 *   +0x019c (f64):    ref_radius_mm (lens image-circle radius)
 *   +0x06f0 (f64):    pitch_mm (sensor pixel pitch in mm/px)
 *   +0x0880 (u32[2]): active_w, active_h (populated after CONFIG_SELECT)
 *   +0x0890 (f32[2]): cx_px, cy_px (populated after CONFIG_SELECT)
 */
int camerad_parse_distortion_blob(struct isp_lens_calib *cal,
				  const uint8_t *raw, size_t len)
{
	struct isp_lens_calib tmp;
	double cx_mm = 0.0, cy_mm = 0.0;

	if (!cal || !raw)
		return -EINVAL;
	memset(cal, 0, sizeof(*cal));
	if (len < 0x0898u)
		return -EINVAL;

	memset(&tmp, 0, sizeof(tmp));
	read_le(raw, 0x0010u, &tmp.version, sizeof(tmp.version));
	read_le(raw, 0x0014u, &tmp.fx_mm, sizeof(tmp.fx_mm));
	read_le(raw, 0x001cu, &tmp.fy_mm, sizeof(tmp.fy_mm));
	read_le(raw, 0x0024u, &cx_mm, sizeof(cx_mm));
	read_le(raw, 0x002cu, &cy_mm, sizeof(cy_mm));
	read_le(raw, 0x0044u, tmp.fwd_poly, sizeof(tmp.fwd_poly));
	read_le(raw, 0x019cu, &tmp.ref_radius_mm, sizeof(tmp.ref_radius_mm));
	read_le(raw, 0x06f0u, &tmp.pitch_mm, sizeof(tmp.pitch_mm));
	read_le(raw, 0x0880u, &tmp.active_w, sizeof(tmp.active_w));
	read_le(raw, 0x0884u, &tmp.active_h, sizeof(tmp.active_h));
	read_le(raw, 0x0890u, &tmp.cx_px, sizeof(tmp.cx_px));
	read_le(raw, 0x0894u, &tmp.cy_px, sizeof(tmp.cy_px));

	if (tmp.version != 0xc306u)
		return -EPROTONOSUPPORT;

	/*
	 * Probe-time firmware blobs populate optical constants but leave the
	 * per-config pixel coordinates (+0x880/+0x890) unset. Derive exact
	 * 3040x2880 active-array pixel coordinates from cx_mm/cy_mm/pitch_mm.
	 */
	if ((tmp.active_w < 640u || tmp.active_w > 16384u ||
	     tmp.active_h < 480u || tmp.active_h > 16384u ||
	     !isfinite(tmp.cx_px) || !isfinite(tmp.cy_px) ||
	     tmp.cx_px <= 0.0f || tmp.cx_px >= (float)tmp.active_w ||
	     tmp.cy_px <= 0.0f || tmp.cy_px >= (float)tmp.active_h) &&
	    isfinite(cx_mm) && isfinite(cy_mm) &&
	    isfinite(tmp.pitch_mm) && tmp.pitch_mm > 1e-6 && tmp.pitch_mm < 0.1) {
		tmp.active_w = 3040u;
		tmp.active_h = 2880u;
		tmp.cx_px = (float)((double)(tmp.active_w / 2u - 1u) + cx_mm / tmp.pitch_mm);
		tmp.cy_px = (float)((double)(tmp.active_h / 2u + 71u) + cy_mm / tmp.pitch_mm);
	}

	if (!isfinite(tmp.ref_radius_mm) ||
	    tmp.ref_radius_mm < 0.5 || tmp.ref_radius_mm > 5.0)
		tmp.ref_radius_mm = 1.35;

	if (!isfinite(tmp.fx_mm) || tmp.fx_mm <= 0.1 || tmp.fx_mm >= 100.0 ||
	    !isfinite(tmp.fy_mm) || tmp.fy_mm <= 0.1 || tmp.fy_mm >= 100.0 ||
	    !isfinite(tmp.pitch_mm) || tmp.pitch_mm <= 1e-6 || tmp.pitch_mm >= 0.1 ||
	    tmp.active_w < 640u || tmp.active_w > 16384u ||
	    tmp.active_h < 480u || tmp.active_h > 16384u ||
	    !isfinite(tmp.cx_px) || tmp.cx_px <= 0.0f || tmp.cx_px >= (float)tmp.active_w ||
	    !isfinite(tmp.cy_px) || tmp.cy_px <= 0.0f || tmp.cy_px >= (float)tmp.active_h)
		return -EINVAL;

	for (int i = 0; i < 8; i++) {
		if (!isfinite(tmp.fwd_poly[i]))
			return -EINVAL;
	}

	tmp.valid = true;
	*cal = tmp;
	return 0;
}

static int discover_distortion_sysfs(char *out, size_t out_len)
{
	DIR *dir = opendir("/sys/bus/platform/drivers/apple-isp");
	struct dirent *de;

	if (dir) {
		while ((de = readdir(dir)) != NULL) {
			char cand[512];

			if (de->d_name[0] == '.')
				continue;
			snprintf(cand, sizeof(cand),
				 "/sys/bus/platform/drivers/apple-isp/%s/distortion_data",
				 de->d_name);
			if (access(cand, R_OK) == 0) {
				snprintf(out, out_len, "%s", cand);
				closedir(dir);
				return 0;
			}
		}
		closedir(dir);
	}

	if (access("/sys/devices/platform/soc/48c000000.isp/distortion_data", R_OK) == 0) {
		snprintf(out, out_len,
			 "/sys/devices/platform/soc/48c000000.isp/distortion_data");
		return 0;
	}
	return -ENOENT;
}

int camerad_load_lens_calib(struct isp_lens_calib *cal, const char *path_cfg)
{
	char path[512];
	uint8_t raw[0x1118];
	size_t total = 0;
	int fd;

	if (!cal)
		return -EINVAL;
	memset(cal, 0, sizeof(*cal));

	if (!path_cfg || !*path_cfg ||
	    strcmp(path_cfg, "none") == 0 || strcmp(path_cfg, "off") == 0)
		return 0;

	if (strcmp(path_cfg, "auto") == 0) {
		if (discover_distortion_sysfs(path, sizeof(path)) < 0)
			return -ENOENT;
	} else {
		snprintf(path, sizeof(path), "%s", path_cfg);
	}

	fd = open(path, O_RDONLY | O_CLOEXEC);
	if (fd < 0)
		return -errno;

	while (total < sizeof(raw)) {
		ssize_t r = read(fd, raw + total, sizeof(raw) - total);

		if (r < 0) {
			if (errno == EINTR)
				continue;
			close(fd);
			return -errno;
		}
		if (r == 0)
			break;
		total += (size_t)r;
	}
	close(fd);

	return camerad_parse_distortion_blob(cal, raw, total);
}

static bool main_factory_ray_valid(const struct camerad_geom *g,
				   float u, float v, float max_r_px)
{
	float aspect = (float)MAIN_OUT_WIDTH / (float)MAIN_OUT_HEIGHT;
	float rx = (u - 0.5f) * 2.0f;
	float ry = (v - 0.5f) * 2.0f / aspect;
	float rz = g->main_f_rect;
	float ry2 = g->main_cos_p * ry - g->main_sin_p * rz;
	float rz2 = g->main_sin_p * ry + g->main_cos_p * rz;

	if (rz2 <= 1e-4f)
		return false;

	double dx_mm = (double)g->main_fx_mm * ((double)rx / (double)rz2);
	double dy_mm = (double)g->main_fy_mm * ((double)ry2 / (double)rz2);
	double r2 = dx_mm * dx_mm + dy_mm * dy_mm;
	double p = (double)g->main_fwd_poly[7];
	for (int k = 6; k >= 0; k--)
		p = p * r2 + (double)g->main_fwd_poly[k];
	double sc = 1.0 + 0.01 * p;
	double off_x = (dx_mm * sc) / (double)g->main_pitch_mm;
	double off_y = (dy_mm * sc) / (double)g->main_pitch_mm;
	double sx = (double)g->main_cx + off_x;
	double sy = (double)g->main_cy + off_y;

	if (hypot(off_x, off_y) > (double)max_r_px)
		return false;
	if (sx < (double)g->main_win_x0 + 2.0 ||
	    sx > (double)(g->main_win_x0 + g->main_win_w) - 2.0 ||
	    sy < (double)g->main_win_y0 + 2.0 ||
	    sy > (double)(g->main_win_y0 + g->main_win_h) - 2.0)
		return false;
	return true;
}

static bool main_factory_bounds_ok(const struct camerad_geom *g, float max_r_px)
{
	float aspect = (float)MAIN_OUT_WIDTH / (float)MAIN_OUT_HEIGHT;

	for (int i = 0; i <= 16; i++) {
		float t = (float)i / 16.0f;
		if (!main_factory_ray_valid(g, t, 0.0f, max_r_px) ||
		    !main_factory_ray_valid(g, t, 1.0f, max_r_px) ||
		    !main_factory_ray_valid(g, 0.0f, t, max_r_px) ||
		    !main_factory_ray_valid(g, 1.0f, t, max_r_px))
			return false;
	}

	/* Verify radial monotonicity along all 4 corner rays (no poly fold-back) */
	static const float corners[4][2] = {
		{ 0.0f, 0.0f }, { 1.0f, 0.0f },
		{ 0.0f, 1.0f }, { 1.0f, 1.0f },
	};
	for (int c = 0; c < 4; c++) {
		float rx = (corners[c][0] - 0.5f) * 2.0f;
		float ry = (corners[c][1] - 0.5f) * 2.0f / aspect;
		float rz = g->main_f_rect;
		float ry2 = g->main_cos_p * ry - g->main_sin_p * rz;
		float rz2 = g->main_sin_p * ry + g->main_cos_p * rz;
		if (rz2 <= 1e-4f)
			return false;
		double tx = (double)g->main_fx_mm * ((double)rx / (double)rz2);
		double ty = (double)g->main_fy_mm * ((double)ry2 / (double)rz2);
		double prev_r = -1.0;

		for (int s = 1; s <= 32; s++) {
			double frac = (double)s / 32.0;
			double dx = frac * tx;
			double dy = frac * ty;
			double r2 = dx * dx + dy * dy;
			double p = (double)g->main_fwd_poly[7];
			for (int k = 6; k >= 0; k--)
				p = p * r2 + (double)g->main_fwd_poly[k];
			double sc = 1.0 + 0.01 * p;
			double r_px = hypot(dx * sc, dy * sc) / (double)g->main_pitch_mm;
			if (sc <= 0.0 || r_px <= prev_r)
				return false;
			prev_r = r_px;
		}
	}
	return true;
}

float camerad_lid_angle_to_pitch(float lid_angle_deg, float pitch_offset_deg)
{
	return clampf((lid_angle_deg - 90.0f) + pitch_offset_deg, -15.0f, 32.0f);
}

static bool desk_bounds_in_sensor(const struct camerad_geom *g)
{
	static const float pts[][2] = {
		{ 0.0f, 0.0f }, { 0.25f, 0.0f }, { 0.5f, 0.0f },
		{ 0.75f, 0.0f }, { 1.0f, 0.0f },
		{ 0.0f, 0.5f }, { 0.5f, 0.5f }, { 1.0f, 0.5f },
		{ 0.0f, 1.0f }, { 0.5f, 1.0f }, { 1.0f, 1.0f },
	};

	for (size_t i = 0; i < sizeof(pts) / sizeof(pts[0]); i++) {
		float su = 0.0f, sv = 0.0f, r_norm = 0.0f;

		if (!camerad_desk_map_uv_r(g, pts[i][0], pts[i][1],
					   &su, &sv, &r_norm))
			return false;
		if (su < 0.01f || su > 0.99f || sv < 0.01f || sv > 0.99f)
			return false;
		if (r_norm > 0.908f)
			return false;
	}
	return true;
}

void camerad_compute_geom(const struct camerad_config *cfg,
			  uint32_t src_w, uint32_t src_h,
			  struct camerad_geom *g)
{
	double ws = (double)src_w;
	double hs = (double)src_h;
	double half_fov_rad = 0.5 * (double)cfg->fov_deg * (M_PI / 180.0);
	double pitch_rad = (double)cfg->pitch_deg * (M_PI / 180.0);
	double main_pitch_rad = (double)cfg->main_pitch_deg * (M_PI / 180.0);
	double desk_w;

	memset(g, 0, sizeof(*g));
	g->src_w = src_w;
	g->src_h = src_h;
	g->cx = (float)(ws * 0.5);
	g->cy = (src_w == 3040u && src_h == 2880u)
		? 1360.0f
		: (float)(hs * (1360.0 / 2880.0));
	g->f_px = (float)((0.5 * ws) / half_fov_rad);
	g->k1 = cfg->k1;
	g->k2 = cfg->k2;

	g->cos_a = (float)cos(pitch_rad);
	g->sin_a = (float)sin(pitch_rad);

	g->desk_near = cfg->desk_near;
	g->desk_far = cfg->desk_far;
	if (cfg->desk_width > 0.05f) {
		desk_w = (double)cfg->desk_width;
	} else {
		double aspect = (double)DESK_OUT_WIDTH / (double)DESK_OUT_HEIGHT;
		desk_w = aspect * ((double)cfg->desk_far - (double)cfg->desk_near);
	}
	g->desk_width = (float)desk_w;
	g->desk_sharpen = cfg->desk_sharpen;
	g->desk_lift = cfg->desk_lift;
	g->desk_contrast = cfg->desk_contrast;
	g->desk_chroma = cfg->desk_chroma;
	g->main_fov_deg = cfg->main_fov_deg;
	if (cfg->main_fov_deg >= 1.0f) {
		double main_half_fov_rad = (double)cfg->main_fov_deg * (M_PI / 360.0);
		g->main_f_rect = (float)(1.0 / tan(main_half_fov_rad));
	} else {
		g->main_f_rect = 0.0f;
	}
	g->main_cos_p = (float)cos(main_pitch_rad);
	g->main_sin_p = (float)sin(main_pitch_rad);
	g->main_k1 = cfg->main_k1;
	g->main_denoise = cfg->main_denoise;
	g->main_gamma = cfg->main_gamma;
	g->main_black_floor = cfg->main_black_floor;

	/*
	 * Sensor intrinsics and active window for Main Camera rectilinear
	 * projection:
	 * - Full 3040x2880 sensor: map sensor pixels directly to [0, 1]^2.
	 * - 1920x1080 fallback (preset0): map full-sensor coordinates into
	 *   vertically centered preset0 crop window [176..2864] x [684..2196].
	 * - Other fallback streams (e.g. 2688x2688): use stream intrinsics.
	 */
	if (src_w == 3040u && src_h == 2880u) {
		g->main_cx = g->cx;
		g->main_cy = g->cy;
		g->main_f_px = g->f_px;
		g->main_win_x0 = 0.0f;
		g->main_win_y0 = 0.0f;
		g->main_win_w = 3040.0f;
		g->main_win_h = 2880.0f;
	} else if (src_w == 1920u && src_h == 1080u) {
		g->main_cx = 1520.0f;
		g->main_cy = 1360.0f;
		g->main_f_px = (float)(1520.0 / half_fov_rad);
		g->main_win_x0 = 176.0f;
		g->main_win_y0 = 684.0f;
		g->main_win_w = 2688.0f;
		g->main_win_h = 1512.0f;
	} else {
		g->main_cx = g->cx;
		g->main_cy = g->cy;
		g->main_f_px = g->f_px;
		g->main_win_x0 = 0.0f;
		g->main_win_y0 = 0.0f;
		g->main_win_w = (float)src_w;
		g->main_win_h = (float)src_h;
	}

	/*
	 * When factory 0x7002 lens calibration is available (ver 0xc306) and
	 * rectilinear Main Camera projection is enabled on the IMX958 sensor
	 * array, use the exact 8-term factory radial polynomial + optical center
	 * instead of the equidistant fisheye approximation.
	 */
	if (g->main_f_rect > 0.0f && cfg->calib.valid &&
	    ((src_w == cfg->calib.active_w && src_h == cfg->calib.active_h) ||
	     (src_w == 1920u && src_h == 1080u &&
	      cfg->calib.active_w == 3040u && cfg->calib.active_h == 2880u))) {
		float max_r_px = (float)((cfg->calib.ref_radius_mm * 0.98) /
					 cfg->calib.pitch_mm);
		struct camerad_geom probe = *g;

		probe.main_use_factory = true;
		probe.main_cx = cfg->calib.cx_px;
		probe.main_cy = cfg->calib.cy_px;
		probe.main_fx_mm = (float)cfg->calib.fx_mm;
		probe.main_fy_mm = (float)cfg->calib.fy_mm;
		probe.main_pitch_mm = (float)cfg->calib.pitch_mm;
		for (int i = 0; i < 8; i++)
			probe.main_fwd_poly[i] = (float)cfg->calib.fwd_poly[i];

		if (main_factory_bounds_ok(&probe, max_r_px)) {
			*g = probe;
		} else {
			/* Clamp widest FOV cleanly inside the monotonic image circle */
			float lo = probe.main_f_rect;
			float hi = (lo < 4.0f) ? 4.0f : (lo * 2.0f);
			struct camerad_geom test = probe;

			test.main_f_rect = hi;
			if (main_factory_bounds_ok(&test, max_r_px)) {
				for (int iter = 0; iter < 20; iter++) {
					float mid = 0.5f * (lo + hi);
					test.main_f_rect = mid;
					if (main_factory_bounds_ok(&test, max_r_px))
						hi = mid;
					else
						lo = mid;
				}
				probe.main_f_rect = hi;
				*g = probe;
			}
		}
	}

	/*
	 * Auto-framing: keep all 11 desk boundary points strictly inside both
	 * [0.01, 0.99]^2 and the illuminated lens circle (r_norm <= 0.908).
	 * If cfg->desk_near..desk_far already fits, keep exact; when tilted
	 * back further, slide [near, far] outward preserving (far - near) and
	 * desk_width so 1:1 physical aspect has zero black lens-barrel corners.
	 */
	if (!desk_bounds_in_sensor(g)) {
		float depth = cfg->desk_far - cfg->desk_near;
		float lo = cfg->desk_near;
		float hi = (lo < 12.0f) ? 12.0f : lo;
		struct camerad_geom probe = *g;

		probe.desk_near = hi;
		probe.desk_far = hi + depth;
		if (desk_bounds_in_sensor(&probe)) {
			for (int iter = 0; iter < 20; iter++) {
				float mid = 0.5f * (lo + hi);
				probe.desk_near = mid;
				probe.desk_far = mid + depth;
				if (desk_bounds_in_sensor(&probe))
					hi = mid;
				else
					lo = mid;
			}
			g->desk_near = hi;
			g->desk_far = hi + depth;
		}
	}

	/*
	 * Main camera crop window inside the active raw stream:
	 * - Full 3040x2880 IMX958 sensor: matches vertically centered preset0
	 *   (176, 684, 2688, 1512) so Main Camera legacy crop matches ISP preset0.
	 * - 16:9 stream (e.g. 1920x1080): full frame [0, 1] x [0, 1].
	 * - Other (e.g. 2688x2688 or 1552x1552 fallback): centered 16:9 crop.
	 */
	if (src_w == 3040u && src_h == 2880u) {
		g->main_crop_x0 = 176.0f / 3040.0f;
		g->main_crop_y0 = 684.0f / 2880.0f;
		g->main_crop_w = 2688.0f / 3040.0f;
		g->main_crop_h = 1512.0f / 2880.0f;
	} else {
		double src_aspect = ws / hs;
		double target_aspect = (double)MAIN_OUT_WIDTH / (double)MAIN_OUT_HEIGHT;
		if (fabs(src_aspect - target_aspect) < 0.02) {
			g->main_crop_x0 = 0.0f;
			g->main_crop_y0 = 0.0f;
			g->main_crop_w = 1.0f;
			g->main_crop_h = 1.0f;
		} else if (src_aspect < target_aspect) {
			double frac_h = src_aspect / target_aspect;
			g->main_crop_x0 = 0.0f;
			g->main_crop_w = 1.0f;
			g->main_crop_y0 = (float)(0.5 * (1.0 - frac_h));
			g->main_crop_h = (float)frac_h;
		} else {
			double frac_w = target_aspect / src_aspect;
			g->main_crop_y0 = 0.0f;
			g->main_crop_h = 1.0f;
			g->main_crop_x0 = (float)(0.5 * (1.0 - frac_w));
			g->main_crop_w = (float)frac_w;
		}
	}
}

/*
 * Map normalized Desk View output coords (u, v) in [0, 1]^2 (180-deg
 * user-facing top-down projection: u=0 user's left -> u=1 user's right,
 * v=0 keyboard/near -> v=1 hands/far; non-mirrored, text right-side up)
 * to normalized source sensor coords (src_u, src_v) using the J604
 * equidistant fisheye model r(theta) = f_px * theta * (1 + k1 * theta^2).
 * Returns normalized sensor radius r_norm = r_px / (0.5 * src_w) in r_norm_out.
 */
bool camerad_desk_map_uv_r(const struct camerad_geom *g, float u, float v,
			   float *src_u, float *src_v, float *r_norm_out)
{
	float xw = (0.5f - u) * g->desk_width;
	float yw = 1.0f;
	float zw = (1.0f - v) * g->desk_near + v * g->desk_far;

	float xc = xw;
	float yc = g->cos_a * yw + g->sin_a * zw;
	float zc = -g->sin_a * yw + g->cos_a * zw;
	if (zc <= 1e-4f)
		return false;

	float r_xy = hypotf(xc, yc);
	float theta = atan2f(r_xy, zc);
	float r_px = g->f_px * theta * (1.0f + g->k1 * theta * theta);
	if (r_px < 0.0f)
		return false;

	float sx = g->cx + (r_xy > 1e-6f ? r_px * (xc / r_xy) : 0.0f);
	float sy = g->cy + (r_xy > 1e-6f ? r_px * (yc / r_xy) : 0.0f);

	float su = sx / (float)g->src_w;
	float sv = sy / (float)g->src_h;
	if (su < 0.0f || su > 1.0f || sv < 0.0f || sv > 1.0f)
		return false;

	*src_u = su;
	*src_v = sv;
	if (r_norm_out)
		*r_norm_out = r_px / (0.5f * (float)g->src_w);
	return true;
}

bool camerad_desk_map_uv(const struct camerad_geom *g, float u, float v,
			 float *src_u, float *src_v)
{
	return camerad_desk_map_uv_r(g, u, v, src_u, src_v, NULL);
}

/*
 * Map normalized Main Camera output coords (u, v) in [0, 1]^2 to normalized
 * source sensor coords (src_u, src_v).
 *
 * When g->main_f_rect > 0.0f, projects each output pinhole ray through the
 * IMX958 equidistant fisheye lens model (exact rectilinear dewarping).
 * Otherwise falls back to the legacy active crop window + main_k1 trim.
 */
bool camerad_main_map_uv(const struct camerad_geom *g, float u, float v,
			 float *src_u, float *src_v)
{
	float aspect = (float)MAIN_OUT_WIDTH / (float)MAIN_OUT_HEIGHT;

	if (g->main_f_rect > 0.0f) {
		float rx = (u - 0.5f) * 2.0f;
		float ry = (v - 0.5f) * 2.0f / aspect;
		float rz = g->main_f_rect;
		float ry2 = g->main_cos_p * ry - g->main_sin_p * rz;
		float rz2 = g->main_sin_p * ry + g->main_cos_p * rz;
		float sx, sy;

		if (rz2 <= 1e-4f)
			return false;

		if (g->main_use_factory) {
			float dx_mm = g->main_fx_mm * (rx / rz2);
			float dy_mm = g->main_fy_mm * (ry2 / rz2);
			float r2 = dx_mm * dx_mm + dy_mm * dy_mm;
			float p = g->main_fwd_poly[7];

			for (int k = 6; k >= 0; k--)
				p = p * r2 + g->main_fwd_poly[k];
			float sc = 1.0f + 0.01f * p;
			if (sc <= 0.0f)
				return false;
			sx = g->main_cx + (dx_mm * sc) / g->main_pitch_mm;
			sy = g->main_cy + (dy_mm * sc) / g->main_pitch_mm;
		} else {
			float r_xy = hypotf(rx, ry2);
			float theta = atan2f(r_xy, rz2);
			float t2 = theta * theta;
			float r_px = g->main_f_px * theta *
				     (1.0f + g->k1 * t2 + g->k2 * t2 * t2);
			if (r_px < 0.0f)
				return false;

			float sc = (r_xy > 1e-6f) ? (r_px / r_xy) : 0.0f;
			sx = g->main_cx + rx * sc;
			sy = g->main_cy + ry2 * sc;
		}

		float su = (sx - g->main_win_x0) / g->main_win_w;
		float sv = (sy - g->main_win_y0) / g->main_win_h;
		if (su < 0.0f || su > 1.0f || sv < 0.0f || sv > 1.0f)
			return false;

		*src_u = su;
		*src_v = sv;
		return true;
	}

	float nx = (u - 0.5f) * 2.0f;
	float ny = (v - 0.5f) * 2.0f;

	/* Normalize radius so corners have r^2 = 1.0 while preserving aspect */
	float inv_diag = 1.0f / sqrtf(aspect * aspect + 1.0f);
	float ax = nx * aspect * inv_diag;
	float ay = ny * inv_diag;
	float r2 = ax * ax + ay * ay;
	float scale = 1.0f + g->main_k1 * r2;

	float du = 0.5f + 0.5f * nx * scale;
	float dv = 0.5f + 0.5f * ny * scale;

	float su = g->main_crop_x0 + du * g->main_crop_w;
	float sv = g->main_crop_y0 + dv * g->main_crop_h;
	if (su < 0.0f || su > 1.0f || sv < 0.0f || sv > 1.0f)
		return false;

	*src_u = su;
	*src_v = sv;
	return true;
}

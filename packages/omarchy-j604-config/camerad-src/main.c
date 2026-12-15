/* SPDX-License-Identifier: MIT */
#define _GNU_SOURCE
#include "camerad.h"

#include <errno.h>
#include <math.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif
#include <poll.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/signalfd.h>
#include <time.h>
#include <unistd.h>

static uint64_t mono_now_ns(void)
{
	struct timespec ts;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (uint64_t)ts.tv_sec * 1000000000ULL + (uint64_t)ts.tv_nsec;
}

static void resolve_devices(const struct camerad_config *cfg,
			    char *raw_path, size_t raw_len,
			    char *main_path, size_t main_len,
			    char *desk_path, size_t desk_len)
{
	if (strcmp(cfg->raw_dev, "auto") == 0)
		v4l2_discover_raw_isp(raw_path, raw_len);
	else
		snprintf(raw_path, raw_len, "%s", cfg->raw_dev);

	if (strcmp(cfg->main_dev, "auto") == 0)
		v4l2_discover_loopback("MacBook Pro Camera", "/dev/video20",
				       main_path, main_len);
	else
		snprintf(main_path, main_len, "%s", cfg->main_dev);

	if (strcmp(cfg->desk_dev, "auto") == 0)
		v4l2_discover_loopback("Desk View Camera", "/dev/video21",
				       desk_path, desk_len);
	else
		snprintf(desk_path, desk_len, "%s", cfg->desk_dev);
}

static int wait_for_node(const char *path, int timeout_ms)
{
	int waited = 0;

	while (waited < timeout_ms) {
		if (access(path, R_OK | W_OK) == 0)
			return 0;
		usleep(100000);
		waited += 100;
	}
	return access(path, R_OK | W_OK) == 0 ? 0 : -ENOENT;
}

static void update_geom_if_needed(const struct camerad_config *cfg,
				  float active_pitch_deg,
				  uint32_t src_w, uint32_t src_h,
				  struct camerad_geom *geom,
				  float *geom_pitch_deg,
				  bool *geom_dirty)
{
	if (src_w == 0 || src_h == 0)
		return;
	if (!*geom_dirty && *geom_pitch_deg == active_pitch_deg)
		return;

	struct camerad_config eff = *cfg;
	eff.pitch_deg = active_pitch_deg;
	camerad_compute_geom(&eff, src_w, src_h, geom);
	*geom_pitch_deg = active_pitch_deg;
	*geom_dirty = false;
}

static void draw_sensor_disc(uint8_t *img, uint32_t w, uint32_t h,
			     double cx, double cy, double radius)
{
	int x0 = (int)floor(cx - radius - 1.0);
	int x1 = (int)ceil(cx + radius + 1.0);
	int y0 = (int)floor(cy - radius - 1.0);
	int y1 = (int)ceil(cy + radius + 1.0);

	if (x0 < 0) x0 = 0;
	if (y0 < 0) y0 = 0;
	if (x1 >= (int)w) x1 = (int)w - 1;
	if (y1 >= (int)h) y1 = (int)h - 1;

	for (int y = y0; y <= y1; y++) {
		for (int x = x0; x <= x1; x++) {
			double dx = ((double)x + 0.5) - cx;
			double dy = ((double)y + 0.5) - cy;
			if (dx * dx + dy * dy <= radius * radius)
				img[(size_t)y * w + (size_t)x] = 235;
		}
	}
}

static void draw_desk_segment_3d(uint8_t *img, uint32_t sw, uint32_t sh,
				 const struct camerad_geom *g,
				 double x0, double z0, double x1, double z1)
{
	const int steps = 80;

	for (int s = 0; s <= steps; s++) {
		double t = (double)s / (double)steps;
		double xw = x0 + (x1 - x0) * t;
		double yw = 1.0;
		double zw = z0 + (z1 - z0) * t;
		double xc = xw;
		double yc = (double)g->cos_a * yw + (double)g->sin_a * zw;
		double zc = -(double)g->sin_a * yw + (double)g->cos_a * zw;
		double r_xy, theta, r_px, sx, sy;

		if (zc <= 1e-4)
			continue;
		r_xy = hypot(xc, yc);
		theta = atan2(r_xy, zc);
		r_px = (double)g->f_px * theta *
		       (1.0 + (double)g->k1 * theta * theta);
		sx = (double)g->cx + (r_xy > 1e-6 ? r_px * (xc / r_xy) : 0.0);
		sy = (double)g->cy + (r_xy > 1e-6 ? r_px * (yc / r_xy) : 0.0);
		draw_sensor_disc(img, sw, sh, sx, sy, 6.0);
	}
}

static uint8_t sample_out_y(const uint8_t *buf, float u, float v)
{
	uint32_t x = (uint32_t)lroundf(u * (float)DESK_OUT_WIDTH);
	uint32_t y = (uint32_t)lroundf(v * (float)DESK_OUT_HEIGHT);

	if (x >= DESK_OUT_WIDTH)
		x = DESK_OUT_WIDTH - 1u;
	if (y >= DESK_OUT_HEIGHT)
		y = DESK_OUT_HEIGHT - 1u;
	return buf[(size_t)y * DESK_OUT_WIDTH + x];
}

static int run_self_test(const struct camerad_config *cfg)
{
	struct camerad_geom g;
	struct cpu_pipe *cp;
	uint8_t *src = NULL;
	uint8_t *main_buf = NULL;
	uint8_t *desk_buf = NULL;
	const uint32_t sw = 3040u, sh = 2880u;
	size_t y_sz = (size_t)sw * sh;
	size_t uv_sz = y_sz / 2u;
	size_t src_sz = y_sz + uv_sz;
	size_t main_sz = (size_t)MAIN_OUT_WIDTH * MAIN_OUT_HEIGHT * 3u / 2u;
	size_t desk_sz = (size_t)DESK_OUT_WIDTH * DESK_OUT_HEIGHT * 3u / 2u;
	static const float lid_angles[] = {
		75.0f, 85.0f, 95.0f, 100.0f, 105.0f,
		110.0f, 115.0f, 120.0f, 125.0f, 135.0f,
	};
	static const float pts[][2] = {
		{ 0.0f, 0.0f }, { 0.25f, 0.0f }, { 0.5f, 0.0f },
		{ 0.75f, 0.0f }, { 1.0f, 0.0f },
		{ 0.0f, 0.5f }, { 0.5f, 0.5f }, { 1.0f, 0.5f },
		{ 0.0f, 1.0f }, { 0.5f, 1.0f }, { 1.0f, 1.0f },
	};
	int total_oob = 0;
	float global_max_rnorm = 0.0f;
	float lid115_near = 0.0f, lid115_far = 0.0f;
	float lid115_ymin = 0.0f, lid115_ymax = 0.0f;

	/* Verify 0 OOB boundary points & circular r_norm <= 0.908 across 75..135 deg */
	for (size_t a = 0; a < sizeof(lid_angles) / sizeof(lid_angles[0]); a++) {
		struct camerad_config lcfg = *cfg;
		struct camerad_geom lg;
		int oob = 0;
		float max_rn = 0.0f;
		float min_sy = (float)sh, max_sy = 0.0f;

		lcfg.pitch_deg = camerad_lid_angle_to_pitch(lid_angles[a],
							    cfg->pitch_offset_deg);
		camerad_compute_geom(&lcfg, sw, sh, &lg);
		for (size_t i = 0; i < sizeof(pts) / sizeof(pts[0]); i++) {
			float su = 0.0f, sv = 0.0f, rn = 0.0f;

			if (!camerad_desk_map_uv_r(&lg, pts[i][0], pts[i][1],
						   &su, &sv, &rn) ||
			    su < 0.01f || su > 0.99f ||
			    sv < 0.01f || sv > 0.99f ||
			    rn > 0.908f) {
				oob++;
			} else {
				float sy = sv * (float)sh;
				if (rn > max_rn)
					max_rn = rn;
				if (sy < min_sy)
					min_sy = sy;
				if (sy > max_sy)
					max_sy = sy;
			}
		}
		if (max_rn > global_max_rnorm)
			global_max_rnorm = max_rn;
		if (fabsf(lid_angles[a] - 115.0f) < 0.1f) {
			lid115_near = lg.desk_near;
			lid115_far = lg.desk_far;
			lid115_ymin = min_sy;
			lid115_ymax = max_sy;
		}
		if (oob != 0) {
			LOG_ERR("self-test failed: lid=%.0f deg (pitch=%.1f near=%.3f far=%.3f max_r_norm=%.4f) had %d OOB points",
				lid_angles[a], lcfg.pitch_deg,
				lg.desk_near, lg.desk_far, max_rn, oob);
			total_oob += oob;
		}
	}
	if (total_oob != 0)
		return 1;

	/* Verify 115-deg sitting-angle sanity: >= 260 raw vertical sensor rows */
	float lid115_span = lid115_ymax - lid115_ymin;
	if (lid115_span < 260.0f || lid115_near < 1.9f || lid115_near > 2.4f ||
	    lid115_far < 3.6f || lid115_far > 4.2f) {
		LOG_ERR("self-test failed: lid=115 deg sanity check failed (near=%.3f far=%.3f y=[%.1f,%.1f] span=%.1f < 260)",
			lid115_near, lid115_far, lid115_ymin, lid115_ymax, lid115_span);
		return 1;
	}

	camerad_compute_geom(cfg, sw, sh, &g);

	/*
	 * Verify Main Camera rectilinear pinhole projection (68-deg default)
	 * and legacy main_fov_deg=0.0 fallback.
	 */
	{
		struct camerad_config mcfg;
		struct camerad_geom mg, mg_legacy, mg_fb;
		float su = 0.0f, sv = 0.0f;
		float su_l = 0.0f, sv_l = 0.0f, su_r = 0.0f, sv_r = 0.0f;
		float su_t = 0.0f, sv_t = 0.0f, su_b = 0.0f, sv_b = 0.0f;
		const float eps = 2e-3f;
		const double exp_aspect = (double)MAIN_OUT_WIDTH / (double)MAIN_OUT_HEIGHT;

		camerad_config_defaults(&mcfg);
		camerad_compute_geom(&mcfg, sw, sh, &mg);

		/* Center (0.5, 0.5) -> optical center (1520.0, 1360.0) within 0.01 px */
		if (!camerad_main_map_uv(&mg, 0.5f, 0.5f, &su, &sv)) {
			LOG_ERR("self-test failed: main rectilinear center OOB");
			return 1;
		}
		double cen_err = hypot((double)su * sw - 1520.0, (double)sv * sh - 1360.0);
		if (cen_err >= 0.01) {
			LOG_ERR("self-test failed: main center=(%.3f,%.3f) err=%.4f px (>= 0.01)",
				(double)su * sw, (double)sv * sh, cen_err);
			return 1;
		}

		/* Center pixel aspect ratio (d(sx)/du) / (d(sy)/dv) == 16/9 within 1e-4 */
		if (!camerad_main_map_uv(&mg, 0.5f - eps, 0.5f, &su_l, &sv_l) ||
		    !camerad_main_map_uv(&mg, 0.5f + eps, 0.5f, &su_r, &sv_r) ||
		    !camerad_main_map_uv(&mg, 0.5f, 0.5f - eps, &su_t, &sv_t) ||
		    !camerad_main_map_uv(&mg, 0.5f, 0.5f + eps, &su_b, &sv_b)) {
			LOG_ERR("self-test failed: main aspect probe OOB");
			return 1;
		}
		double dsx_du = ((double)su_r - (double)su_l) * (double)sw / (2.0 * eps);
		double dsy_dv = ((double)sv_b - (double)sv_t) * (double)sh / (2.0 * eps);
		double aspect_err = fabs((dsx_du / dsy_dv) - exp_aspect);
		if (aspect_err >= 1e-4) {
			LOG_ERR("self-test failed: main center aspect ratio=%.6f err=%.6f (>= 1e-4)",
				dsx_du / dsy_dv, aspect_err);
			return 1;
		}

		/* Straight 3D grid lines project accurately (< 0.05 px vs equidistant forward) */
		double half_fov_rad = 0.5 * (double)mcfg.fov_deg * (M_PI / 180.0);
		double f_px_ref = (0.5 * (double)sw) / half_fov_rad;
		double f_rect_ref = 1.0 / tan((double)mcfg.main_fov_deg * (M_PI / 360.0));
		double max_grid_err = 0.0;
		for (int iy = 0; iy < 5; iy++) {
			double v = 0.1 + 0.2 * iy;
			for (int ix = 0; ix < 7; ix++) {
				double u = 0.08 + (0.84 / 6.0) * ix;
				double rx = (u - 0.5) * 2.0;
				double ry = (v - 0.5) * 2.0 / exp_aspect;
				double r_xy = hypot(rx, ry);
				double theta = atan2(r_xy, f_rect_ref);
				double t2 = theta * theta;
				double r_px = f_px_ref * theta *
					      (1.0 + (double)mcfg.k1 * t2 + (double)mcfg.k2 * t2 * t2);
				double sc = (r_xy > 1e-6) ? (r_px / r_xy) : 0.0;
				double ref_sx = 1520.0 + rx * sc;
				double ref_sy = 1360.0 + ry * sc;
				float msu = 0.0f, msv = 0.0f;

				if (!camerad_main_map_uv(&mg, (float)u, (float)v, &msu, &msv)) {
					LOG_ERR("self-test failed: main grid (%d,%d) OOB", ix, iy);
					return 1;
				}
				double err = hypot((double)msu * sw - ref_sx,
						   (double)msv * sh - ref_sy);
				if (err > max_grid_err)
					max_grid_err = err;
			}
		}
		if (max_grid_err >= 0.05) {
			LOG_ERR("self-test failed: main rectilinear grid err=%.4f px (>= 0.05)",
				max_grid_err);
			return 1;
		}

		/* All 4 corners strictly inside [0.05, 0.95]^2 and r_norm < 0.70 < 0.908 */
		static const float corners[4][2] = {
			{ 0.0f, 0.0f }, { 1.0f, 0.0f },
			{ 0.0f, 1.0f }, { 1.0f, 1.0f },
		};
		for (int c = 0; c < 4; c++) {
			float cu = 0.0f, cv = 0.0f;
			if (!camerad_main_map_uv(&mg, corners[c][0], corners[c][1], &cu, &cv) ||
			    cu <= 0.05f || cu >= 0.95f || cv <= 0.05f || cv >= 0.95f) {
				LOG_ERR("self-test failed: main corner %d out of [0.05,0.95]^2 (%.4f,%.4f)",
					c, cu, cv);
				return 1;
			}
			double rn = hypot((double)cu * sw - 1520.0, (double)cv * sh - 1360.0) /
				    (0.5 * (double)sw);
			if (rn >= 0.70) {
				LOG_ERR("self-test failed: main corner %d r_norm=%.4f (>= 0.70)",
					c, rn);
				return 1;
			}
		}

		/* Legacy fallback: main_fov_deg = 0.0 restores preset0 crop & 1080p identity */
		mcfg.main_fov_deg = 0.0f;
		camerad_compute_geom(&mcfg, sw, sh, &mg_legacy);
		if (mg_legacy.main_f_rect != 0.0f ||
		    !camerad_main_map_uv(&mg_legacy, 0.0f, 0.0f, &su_l, &sv_l) ||
		    !camerad_main_map_uv(&mg_legacy, 1.0f, 1.0f, &su_r, &sv_r) ||
		    hypot((double)su_l * sw - 176.0, (double)sv_l * sh - 684.0) > 0.01 ||
		    hypot((double)su_r * sw - 2864.0, (double)sv_r * sh - 2196.0) > 0.01) {
			LOG_ERR("self-test failed: main legacy 3040x2880 crop fallback mismatch");
			return 1;
		}
		camerad_compute_geom(&mcfg, MAIN_OUT_WIDTH, MAIN_OUT_HEIGHT, &mg_fb);
		if (mg_fb.main_f_rect != 0.0f ||
		    !camerad_main_map_uv(&mg_fb, 0.0f, 0.0f, &su_l, &sv_l) ||
		    !camerad_main_map_uv(&mg_fb, 1.0f, 1.0f, &su_r, &sv_r) ||
		    fabsf(su_l) > 1e-5f || fabsf(sv_l) > 1e-5f ||
		    fabsf(su_r - 1.0f) > 1e-5f || fabsf(sv_r - 1.0f) > 1e-5f) {
			LOG_ERR("self-test failed: main legacy 1080p passthrough fallback mismatch");
			return 1;
		}
	}

	/* Verify CPU NV12 warp, orientation, and Desk View tone curve end-to-end */
	src = malloc(src_sz);
	main_buf = malloc(main_sz);
	desk_buf = malloc(desk_sz);
	cp = cpu_pipe_create();
	if (!src || !main_buf || !desk_buf || !cp) {
		free(src);
		free(main_buf);
		free(desk_buf);
		cpu_pipe_destroy(cp);
		return 1;
	}
	memset(src + y_sz, 128, uv_sz);

	/*
	 * Orientation test: project an upright asymmetric "F" on the 3D desk
	 * (top near keyboard z=near, bottom near user z=far, stem on user's
	 * left +X in camera coords) and verify it renders right-side up in
	 * output (u, v) with u small = left, v small = top.
	 */
	memset(src, 16, y_sz);
	{
		double z_top = g.desk_near + 0.20 * (g.desk_far - g.desk_near);
		double z_mid = g.desk_near + 0.50 * (g.desk_far - g.desk_near);
		double z_bot = g.desk_near + 0.80 * (g.desk_far - g.desk_near);
		double x_left = 0.25 * g.desk_width;    /* user's left (+X) -> u=0.25 */
		double x_right = -0.25 * g.desk_width;  /* user's right (-X) -> u=0.75 */
		double x_mid_r = -0.10 * g.desk_width;  /* middle bar tip -> u=0.60 */

		draw_desk_segment_3d(src, sw, sh, &g, x_left, z_top, x_left, z_bot);
		draw_desk_segment_3d(src, sw, sh, &g, x_left, z_top, x_right, z_top);
		draw_desk_segment_3d(src, sw, sh, &g, x_left, z_mid, x_mid_r, z_mid);
	}
	if (cpu_pipe_render_desk(cp, &g, src, sw, desk_buf) < 0)
		goto fail_render;

	uint8_t f_tl = sample_out_y(desk_buf, 0.25f, 0.20f);
	uint8_t f_tr = sample_out_y(desk_buf, 0.75f, 0.20f);
	uint8_t f_ml = sample_out_y(desk_buf, 0.25f, 0.50f);
	uint8_t f_mr = sample_out_y(desk_buf, 0.60f, 0.50f);
	uint8_t f_bl = sample_out_y(desk_buf, 0.25f, 0.80f);
	uint8_t f_br = sample_out_y(desk_buf, 0.75f, 0.80f);
	uint8_t f_mr_out = sample_out_y(desk_buf, 0.75f, 0.50f);
	bool orient_ok = (f_tl > 180 && f_tr > 180 && f_ml > 180 &&
			  f_mr > 180 && f_bl > 180 &&
			  f_br < 32 && f_mr_out < 32);
	if (!orient_ok) {
		LOG_ERR("self-test failed: F-orientation check failed (TL=%u TR=%u ML=%u MR=%u BL=%u BR=%u MR_OUT=%u)",
			f_tl, f_tr, f_ml, f_mr, f_bl, f_br, f_mr_out);
		free(src);
		free(main_buf);
		free(desk_buf);
		cpu_pipe_destroy(cp);
		return 1;
	}

	size_t main_mid = (size_t)(MAIN_OUT_HEIGHT / 2u) * MAIN_OUT_WIDTH +
			  (MAIN_OUT_WIDTH / 2u);
	size_t desk_mid = (size_t)(DESK_OUT_HEIGHT / 2u) * DESK_OUT_WIDTH +
			  (DESK_OUT_WIDTH / 2u);
	size_t desk_uv_mid = (size_t)DESK_OUT_WIDTH * DESK_OUT_HEIGHT +
			     (size_t)(DESK_OUT_HEIGHT / 4u) * DESK_OUT_WIDTH +
			     (DESK_OUT_WIDTH / 2u);
	uint8_t dy_16 = 0, dy_75 = 0, dy_120 = 0, dy_235 = 0;
	uint8_t my_16 = 0, my_53 = 0, my = 0, my_235 = 0, du = 0, dv = 0;

	memset(src, 16, y_sz);
	if (cpu_pipe_render_main(cp, &g, src, sw, main_buf) < 0 ||
	    cpu_pipe_render_desk(cp, &g, src, sw, desk_buf) < 0)
		goto fail_render;
	my_16 = main_buf[main_mid];
	dy_16 = desk_buf[desk_mid];

	memset(src, 53, y_sz);
	if (cpu_pipe_render_main(cp, &g, src, sw, main_buf) < 0)
		goto fail_render;
	my_53 = main_buf[main_mid];

	memset(src, 75, y_sz);
	if (cpu_pipe_render_desk(cp, &g, src, sw, desk_buf) < 0)
		goto fail_render;
	dy_75 = desk_buf[desk_mid];

	memset(src, 120, y_sz);
	if (cpu_pipe_render_main(cp, &g, src, sw, main_buf) < 0 ||
	    cpu_pipe_render_desk(cp, &g, src, sw, desk_buf) < 0)
		goto fail_render;
	my = main_buf[main_mid];
	dy_120 = desk_buf[desk_mid];
	du = desk_buf[desk_uv_mid];
	dv = desk_buf[desk_uv_mid + 1u];

	memset(src, 235, y_sz);
	if (cpu_pipe_render_main(cp, &g, src, sw, main_buf) < 0 ||
	    cpu_pipe_render_desk(cp, &g, src, sw, desk_buf) < 0)
		goto fail_render;
	my_235 = main_buf[main_mid];
	dy_235 = desk_buf[desk_mid];

	free(src);
	free(main_buf);
	free(desk_buf);
	cpu_pipe_destroy(cp);

	/* Compute expected Main Y tone curve outputs for 53 and 120 */
	double t53 = (53.0 - 16.0) / 219.0;
	double t120 = (120.0 - 16.0) / 219.0;
	if (g.main_black_floor > 0.0f) {
		t53 = (t53 - (double)g.main_black_floor) / (1.0 - (double)g.main_black_floor);
		if (t53 < 0.0) t53 = 0.0;
		t120 = (t120 - (double)g.main_black_floor) / (1.0 - (double)g.main_black_floor);
		if (t120 < 0.0) t120 = 0.0;
	}
	if (fabs((double)g.main_gamma - 1.0) > 1e-4) {
		if (t53 > 0.0) t53 = pow(t53, (double)g.main_gamma);
		if (t120 > 0.0) t120 = pow(t120, (double)g.main_gamma);
	}
	int exp_my53 = (int)lround(16.0 + t53 * 219.0);
	int exp_my120 = (int)lround(16.0 + t120 * 219.0);

	bool tone_ok = (my_16 == 16) &&
		       (abs((int)my_53 - exp_my53) <= 2) &&
		       (abs((int)my - exp_my120) <= 2) &&
		       (my_235 == 235) &&
		       (dy_16 == 16) &&
		       (dy_75 >= 84 && dy_75 <= 102) &&
		       (dy_120 >= 134 && dy_120 <= 156) &&
		       (dy_235 == 235) &&
		       (du == 128 && dv == 128);

	if (!tone_ok) {
		LOG_ERR("self-test failed: main_Y(16=%u,53=%u[exp=%d],120=%u[exp=%d],235=%u) desk_Y(16=%u,75=%u,120=%u,235=%u) desk_UV=(%u,%u)",
			my_16, my_53, exp_my53, my, exp_my120, my_235,
			dy_16, dy_75, dy_120, dy_235, du, dv);
		return 1;
	}

	LOG_INFO("self-test PASS: lid_angles=10 oob=0 max_r_norm=%.4f f_px=%.1f cy=%.1f main_fov=%.1f main_pitch=%.1f main_denoise=%.2f main_gamma=%.2f main_black_floor=%.3f main_mctf_hw=%d lid115(near=%.3f,far=%.3f,y=[%.1f..%.1f],span=%.1f) orient_F=OK(TL=%u,TR=%u,BL=%u,BR=%u) main_Y(16=%u,53=%u,120=%u,235=%u) desk_Y(16=%u,75=%u,120=%u,235=%u) desk_UV=(%u,%u)",
		 global_max_rnorm, g.f_px, g.cy, cfg->main_fov_deg, cfg->main_pitch_deg,
		 cfg->main_denoise, cfg->main_gamma, cfg->main_black_floor,
		 cfg->main_mctf_hw,
		 lid115_near, lid115_far, lid115_ymin, lid115_ymax, lid115_span,
		 f_tl, f_tr, f_bl, f_br,
		 my_16, my_53, my, my_235, dy_16, dy_75, dy_120, dy_235, du, dv);
	return 0;

fail_render:
	LOG_ERR("self-test failed: CPU render returned error");
	free(src);
	free(main_buf);
	free(desk_buf);
	cpu_pipe_destroy(cp);
	return 1;
}

int main(int argc, char **argv)
{
	const char *conf_path = CAMERAD_DEFAULT_CONF;
	bool cli_force_cpu = false;
	bool self_test = false;
	struct camerad_config cfg;
	struct camerad_geom geom;
	struct lid_sensor lid;
	struct loopback_out main_out, desk_out;
	struct isp_cap isp;
	struct gpu_pipe *gp = NULL;
	struct cpu_pipe *cp = NULL;
	struct ave_mctf *mctf = NULL;
	bool gpu_tried = false;
	bool mctf_tried = false;
	bool was_main_active = false;
	bool was_desk_active = false;
	float active_pitch_deg;
	float geom_pitch_deg = NAN;
	bool geom_dirty = true;
	uint8_t *main_frame = NULL;
	uint8_t *desk_frame = NULL;
	char raw_path[128], main_path[128], desk_path[128];
	sigset_t sigmask;
	int sigfd = -1;
	int running = 1;
	int retry_backoff_ms = 0;

	for (int i = 1; i < argc; i++) {
		if ((strcmp(argv[i], "-c") == 0 || strcmp(argv[i], "--config") == 0) &&
		    i + 1 < argc) {
			conf_path = argv[++i];
		} else if (strcmp(argv[i], "--cpu") == 0) {
			cli_force_cpu = true;
		} else if (strcmp(argv[i], "--self-test") == 0) {
			self_test = true;
		} else if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
			fprintf(stderr,
				"Usage: j604-camerad [-c CONFIG] [--cpu] [--self-test]\n");
			return 0;
		}
	}

	camerad_config_load(&cfg, conf_path);
	if (cli_force_cpu)
		cfg.force_cpu = 1;

	if (self_test)
		return run_self_test(&cfg);

	{
		int calib_rc = camerad_load_lens_calib(&cfg.calib, cfg.distortion_data);

		if (calib_rc == 0 && cfg.calib.valid) {
			LOG_INFO("factory lens calibration loaded (ver=0x%x fx=%.4fmm fy=%.4fmm cx=%.2f cy=%.2f ref_r=%.4fmm)",
				 cfg.calib.version, cfg.calib.fx_mm, cfg.calib.fy_mm,
				 cfg.calib.cx_px, cfg.calib.cy_px, cfg.calib.ref_radius_mm);
		} else if (strcmp(cfg.distortion_data, "none") != 0 &&
			   strcmp(cfg.distortion_data, "off") != 0) {
			LOG_INFO("factory lens calibration deferred until first ISP stream (%s: %s)",
				 cfg.distortion_data,
				 calib_rc < 0 ? strerror(-calib_rc) : "not yet populated");
		}
	}

	memset(&lid, 0, sizeof(lid));
	memset(&main_out, 0, sizeof(main_out));
	memset(&desk_out, 0, sizeof(desk_out));
	memset(&isp, 0, sizeof(isp));
	main_out.fd = -1;
	desk_out.fd = -1;
	isp.fd = -1;
	active_pitch_deg = cfg.pitch_deg;

	if (cfg.auto_pitch) {
		if (lid_sensor_init(&lid, cfg.lid_sensor_dev) == 0)
			LOG_INFO("lid angle sensor discovered at %s (deg_per_raw=%.6f)",
				 lid.dev_path, lid.deg_per_raw);
		else
			LOG_WARN("lid angle sensor not found (%s); will retry on Desk View start or use pitch=%.1f",
				 cfg.lid_sensor_dev, cfg.pitch_deg);
	}

	sigemptyset(&sigmask);
	sigaddset(&sigmask, SIGTERM);
	sigaddset(&sigmask, SIGINT);
	sigaddset(&sigmask, SIGHUP);
	if (sigprocmask(SIG_BLOCK, &sigmask, NULL) < 0) {
		LOG_ERR("sigprocmask failed: %s", strerror(errno));
		return 1;
	}
	sigfd = signalfd(-1, &sigmask, SFD_NONBLOCK | SFD_CLOEXEC);
	if (sigfd < 0) {
		LOG_ERR("signalfd failed: %s", strerror(errno));
		return 1;
	}

	/* Wait briefly at boot for v4l2loopback nodes to appear. */
	for (int attempt = 0; attempt < 50; attempt++) {
		resolve_devices(&cfg, raw_path, sizeof(raw_path),
				main_path, sizeof(main_path),
				desk_path, sizeof(desk_path));
		if (access(main_path, R_OK | W_OK) == 0 &&
		    access(desk_path, R_OK | W_OK) == 0)
			break;
		usleep(100000);
	}

	if (wait_for_node(main_path, 500) < 0 || wait_for_node(desk_path, 500) < 0) {
		LOG_ERR("v4l2loopback nodes missing (%s, %s); is v4l2loopback loaded?",
			main_path, desk_path);
		close(sigfd);
		return 1;
	}

	if (loopback_open(&main_out, main_path, "MacBook Pro Camera",
			  MAIN_OUT_WIDTH, MAIN_OUT_HEIGHT, CAMERAD_FPS) < 0)
		goto cleanup;
	if (loopback_open(&desk_out, desk_path, "Desk View Camera",
			  DESK_OUT_WIDTH, DESK_OUT_HEIGHT, CAMERAD_FPS) < 0)
		goto cleanup;

	main_frame = malloc((size_t)MAIN_OUT_WIDTH * MAIN_OUT_HEIGHT * 3u / 2u);
	desk_frame = malloc((size_t)DESK_OUT_WIDTH * DESK_OUT_HEIGHT * 3u / 2u);
	if (!main_frame || !desk_frame) {
		LOG_ERR("failed to allocate output frame buffers");
		goto cleanup;
	}

	LOG_INFO("ready (raw=%s, main=%s, desk=%s, auto_pitch=%d, pitch=%.1f, offset=%.1f, fov=%.1f, k1=%.3f, k2=%.3f, main_fov=%.1f main_pitch=%.1f main_denoise=%.2f main_mctf_hw=%d main_gamma=%.2f main_black_floor=%.3f)",
		 raw_path, main_path, desk_path, cfg.auto_pitch, cfg.pitch_deg,
		 cfg.pitch_offset_deg, cfg.fov_deg, cfg.k1, cfg.k2,
		 cfg.main_fov_deg, cfg.main_pitch_deg,
		 cfg.main_denoise, cfg.main_mctf_hw,
		 cfg.main_gamma, cfg.main_black_floor);

	while (running) {
		enum isp_mode want_mode = ISP_MODE_CLOSED;
		struct pollfd pfds[4];
		nfds_t nfds = 3;
		int timeout_ms = -1;
		int prc;

		if (desk_out.active || (main_out.active && cfg.main_fov_deg >= 1.0f))
			want_mode = ISP_MODE_FULL_SENSOR;
		else if (main_out.active)
			want_mode = ISP_MODE_MAIN_1080P;

		if (want_mode == ISP_MODE_CLOSED) {
			if (isp.mode != ISP_MODE_CLOSED) {
				isp_stop(&isp);
				gpu_pipe_reset_history(gp);
			}
			if (mctf) {
				ave_mctf_destroy(mctf);
				mctf = NULL;
			}
			mctf_tried = false;
			retry_backoff_ms = 0;
		} else if (isp.mode != want_mode && retry_backoff_ms == 0) {
			int rc;
			/* Re-discover raw ISP path on fresh open if configured auto */
			if (isp.mode == ISP_MODE_CLOSED &&
			    strcmp(cfg.raw_dev, "auto") == 0)
				v4l2_discover_raw_isp(raw_path, sizeof(raw_path));

			if (isp.mode == ISP_MODE_CLOSED)
				rc = isp_start(&isp, raw_path, want_mode);
			else
				rc = isp_switch_mode(&isp, want_mode);

			if (rc < 0) {
				LOG_WARN("raw ISP unavailable (%s), retrying in 250 ms",
					 strerror(-rc));
				retry_backoff_ms = 250;
			} else {
				/*
				 * apple-isp uses deferred_start: distortion_data returns -ENODATA
				 * until the first ISP stream boots firmware and caches 0x7002.
				 * Load it immediately here so Frame #1 uses factory calibration.
				 */
				if (!cfg.calib.valid &&
				    strcmp(cfg.distortion_data, "none") != 0 &&
				    strcmp(cfg.distortion_data, "off") != 0 &&
				    camerad_load_lens_calib(&cfg.calib, cfg.distortion_data) == 0 &&
				    cfg.calib.valid) {
					LOG_INFO("factory lens calibration loaded on stream start (ver=0x%x fx=%.4fmm fy=%.4fmm cx=%.2f cy=%.2f ref_r=%.4fmm)",
						 cfg.calib.version, cfg.calib.fx_mm, cfg.calib.fy_mm,
						 cfg.calib.cx_px, cfg.calib.cy_px, cfg.calib.ref_radius_mm);
				}
				gpu_pipe_reset_history(gp);
				ave_mctf_reset(mctf);
				geom_dirty = true;
				update_geom_if_needed(&cfg, active_pitch_deg,
						      isp.width, isp.height,
						      &geom, &geom_pitch_deg,
						      &geom_dirty);
			}
		}

		pfds[0].fd = sigfd;
		pfds[0].events = POLLIN;
		pfds[0].revents = 0;

		pfds[1].fd = main_out.fd;
		pfds[1].events = POLLPRI;
		pfds[1].revents = 0;

		pfds[2].fd = desk_out.fd;
		pfds[2].events = POLLPRI;
		pfds[2].revents = 0;

		if (isp.fd >= 0) {
			pfds[3].fd = isp.fd;
			pfds[3].events = POLLIN;
			pfds[3].revents = 0;
			nfds = 4;
			timeout_ms = 2000;
		} else if (retry_backoff_ms > 0) {
			timeout_ms = retry_backoff_ms;
		}

		prc = poll(pfds, nfds, timeout_ms);
		if (prc < 0) {
			if (errno == EINTR)
				continue;
			LOG_ERR("poll failed: %s", strerror(errno));
			break;
		}

		if (prc == 0) {
			if (retry_backoff_ms > 0) {
				retry_backoff_ms = 0;
				continue;
			}
			if (isp.fd >= 0) {
				LOG_WARN("raw ISP frame timeout (2000 ms), restarting stream");
				isp_stop(&isp);
				gpu_pipe_reset_history(gp);
				ave_mctf_reset(mctf);
				retry_backoff_ms = 100;
			}
			continue;
		}

		if (pfds[0].revents & POLLIN) {
			struct signalfd_siginfo si;

			while (read(sigfd, &si, sizeof(si)) == (ssize_t)sizeof(si)) {
				if (si.ssi_signo == SIGHUP) {
					char prev_lid_dev[128];

					snprintf(prev_lid_dev, sizeof(prev_lid_dev),
						 "%s", cfg.lid_sensor_dev);
					camerad_config_load(&cfg, conf_path);
					if (cli_force_cpu)
						cfg.force_cpu = 1;
					(void)camerad_load_lens_calib(&cfg.calib,
								      cfg.distortion_data);
					if (cfg.auto_pitch) {
						if (!lid.discovered ||
						    strcmp(prev_lid_dev, cfg.lid_sensor_dev) != 0)
							(void)lid_sensor_init(&lid, cfg.lid_sensor_dev);
						if (desk_out.active) {
							active_pitch_deg = lid.initialized
								? lid_sensor_step(&lid, &cfg)
								: lid_sensor_start(&lid, &cfg);
						} else {
							active_pitch_deg = cfg.pitch_deg;
						}
					} else {
						lid_sensor_reset(&lid);
						active_pitch_deg = cfg.pitch_deg;
					}
					gpu_pipe_reset_history(gp);
					if (mctf) {
						/* Recreate AVE MCTF so updated main_denoise strength applies */
						ave_mctf_destroy(mctf);
						mctf = NULL;
					}
					mctf_tried = false;
					geom_dirty = true;
					if (isp.fd >= 0)
						update_geom_if_needed(&cfg, active_pitch_deg,
								      isp.width, isp.height,
								      &geom, &geom_pitch_deg,
								      &geom_dirty);
					LOG_INFO("reloaded %s (auto_pitch=%d pitch=%.1f offset=%.1f fov=%.1f k1=%.3f k2=%.3f near=%.2f far=%.2f sharpen=%.2f lift=%.2f contrast=%.2f chroma=%.2f main_fov=%.1f main_pitch=%.1f main_denoise=%.2f main_mctf_hw=%d main_gamma=%.2f main_black_floor=%.3f main_k1=%.3f)",
						 conf_path, cfg.auto_pitch, cfg.pitch_deg,
						 cfg.pitch_offset_deg, cfg.fov_deg,
						 cfg.k1, cfg.k2, cfg.desk_near, cfg.desk_far,
						 cfg.desk_sharpen, cfg.desk_lift,
						 cfg.desk_contrast, cfg.desk_chroma,
						 cfg.main_fov_deg, cfg.main_pitch_deg,
						 cfg.main_denoise, cfg.main_mctf_hw,
						 cfg.main_gamma,
						 cfg.main_black_floor, cfg.main_k1);
				} else {
					LOG_INFO("signal %u received, shutting down",
						 si.ssi_signo);
					running = 0;
				}
			}
			if (!running)
				break;
		}

		if (pfds[1].revents & POLLPRI)
			(void)loopback_poll_events(&main_out);
		if (pfds[2].revents & POLLPRI)
			(void)loopback_poll_events(&desk_out);

		if (main_out.active != was_main_active) {
			was_main_active = main_out.active;
			gpu_pipe_reset_history(gp);
			if (!main_out.active) {
				if (mctf) {
					ave_mctf_destroy(mctf);
					mctf = NULL;
				}
				mctf_tried = false;
			} else {
				mctf_tried = false;
			}
		}

		/* Track Desk View transitions for zero-idle-overhead lid polling */
		if (!desk_out.active && was_desk_active) {
			lid_sensor_reset(&lid);
			was_desk_active = false;
			active_pitch_deg = cfg.pitch_deg;
			geom_dirty = true;
			gpu_pipe_reset_history(gp);
		} else if (desk_out.active && !was_desk_active) {
			was_desk_active = true;
			if (cfg.auto_pitch) {
				if (!lid.discovered)
					(void)lid_sensor_init(&lid, cfg.lid_sensor_dev);
				active_pitch_deg = lid_sensor_start(&lid, &cfg);
			} else {
				active_pitch_deg = cfg.pitch_deg;
			}
			geom_dirty = true;
			gpu_pipe_reset_history(gp);
		}

		/* Immediately release ISP and hardware MCTF if last client just closed */
		if (!main_out.active && !desk_out.active) {
			if (isp.mode != ISP_MODE_CLOSED) {
				isp_stop(&isp);
				gpu_pipe_reset_history(gp);
			}
			if (mctf) {
				ave_mctf_destroy(mctf);
				mctf = NULL;
			}
			mctf_tried = false;
			continue;
		}

		if (nfds == 4 && (pfds[3].revents & (POLLIN | POLLERR | POLLHUP))) {
			uint32_t idx = 0, bytesused = 0;
			int rc = isp_dqbuf(&isp, &idx, &bytesused);

			if (rc == -EAGAIN)
				continue;
			if (rc < 0) {
				LOG_WARN("raw ISP DQBUF failed (%s), restarting",
					 strerror(-rc));
				isp_stop(&isp);
				gpu_pipe_reset_history(gp);
				ave_mctf_reset(mctf);
				retry_backoff_ms = 200;
				continue;
			}

			if (desk_out.active) {
				if (cfg.auto_pitch)
					active_pitch_deg = lid_sensor_step(&lid, &cfg);
				else
					active_pitch_deg = cfg.pitch_deg;
			}
			update_geom_if_needed(&cfg, active_pitch_deg,
					      isp.width, isp.height,
					      &geom, &geom_pitch_deg,
					      &geom_dirty);

			/* Lazily open hardware Apple AVE MCTF only while Main Camera is active */
			if (main_out.active && !mctf && !mctf_tried &&
			    cfg.main_mctf_hw && cfg.main_denoise > 0.001f) {
				int hw_strength = ave_mctf_strength_from_denoise(cfg.main_denoise);
				mctf_tried = true;
				mctf = ave_mctf_create_with_strength(MAIN_OUT_WIDTH,
								     MAIN_OUT_HEIGHT,
								     hw_strength);
				if (mctf)
					LOG_INFO("Main Camera hardware MCTF active (Apple AVE MCTF strength=%d/24 + lossless AL8V scaler)",
						 hw_strength);
				else
					LOG_INFO("Main Camera using GPU R16F/RG16F MCTF (hardware AVE MCTF unavailable)");
			}

			const uint8_t *raw_ptr = (const uint8_t *)isp.bufs[idx].start;
			bool need_gpu_or_cpu =
				desk_out.active ||
				cfg.main_fov_deg >= 1.0f ||
				fabsf(cfg.main_k1) >= 1e-5f ||
				cfg.main_denoise > 0.001f ||
				cfg.main_black_floor > 0.0f ||
				fabsf(cfg.main_gamma - 1.0f) > 1e-4f ||
				isp.width != MAIN_OUT_WIDTH ||
				isp.height != MAIN_OUT_HEIGHT ||
				isp.stride != main_out.stride;

			if (!need_gpu_or_cpu) {
				/* Zero-copy Main-only 1080p passthrough */
				(void)loopback_write_frame(&main_out, raw_ptr,
							   main_out.sizeimage);
			} else {
				if (!cfg.force_cpu && !gpu_tried) {
					gpu_tried = true;
					gp = gpu_pipe_create(cfg.render_node);
					if (!gp)
						LOG_WARN("falling back to CPU warp pipeline");
				}
				if (gp) {
					gpu_pipe_upload_nv12(gp, raw_ptr, isp.width,
							     isp.height, isp.stride);
					if (main_out.active) {
						struct camerad_geom main_geom = geom;

						if (mctf)
							main_geom.main_denoise = 0.0f;
						if (gpu_pipe_render_main(gp, &main_geom, main_frame) == 0) {
							if (mctf &&
							    ave_mctf_process(mctf, main_frame,
									     MAIN_OUT_WIDTH,
									     mono_now_ns()) < 0) {
								LOG_WARN("hardware AVE MCTF failed, falling back to GPU R16F/RG16F MCTF");
								ave_mctf_destroy(mctf);
								mctf = NULL;
								gpu_pipe_reset_history(gp);
							}
							(void)loopback_write_frame(&main_out, main_frame,
										   main_out.sizeimage);
						}
					}
					if (desk_out.active &&
					    gpu_pipe_render_desk(gp, &geom, desk_frame) == 0) {
						(void)loopback_write_frame(&desk_out, desk_frame,
									   desk_out.sizeimage);
					}
				} else {
					if (!cp)
						cp = cpu_pipe_create();
					if (cp) {
						if (main_out.active &&
						    cpu_pipe_render_main(cp, &geom, raw_ptr,
									 isp.stride,
									 main_frame) == 0) {
							if (mctf &&
							    ave_mctf_process(mctf, main_frame,
									     MAIN_OUT_WIDTH,
									     mono_now_ns()) < 0) {
								LOG_WARN("hardware AVE MCTF failed, disabling hardware MCTF for session");
								ave_mctf_destroy(mctf);
								mctf = NULL;
							}
							(void)loopback_write_frame(&main_out,
										   main_frame,
										   main_out.sizeimage);
						}
						if (desk_out.active &&
						    cpu_pipe_render_desk(cp, &geom, raw_ptr,
									 isp.stride,
									 desk_frame) == 0) {
							(void)loopback_write_frame(&desk_out,
										   desk_frame,
										   desk_out.sizeimage);
						}
					}
				}
			}

			if (isp_qbuf(&isp, idx) < 0) {
				LOG_WARN("raw ISP QBUF failed, restarting");
				isp_stop(&isp);
				gpu_pipe_reset_history(gp);
				ave_mctf_reset(mctf);
				retry_backoff_ms = 200;
			}
		}
	}

cleanup:
	ave_mctf_destroy(mctf);
	isp_stop(&isp);
	loopback_close(&desk_out);
	loopback_close(&main_out);
	gpu_pipe_destroy(gp);
	cpu_pipe_destroy(cp);
	free(main_frame);
	free(desk_frame);
	if (sigfd >= 0)
		close(sigfd);
	return 0;
}

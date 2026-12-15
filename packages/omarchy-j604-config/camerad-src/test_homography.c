/* SPDX-License-Identifier: MIT */
#include "camerad.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

/*
 * Offline verification of the J604 3D Desk View equidistant fisheye
 * projection, 180-deg user-facing orientation, circular lens-circle guard,
 * 115-deg sitting-angle sensor span, Main Camera rectilinear pinhole
 * projection (68-deg default), and legacy preset0 crop fallback.
 */

static void draw_dot_y(uint8_t *img, uint32_t w, uint32_t h,
		       double cx, double cy, double sigma)
{
	int x0 = (int)floor(cx - 4.0 * sigma);
	int x1 = (int)ceil(cx + 4.0 * sigma);
	int y0 = (int)floor(cy - 4.0 * sigma);
	int y1 = (int)ceil(cy + 4.0 * sigma);

	if (x0 < 0) x0 = 0;
	if (y0 < 0) y0 = 0;
	if (x1 >= (int)w) x1 = (int)w - 1;
	if (y1 >= (int)h) y1 = (int)h - 1;

	for (int y = y0; y <= y1; y++) {
		for (int x = x0; x <= x1; x++) {
			double dx = (x + 0.5) - cx;
			double dy = (y + 0.5) - cy;
			double g = exp(-(dx * dx + dy * dy) / (2.0 * sigma * sigma));
			int v = (int)lround(16.0 + 219.0 * g);
			if (v > img[(size_t)y * w + (size_t)x])
				img[(size_t)y * w + (size_t)x] = (uint8_t)v;
		}
	}
}

static void find_centroid(const uint8_t *img, uint32_t w, uint32_t h,
			  double approx_x, double approx_y, int radius,
			  double *out_x, double *out_y)
{
	double sum_w = 0.0, sum_x = 0.0, sum_y = 0.0;
	int x0 = (int)floor(approx_x) - radius;
	int x1 = (int)ceil(approx_x) + radius;
	int y0 = (int)floor(approx_y) - radius;
	int y1 = (int)ceil(approx_y) + radius;

	if (x0 < 0) x0 = 0;
	if (y0 < 0) y0 = 0;
	if (x1 >= (int)w) x1 = (int)w - 1;
	if (y1 >= (int)h) y1 = (int)h - 1;

	for (int y = y0; y <= y1; y++) {
		for (int x = x0; x <= x1; x++) {
			double val = (double)img[(size_t)y * w + (size_t)x] - 16.0;
			if (val > 25.0) {
				sum_w += val;
				sum_x += val * (x + 0.5);
				sum_y += val * (y + 0.5);
			}
		}
	}
	*out_x = sum_w > 0.0 ? (sum_x / sum_w) : -1.0;
	*out_y = sum_w > 0.0 ? (sum_y / sum_w) : -1.0;
}

static void forward_project_equidistant(double xw, double yw, double zw,
					double cos_a, double sin_a,
					double cx, double cy, double f_px,
					double k1, double *sx_out, double *sy_out)
{
	double xc = xw;
	double yc = cos_a * yw + sin_a * zw;
	double zc = -sin_a * yw + cos_a * zw;
	double r_xy = hypot(xc, yc);
	double theta = atan2(r_xy, zc);
	double r_px = f_px * theta * (1.0 + k1 * theta * theta);

	*sx_out = cx + (r_xy > 1e-6 ? r_px * (xc / r_xy) : 0.0);
	*sy_out = cy + (r_xy > 1e-6 ? r_px * (yc / r_xy) : 0.0);
}

int main(void)
{
	struct camerad_config cfg;
	struct camerad_geom g;
	struct cpu_pipe *cp;
	const uint32_t sw = 3040u, sh = 2880u;
	size_t src_sz = (size_t)sw * sh * 3u / 2u;
	size_t dst_sz = (size_t)DESK_OUT_WIDTH * DESK_OUT_HEIGHT * 3u / 2u;
	uint8_t *src = malloc(src_sz);
	uint8_t *dst = malloc(dst_sz);
	double max_err_px = 0.0;
	double sum_err_px = 0.0;
	int n_pts = 0;

	if (!src || !dst) {
		fprintf(stderr, "OOM\n");
		return 1;
	}

	camerad_config_defaults(&cfg);
	if (fabsf(cfg.main_fov_deg - 68.0f) > 1e-6f ||
	    fabsf(cfg.main_pitch_deg) > 1e-6f ||
	    fabsf(cfg.main_k1) > 1e-6f ||
	    fabsf(cfg.main_denoise - 0.65f) > 1e-6f ||
	    fabsf(cfg.main_gamma - 1.0f) > 1e-6f ||
	    fabsf(cfg.main_black_floor) > 1e-6f) {
		fprintf(stderr, "FAIL: defaults main_fov=%.2f main_pitch=%.2f main_k1=%.4f main_denoise=%.2f main_gamma=%.2f main_black_floor=%.3f\n",
			cfg.main_fov_deg, cfg.main_pitch_deg, cfg.main_k1,
			cfg.main_denoise, cfg.main_gamma, cfg.main_black_floor);
		return 1;
	}
	cfg.desk_sharpen = 0.0f;
	cfg.desk_lift = 0.0f; /* disable tone/sharpen for pure geometric centroid test */
	cfg.desk_contrast = 0.0f;
	camerad_compute_geom(&cfg, sw, sh, &g);

	memset(src, 16, (size_t)sw * sh);
	memset(src + (size_t)sw * sh, 128, (size_t)sw * sh / 2u);

	/*
	 * 1. Forward-project a 7x5 physical rectangular grid on the horizontal
	 * desk plane directly from 3D world coordinates using an independent
	 * double-precision equidistant fisheye model (cx=1520, cy=1360).
	 */
	double alpha = (double)cfg.pitch_deg * M_PI / 180.0;
	double cos_a = cos(alpha), sin_a = sin(alpha);
	double half_fov_rad = 0.5 * (double)cfg.fov_deg * M_PI / 180.0;
	double f_px = (0.5 * (double)sw) / half_fov_rad;
	double cx = 0.5 * (double)sw;
	double cy = 1360.0;
	double desk_w = (4.0 / 3.0) * ((double)cfg.desk_far - (double)cfg.desk_near);

	printf("IMX958 3040x2880 equidistant fisheye: pitch=%.1f deg, fov=%.1f deg, k1=%.3f, cx=%.1f, cy=%.1f, f_px=%.2f\n",
	       cfg.pitch_deg, cfg.fov_deg, cfg.k1, cx, cy, f_px);
	printf("Desk plane window: Z in [%.2f, %.2f], W=%.3f (4:3 exact 1:1 physical aspect)\n",
	       cfg.desk_near, cfg.desk_far, desk_w);

	for (int iy = 0; iy < 5; iy++) {
		double v = 0.1 + 0.2 * iy; /* 0.1 (keyboard) .. 0.9 (user) */
		double zw = (1.0 - v) * cfg.desk_near + v * cfg.desk_far;
		for (int ix = 0; ix < 7; ix++) {
			double u = 0.08 + (0.84 / 6.0) * ix; /* 0.08 (user's left) .. 0.92 (user's right) */
			double xw = (0.5 - u) * desk_w;
			double sx = 0.0, sy = 0.0;

			forward_project_equidistant(xw, 1.0, zw, cos_a, sin_a,
						    cx, cy, f_px, cfg.k1,
						    &sx, &sy);
			if (sx < 8 || sx > sw - 8 || sy < 8 || sy > sh - 8) {
				fprintf(stderr, "FAIL: grid (%d,%d) projected outside sensor (%.1f, %.1f)\n",
					ix, iy, sx, sy);
				return 1;
			}
			draw_dot_y(src, sw, sh, sx, sy, 1.2);
		}
	}

	cp = cpu_pipe_create();
	if (!cp || cpu_pipe_render_desk(cp, &g, src, sw, dst) < 0) {
		fprintf(stderr, "FAIL: cpu_pipe_render_desk failed\n");
		return 1;
	}

	for (int iy = 0; iy < 5; iy++) {
		double v = 0.1 + 0.2 * iy;
		double exp_y = v * DESK_OUT_HEIGHT;
		for (int ix = 0; ix < 7; ix++) {
			double u = 0.08 + (0.84 / 6.0) * ix;
			double exp_x = u * DESK_OUT_WIDTH;
			double got_x = 0.0, got_y = 0.0;
			double err;

			find_centroid(dst, DESK_OUT_WIDTH, DESK_OUT_HEIGHT,
				      exp_x, exp_y, 24, &got_x, &got_y);
			err = hypot(got_x - exp_x, got_y - exp_y);
			if (err > max_err_px)
				max_err_px = err;
			sum_err_px += err;
			n_pts++;
		}
	}
	double mean_err_px = sum_err_px / n_pts;

	/*
	 * 2. Synthetic asymmetric "F" orientation test:
	 * Place an upright "F" on the 3D desk in front of the user:
	 *   - top bar near keyboard: z = near + 0.20 * (far - near)
	 *   - bottom of stem near user: z = near + 0.80 * (far - near)
	 *   - vertical stem on user's left (+X in camera coords): x = +0.25 * desk_w
	 *   - top arm extending to user's right (-X): x = -0.25 * desk_w
	 *   - mid arm extending to x = -0.10 * desk_w at z = near + 0.50 * (far - near)
	 * Verify every landmark maps to exact right-side up output (u, v) AND
	 * bottom-right empty quadrant (0.75, 0.80) stays dark (non-mirrored, 0/90/180/270 distinct).
	 */
	memset(src, 16, (size_t)sw * sh);
	struct {
		const char *name;
		double xw;
		double zw;
		double exp_u;
		double exp_v;
	} f_pts[] = {
		{ "F_TL (stem top, near kbd, user left)",   0.25 * desk_w, cfg.desk_near + 0.20 * (cfg.desk_far - cfg.desk_near), 0.25, 0.20 },
		{ "F_TR (top arm tip, near kbd, user right)", -0.25 * desk_w, cfg.desk_near + 0.20 * (cfg.desk_far - cfg.desk_near), 0.75, 0.20 },
		{ "F_MID (mid arm tip, mid depth)",        -0.10 * desk_w, cfg.desk_near + 0.50 * (cfg.desk_far - cfg.desk_near), 0.60, 0.50 },
		{ "F_BL (stem base, near user, user left)", 0.25 * desk_w, cfg.desk_near + 0.80 * (cfg.desk_far - cfg.desk_near), 0.25, 0.80 },
	};
	for (size_t i = 0; i < sizeof(f_pts) / sizeof(f_pts[0]); i++) {
		double sx = 0.0, sy = 0.0;
		forward_project_equidistant(f_pts[i].xw, 1.0, f_pts[i].zw,
					    cos_a, sin_a, cx, cy, f_px, cfg.k1,
					    &sx, &sy);
		draw_dot_y(src, sw, sh, sx, sy, 1.2);
	}
	if (cpu_pipe_render_desk(cp, &g, src, sw, dst) < 0) {
		fprintf(stderr, "FAIL: cpu_pipe_render_desk (F orientation) failed\n");
		return 1;
	}

	double f_max_err = 0.0;
	int orient_ok = 1;
	printf("Orientation test (asymmetric upright 'F' on 3D desk -> output):\n");
	for (size_t i = 0; i < sizeof(f_pts) / sizeof(f_pts[0]); i++) {
		double exp_x = f_pts[i].exp_u * DESK_OUT_WIDTH;
		double exp_y = f_pts[i].exp_v * DESK_OUT_HEIGHT;
		double got_x = 0.0, got_y = 0.0;
		find_centroid(dst, DESK_OUT_WIDTH, DESK_OUT_HEIGHT,
			      exp_x, exp_y, 24, &got_x, &got_y);
		double err = hypot(got_x - exp_x, got_y - exp_y);
		if (err > f_max_err)
			f_max_err = err;
		printf("  %-42s exp=(%.1f, %.1f) got=(%.2f, %.2f) err=%.4f px\n",
		       f_pts[i].name, exp_x, exp_y, got_x, got_y, err);
		if (got_x < 0.0 || err >= 0.30)
			orient_ok = 0;
	}
	uint32_t br_x = (uint32_t)lround(0.75 * DESK_OUT_WIDTH);
	uint32_t br_y = (uint32_t)lround(0.80 * DESK_OUT_HEIGHT);
	uint8_t br_yval = dst[(size_t)br_y * DESK_OUT_WIDTH + br_x];
	printf("  %-42s pos=(%u, %u) Y=%u (expected 16 dark)\n",
	       "F_BR_EMPTY (bottom-right void)", br_x, br_y, br_yval);
	if (br_yval > 20)
		orient_ok = 0;

	/*
	 * 3. Circular lens-circle bounds test across all 10 lid angles
	 *    75..135 deg + 115 deg sitting-angle vertical row span check.
	 */
	static const float lid_angles[] = {
		75.0f, 85.0f, 95.0f, 100.0f, 105.0f,
		110.0f, 115.0f, 120.0f, 125.0f, 135.0f,
	};
	static const float bpts[][2] = {
		{ 0.0f, 0.0f }, { 0.25f, 0.0f }, { 0.5f, 0.0f },
		{ 0.75f, 0.0f }, { 1.0f, 0.0f },
		{ 0.0f, 0.5f }, { 0.5f, 0.5f }, { 1.0f, 0.5f },
		{ 0.0f, 1.0f }, { 0.5f, 1.0f }, { 1.0f, 1.0f },
	};
	int total_oob = 0;
	float global_max_rn = 0.0f;
	float lid115_span = 0.0f, lid115_ymin = 0.0f, lid115_ymax = 0.0f;
	float lid115_near = 0.0f, lid115_far = 0.0f;

	printf("Lid-angle circular bounds sweep (r_norm <= 0.908):\n");
	for (size_t a = 0; a < sizeof(lid_angles) / sizeof(lid_angles[0]); a++) {
		struct camerad_config lcfg;
		struct camerad_geom lg;
		int oob = 0;
		float max_rn = 0.0f, min_sy = (float)sh, max_sy = 0.0f;

		camerad_config_defaults(&lcfg);
		lcfg.pitch_deg = camerad_lid_angle_to_pitch(lid_angles[a], 0.0f);
		camerad_compute_geom(&lcfg, sw, sh, &lg);
		for (size_t i = 0; i < sizeof(bpts) / sizeof(bpts[0]); i++) {
			float su = 0.0f, sv = 0.0f, rn = 0.0f;
			if (!camerad_desk_map_uv_r(&lg, bpts[i][0], bpts[i][1],
						   &su, &sv, &rn) ||
			    su < 0.01f || su > 0.99f ||
			    sv < 0.01f || sv > 0.99f ||
			    rn > 0.908f) {
				oob++;
			} else {
				float sy = sv * (float)sh;
				if (rn > max_rn) max_rn = rn;
				if (sy < min_sy) min_sy = sy;
				if (sy > max_sy) max_sy = sy;
			}
		}
		if (max_rn > global_max_rn)
			global_max_rn = max_rn;
		total_oob += oob;
		printf("  lid=%3.0f deg pitch=%+5.1f near=%.3f far=%.3f sy=[%.1f..%.1f] span=%5.1f max_r_norm=%.4f oob=%d\n",
		       lid_angles[a], lcfg.pitch_deg, lg.desk_near, lg.desk_far,
		       min_sy, max_sy, max_sy - min_sy, max_rn, oob);
		if (fabsf(lid_angles[a] - 115.0f) < 0.1f) {
			lid115_near = lg.desk_near;
			lid115_far = lg.desk_far;
			lid115_ymin = min_sy;
			lid115_ymax = max_sy;
			lid115_span = max_sy - min_sy;
		}
	}

	/*
	 * 4. Verify Main Camera rectilinear pinhole projection (68-deg default):
	 *    - Center (0.5, 0.5) maps to optical center (1520.0, 1360.0) within 0.01 px
	 *    - Center pixel aspect ratio (d(sx)/du)/(d(sy)/dv) == 16/9 within 1e-4
	 *    - Straight 3D horizontal/vertical grid lines project to straight lines (< 0.05 px analytic, < 0.30 px rendered)
	 *    - All 4 corners strictly inside [0.05, 0.95]^2 and r_norm < 0.70 < 0.908
	 *    - Pitch tilt + non-zero k1/k2 match independent equidistant forward model (< 0.05 px)
	 *    - 1920x1080 preset0 fallback maps center & corners cleanly inside [0.05, 0.95]^2
	 *    - main_fov_deg = 0.0 falls back to legacy preset0 crop (176, 606, 2688, 1512) and 1080p identity
	 */
	struct camerad_config cfg_main_rect, cfg_main_pitch, cfg_main_legacy;
	struct camerad_geom gm_rect, gm_pitch, gm_fb, gm_leg3040, gm_leg1080;
	float msu = 0.0f, msv = 0.0f;
	const double main_aspect = (double)MAIN_OUT_WIDTH / (double)MAIN_OUT_HEIGHT;

	camerad_config_defaults(&cfg_main_rect);
	camerad_compute_geom(&cfg_main_rect, sw, sh, &gm_rect);

	if (!camerad_main_map_uv(&gm_rect, 0.5f, 0.5f, &msu, &msv)) {
		fprintf(stderr, "FAIL: main rectilinear center OOB\n");
		return 1;
	}
	double main_cen_err = hypot((double)msu * sw - 1520.0, (double)msv * sh - 1360.0);

	const float eps = 2e-3f;
	float su_l = 0.0f, sv_l = 0.0f, su_r = 0.0f, sv_r = 0.0f;
	float su_t = 0.0f, sv_t = 0.0f, su_b = 0.0f, sv_b = 0.0f;
	camerad_main_map_uv(&gm_rect, 0.5f - eps, 0.5f, &su_l, &sv_l);
	camerad_main_map_uv(&gm_rect, 0.5f + eps, 0.5f, &su_r, &sv_r);
	camerad_main_map_uv(&gm_rect, 0.5f, 0.5f - eps, &su_t, &sv_t);
	camerad_main_map_uv(&gm_rect, 0.5f, 0.5f + eps, &su_b, &sv_b);
	double dsx_du = ((double)su_r - (double)su_l) * (double)sw / (2.0 * eps);
	double dsy_dv = ((double)sv_b - (double)sv_t) * (double)sh / (2.0 * eps);
	double main_aspect_got = dsx_du / dsy_dv;
	double main_aspect_err = fabs(main_aspect_got - main_aspect);

	/* Analytic + end-to-end rendered 3D straight-line rectilinear verification */
	double f_rect_ref = 1.0 / tan((double)cfg_main_rect.main_fov_deg * (M_PI / 360.0));
	double main_grid_analytic_max = 0.0;
	uint8_t *main_dst = malloc((size_t)MAIN_OUT_WIDTH * MAIN_OUT_HEIGHT * 3u / 2u);
	if (!main_dst) {
		fprintf(stderr, "OOM\n");
		return 1;
	}
	memset(src, 16, (size_t)sw * sh);
	for (int iy = 0; iy < 5; iy++) {
		double v = 0.1 + 0.2 * iy;
		for (int ix = 0; ix < 7; ix++) {
			double u = 0.08 + (0.84 / 6.0) * ix;
			double rx = (u - 0.5) * 2.0;
			double ry = (v - 0.5) * 2.0 / main_aspect;
			double r_xy = hypot(rx, ry);
			double theta = atan2(r_xy, f_rect_ref);
			double t2 = theta * theta;
			double r_px = f_px * theta * (1.0 + cfg_main_rect.k1 * t2 + cfg_main_rect.k2 * t2 * t2);
			double sc = (r_xy > 1e-6) ? (r_px / r_xy) : 0.0;
			double ref_sx = cx + rx * sc;
			double ref_sy = cy + ry * sc;

			if (!camerad_main_map_uv(&gm_rect, (float)u, (float)v, &msu, &msv)) {
				fprintf(stderr, "FAIL: main rectilinear grid (%d,%d) OOB\n", ix, iy);
				return 1;
			}
			double aerr = hypot((double)msu * sw - ref_sx, (double)msv * sh - ref_sy);
			if (aerr > main_grid_analytic_max)
				main_grid_analytic_max = aerr;
			draw_dot_y(src, sw, sh, ref_sx, ref_sy, 1.5);
		}
	}
	if (cpu_pipe_render_main(cp, &gm_rect, src, sw, main_dst) < 0) {
		fprintf(stderr, "FAIL: cpu_pipe_render_main failed\n");
		return 1;
	}
	double main_render_max_err = 0.0;
	double main_hline_max_dev = 0.0;
	double main_vline_max_dev = 0.0;
	double grid_x[5][7], grid_y[5][7];
	for (int iy = 0; iy < 5; iy++) {
		double v = 0.1 + 0.2 * iy;
		double exp_y = v * MAIN_OUT_HEIGHT;
		for (int ix = 0; ix < 7; ix++) {
			double u = 0.08 + (0.84 / 6.0) * ix;
			double exp_x = u * MAIN_OUT_WIDTH;
			double gx = 0.0, gy = 0.0;
			find_centroid(main_dst, MAIN_OUT_WIDTH, MAIN_OUT_HEIGHT,
				      exp_x, exp_y, 24, &gx, &gy);
			grid_x[iy][ix] = gx;
			grid_y[iy][ix] = gy;
			double rerr = hypot(gx - exp_x, gy - exp_y);
			if (rerr > main_render_max_err)
				main_render_max_err = rerr;
		}
	}
	for (int iy = 0; iy < 5; iy++) {
		double y_min = grid_y[iy][0], y_max = grid_y[iy][0];
		for (int ix = 1; ix < 7; ix++) {
			if (grid_y[iy][ix] < y_min) y_min = grid_y[iy][ix];
			if (grid_y[iy][ix] > y_max) y_max = grid_y[iy][ix];
		}
		if (y_max - y_min > main_hline_max_dev)
			main_hline_max_dev = y_max - y_min;
	}
	for (int ix = 0; ix < 7; ix++) {
		double x_min = grid_x[0][ix], x_max = grid_x[0][ix];
		for (int iy = 1; iy < 5; iy++) {
			if (grid_x[iy][ix] < x_min) x_min = grid_x[iy][ix];
			if (grid_x[iy][ix] > x_max) x_max = grid_x[iy][ix];
		}
		if (x_max - x_min > main_vline_max_dev)
			main_vline_max_dev = x_max - x_min;
	}
	/* Verify neutral Rec.709 default pass-through (floor=0.0, gamma=1.0)
	 * AND optional custom tone curve override (floor=0.03, gamma=1.15) */
	size_t main_mid = (size_t)(MAIN_OUT_HEIGHT / 2u) * MAIN_OUT_WIDTH + (MAIN_OUT_WIDTH / 2u);
	memset(src, 16, (size_t)sw * sh);
	cpu_pipe_render_main(cp, &gm_rect, src, sw, main_dst);
	uint8_t my16 = main_dst[main_mid];
	memset(src, 53, (size_t)sw * sh);
	cpu_pipe_render_main(cp, &gm_rect, src, sw, main_dst);
	uint8_t my53 = main_dst[main_mid];
	memset(src, 120, (size_t)sw * sh);
	cpu_pipe_render_main(cp, &gm_rect, src, sw, main_dst);
	uint8_t my120 = main_dst[main_mid];
	memset(src, 235, (size_t)sw * sh);
	cpu_pipe_render_main(cp, &gm_rect, src, sw, main_dst);
	uint8_t my235 = main_dst[main_mid];

	struct camerad_config cfg_tone = cfg_main_rect;
	struct camerad_geom gm_tone;
	cfg_tone.main_black_floor = 0.03f;
	cfg_tone.main_gamma = 1.15f;
	camerad_compute_geom(&cfg_tone, sw, sh, &gm_tone);
	memset(src, 53, (size_t)sw * sh);
	cpu_pipe_render_main(cp, &gm_tone, src, sw, main_dst);
	uint8_t ty53 = main_dst[main_mid];
	memset(src, 120, (size_t)sw * sh);
	cpu_pipe_render_main(cp, &gm_tone, src, sw, main_dst);
	uint8_t ty120 = main_dst[main_mid];

	int main_tone_ok = (my16 == 16 && my53 == 53 && my120 == 120 && my235 == 235 &&
			    ty53 >= 38 && ty53 <= 41 && ty120 >= 104 && ty120 <= 107);
	printf("Main neutral Rec.709 (floor=0.00 gamma=1.00): Y(16=%u, 53=%u, 120=%u, 235=%u); optional tone(0.03,1.15): Y(53=%u, 120=%u) ok=%d\n",
	       my16, my53, my120, my235, ty53, ty120, main_tone_ok);

	free(main_dst);

	/* Corners check at main_fov_deg=68.0 */
	static const float main_corners[4][2] = {
		{ 0.0f, 0.0f }, { 1.0f, 0.0f },
		{ 0.0f, 1.0f }, { 1.0f, 1.0f },
	};
	int main_corners_ok = 1;
	double main_corner_max_rn = 0.0;
	for (int c = 0; c < 4; c++) {
		float cu = 0.0f, cv = 0.0f;
		if (!camerad_main_map_uv(&gm_rect, main_corners[c][0], main_corners[c][1], &cu, &cv) ||
		    cu <= 0.05f || cu >= 0.95f || cv <= 0.05f || cv >= 0.95f)
			main_corners_ok = 0;
		double rn = hypot((double)cu * sw - cx, (double)cv * sh - cy) / (0.5 * (double)sw);
		if (rn > main_corner_max_rn)
			main_corner_max_rn = rn;
		if (rn >= 0.70)
			main_corners_ok = 0;
	}

	/* Pitch + k1/k2 analytic check */
	camerad_config_defaults(&cfg_main_pitch);
	cfg_main_pitch.main_pitch_deg = 8.0f;
	cfg_main_pitch.k1 = 0.04f;
	cfg_main_pitch.k2 = -0.015f;
	camerad_compute_geom(&cfg_main_pitch, sw, sh, &gm_pitch);
	double pr = 8.0 * (M_PI / 180.0);
	double cp_ref = cos(pr), sp_ref = sin(pr);
	double main_pitch_max_err = 0.0;
	for (int iy = 0; iy < 3; iy++) {
		double v = 0.15 + 0.35 * iy;
		for (int ix = 0; ix < 3; ix++) {
			double u = 0.15 + 0.35 * ix;
			double rx = (u - 0.5) * 2.0;
			double ry = (v - 0.5) * 2.0 / main_aspect;
			double ry2 = cp_ref * ry - sp_ref * f_rect_ref;
			double rz2 = sp_ref * ry + cp_ref * f_rect_ref;
			double r_xy = hypot(rx, ry2);
			double theta = atan2(r_xy, rz2);
			double t2 = theta * theta;
			double r_px = f_px * theta * (1.0 + 0.04 * t2 - 0.015 * t2 * t2);
			double sc = (r_xy > 1e-6) ? (r_px / r_xy) : 0.0;
			double ref_sx = cx + rx * sc;
			double ref_sy = cy + ry2 * sc;
			if (!camerad_main_map_uv(&gm_pitch, (float)u, (float)v, &msu, &msv)) {
				fprintf(stderr, "FAIL: main pitch/k1/k2 (%d,%d) OOB\n", ix, iy);
				return 1;
			}
			double perr = hypot((double)msu * sw - ref_sx, (double)msv * sh - ref_sy);
			if (perr > main_pitch_max_err)
				main_pitch_max_err = perr;
		}
	}

	/* 1920x1080 preset0 fallback in rectilinear mode */
	camerad_compute_geom(&cfg_main_rect, MAIN_OUT_WIDTH, MAIN_OUT_HEIGHT, &gm_fb);
	int main_fb_ok = 1;
	if (!camerad_main_map_uv(&gm_fb, 0.5f, 0.5f, &msu, &msv) ||
	    fabs((double)msu - 0.5) > 1e-4 ||
	    fabs((double)msv - ((1360.0 - 684.0) / 1512.0)) > 1e-4)
		main_fb_ok = 0;
	for (int c = 0; c < 4; c++) {
		float cu = 0.0f, cv = 0.0f;
		if (!camerad_main_map_uv(&gm_fb, main_corners[c][0], main_corners[c][1], &cu, &cv) ||
		    cu <= 0.05f || cu >= 0.95f || cv <= 0.05f || cv >= 0.95f)
			main_fb_ok = 0;
	}

	/* Legacy fallback: main_fov_deg = 0.0 matches preset0 (176, 684, 2688, 1512) & 1080p identity */
	camerad_config_defaults(&cfg_main_legacy);
	cfg_main_legacy.main_fov_deg = 0.0f;
	camerad_compute_geom(&cfg_main_legacy, sw, sh, &gm_leg3040);
	camerad_main_map_uv(&gm_leg3040, 0.0f, 0.0f, &msu, &msv);
	double crop_err_tl = hypot((double)msu * sw - 176.0, (double)msv * sh - 684.0);
	camerad_main_map_uv(&gm_leg3040, 1.0f, 1.0f, &msu, &msv);
	double crop_err_br = hypot((double)msu * sw - (176.0 + 2688.0), (double)msv * sh - (684.0 + 1512.0));

	camerad_compute_geom(&cfg_main_legacy, MAIN_OUT_WIDTH, MAIN_OUT_HEIGHT, &gm_leg1080);
	float l0u = 0.0f, l0v = 0.0f, l1u = 0.0f, l1v = 0.0f;
	int legacy_ok = (gm_leg3040.main_f_rect == 0.0f &&
			 gm_leg1080.main_f_rect == 0.0f &&
			 camerad_main_map_uv(&gm_leg1080, 0.0f, 0.0f, &l0u, &l0v) &&
			 camerad_main_map_uv(&gm_leg1080, 1.0f, 1.0f, &l1u, &l1v) &&
			 fabsf(l0u) < 1e-5f && fabsf(l0v) < 1e-5f &&
			 fabsf(l1u - 1.0f) < 1e-5f && fabsf(l1v - 1.0f) < 1e-5f);

	/*
	 * 5. Apple H17 0x7002 (ver 0xc306) factory lens calibration parser &
	 *    rectilinear projection verification:
	 *    - Synthetic probe-time blob (unset +0x880/+0x890) derives cx/cy cleanly
	 *    - Center maps to (cx_px, cy_px) within 0.01 px
	 *    - 7x5 straight 3D grid projects to straight lines (< 0.05 px analytic, < 0.30 px rendered)
	 *    - 68-deg HFOV samples >2000x1100 sensor pixels (true supersampling > 1080p)
	 *    - Wide FOV (100 deg) past polynomial fold-back safely falls back to equidistant
	 *    - Truncated/bad-version blobs are rejected
	 */
	int factory_ok = 1;
	double fac_cen_err = 999.0, fac_analytic_max = 999.0, fac_render_max = 999.0;
	double fac_span_x = 0.0, fac_span_y = 0.0;
	{
		uint8_t blob[4376];
		struct isp_lens_calib cal;
		uint32_t ver = 0xc306u;
		double fx_mm = 1.371772289;
		double fy_mm = 1.367100000;
		double cx_mm = 0.00687778;
		double cy_mm = -0.13568497;
		double pitch_mm = 0.00089990234;
		double ref_radius_mm = 1.3844367;
		static const double poly[8] = {
			0.0, -9.395953, 3.825745, 15.921083,
			-14.783312, 4.167458, -0.047827, -0.094569
		};
		memset(blob, 0, sizeof(blob));
		memcpy(blob + 0x0010, &ver, 4);
		memcpy(blob + 0x0014, &fx_mm, 8);
		memcpy(blob + 0x001c, &fy_mm, 8);
		memcpy(blob + 0x0024, &cx_mm, 8);
		memcpy(blob + 0x002c, &cy_mm, 8);
		for (int i = 0; i < 8; i++)
			memcpy(blob + 0x0044 + (size_t)i * 8u, &poly[i], 8);
		memcpy(blob + 0x019c, &ref_radius_mm, 8);
		memcpy(blob + 0x06f0, &pitch_mm, 8);
		/* Leave +0x880/+0x890 unset (like probe-time blob) */
		uint32_t bad_aw = 21586u, bad_ah = 21323u;
		memcpy(blob + 0x0880, &bad_aw, 4);
		memcpy(blob + 0x0884, &bad_ah, 4);

		if (camerad_parse_distortion_blob(&cal, blob, sizeof(blob)) != 0 ||
		    !cal.valid ||
		    fabs(cal.cx_px - (1519.0 + 0.00687778 / 0.00089990234)) > 0.05 ||
		    fabs(cal.cy_px - (1511.0 - 0.13568497 / 0.00089990234)) > 0.05) {
			factory_ok = 0;
		}
		/* Reject truncated and bad-version blobs */
		if (camerad_parse_distortion_blob(&cal, blob, 64) == 0)
			factory_ok = 0;
		uint32_t bad_ver = 0x1234u;
		memcpy(blob + 0x0010, &bad_ver, 4);
		if (camerad_parse_distortion_blob(&cal, blob, sizeof(blob)) == 0)
			factory_ok = 0;
		memcpy(blob + 0x0010, &ver, 4);
		camerad_parse_distortion_blob(&cal, blob, sizeof(blob));

		struct camerad_config cfg_fac;
		struct camerad_geom gm_fac;
		camerad_config_defaults(&cfg_fac);
		cfg_fac.calib = cal;
		camerad_compute_geom(&cfg_fac, sw, sh, &gm_fac);
		if (!gm_fac.main_use_factory)
			factory_ok = 0;

		float fsu = 0.0f, fsv = 0.0f;
		if (!camerad_main_map_uv(&gm_fac, 0.5f, 0.5f, &fsu, &fsv))
			factory_ok = 0;
		fac_cen_err = hypot((double)fsu * sw - cal.cx_px, (double)fsv * sh - cal.cy_px);

		float u0 = 0.0f, v0 = 0.0f, u1 = 0.0f, v1 = 0.0f;
		camerad_main_map_uv(&gm_fac, 0.0f, 0.5f, &u0, &v0);
		camerad_main_map_uv(&gm_fac, 1.0f, 0.5f, &u1, &v1);
		fac_span_x = (double)(u1 - u0) * sw;
		camerad_main_map_uv(&gm_fac, 0.5f, 0.0f, &u0, &v0);
		camerad_main_map_uv(&gm_fac, 0.5f, 1.0f, &u1, &v1);
		fac_span_y = (double)(v1 - v0) * sh;
		if (fac_span_x < 2000.0 || fac_span_y < 1100.0)
			factory_ok = 0;

		/* 7x5 straight-line rectilinear grid check with factory polynomial */
		uint8_t *fac_dst = malloc((size_t)MAIN_OUT_WIDTH * MAIN_OUT_HEIGHT * 3u / 2u);
		if (!fac_dst)
			return 1;
		memset(src, 16, (size_t)sw * sh);
		fac_analytic_max = 0.0;
		for (int iy = 0; iy < 5; iy++) {
			double v = 0.1 + 0.2 * iy;
			for (int ix = 0; ix < 7; ix++) {
				double u = 0.08 + (0.84 / 6.0) * ix;
				double rx = (u - 0.5) * 2.0;
				double ry = (v - 0.5) * 2.0 / main_aspect;
				double dx = (double)cal.fx_mm * (rx / f_rect_ref);
				double dy = (double)cal.fy_mm * (ry / f_rect_ref);
				double r2 = dx * dx + dy * dy;
				double p = poly[7];
				for (int k = 6; k >= 0; k--)
					p = p * r2 + poly[k];
				double sc = 1.0 + 0.01 * p;
				double ref_sx = cal.cx_px + (dx * sc) / cal.pitch_mm;
				double ref_sy = cal.cy_px + (dy * sc) / cal.pitch_mm;
				if (!camerad_main_map_uv(&gm_fac, (float)u, (float)v, &fsu, &fsv))
					factory_ok = 0;
				double aerr = hypot((double)fsu * sw - ref_sx, (double)fsv * sh - ref_sy);
				if (aerr > fac_analytic_max)
					fac_analytic_max = aerr;
				draw_dot_y(src, sw, sh, ref_sx, ref_sy, 1.5);
			}
		}
		if (cpu_pipe_render_main(cp, &gm_fac, src, sw, fac_dst) < 0)
			factory_ok = 0;
		fac_render_max = 0.0;
		for (int iy = 0; iy < 5; iy++) {
			double v = 0.1 + 0.2 * iy;
			double exp_y = v * MAIN_OUT_HEIGHT;
			for (int ix = 0; ix < 7; ix++) {
				double u = 0.08 + (0.84 / 6.0) * ix;
				double exp_x = u * MAIN_OUT_WIDTH;
				double gx = 0.0, gy = 0.0;
				find_centroid(fac_dst, MAIN_OUT_WIDTH, MAIN_OUT_HEIGHT,
					      exp_x, exp_y, 24, &gx, &gy);
				double rerr = hypot(gx - exp_x, gy - exp_y);
				if (rerr > fac_render_max)
					fac_render_max = rerr;
			}
		}
		free(fac_dst);

		/* Wide FOV (100 deg) must clamp cleanly inside monotonic image circle */
		cfg_fac.main_fov_deg = 100.0f;
		camerad_compute_geom(&cfg_fac, sw, sh, &gm_fac);
		double f_rect_100 = 1.0 / tan(100.0 * (M_PI / 360.0));
		if (!gm_fac.main_use_factory || (double)gm_fac.main_f_rect <= f_rect_100 + 0.05)
			factory_ok = 0;
		for (int c = 0; c < 4; c++) {
			float cu = 0.0f, cv = 0.0f;
			if (!camerad_main_map_uv(&gm_fac, main_corners[c][0], main_corners[c][1], &cu, &cv) ||
			    cu < 0.01f || cu > 0.99f || cv < 0.01f || cv > 0.99f)
				factory_ok = 0;
		}

		/* Live sysfs auto-load check when running on J604 hardware */
		struct isp_lens_calib live_cal;
		if (camerad_load_lens_calib(&live_cal, "auto") == 0) {
			printf("Live sysfs 0x7002 calib loaded: fx=%.4fmm fy=%.4fmm center=(%.2f,%.2f) ref_r=%.4fmm\n",
			       live_cal.fx_mm, live_cal.fy_mm,
			       live_cal.cx_px, live_cal.cy_px, live_cal.ref_radius_mm);
		}
		if (fac_cen_err >= 0.01 || fac_analytic_max >= 0.05 || fac_render_max >= 0.30)
			factory_ok = 0;
	}

	printf("Grid warp accuracy over %d points: mean_err=%.4f px (< 0.10), max_err=%.4f px (< 0.30)\n",
	       n_pts, mean_err_px, max_err_px);
	printf("Orientation 'F' max landmark err=%.4f px (< 0.30), orient_ok=%d\n",
	       f_max_err, orient_ok);
	printf("115-deg sitting angle: near=%.3f far=%.3f sy=[%.1f..%.1f] span=%.1f px (>= 260)\n",
	       lid115_near, lid115_far, lid115_ymin, lid115_ymax, lid115_span);
	printf("Main rectilinear (68 deg): center_err=%.5f px (< 0.01), aspect=%.6f (err=%.6f < 1e-4)\n",
	       main_cen_err, main_aspect_got, main_aspect_err);
	printf("Main rectilinear 3D grid: analytic_max=%.5f px (< 0.05), render_max=%.4f px (< 0.30), hline_dev=%.4f px, vline_dev=%.4f px\n",
	       main_grid_analytic_max, main_render_max_err, main_hline_max_dev, main_vline_max_dev);
	printf("Main rectilinear corners: ok=%d max_r_norm=%.4f (< 0.70), pitch+k1/k2_err=%.5f px (< 0.05), fb1080_ok=%d\n",
	       main_corners_ok, main_corner_max_rn, main_pitch_max_err, main_fb_ok);
	printf("Main legacy (fov=0) preset0 crop error: TL=%.4f px, BR=%.4f px, legacy_ok=%d\n",
	       crop_err_tl, crop_err_br, legacy_ok);
	printf("Main factory 0x7002 (68 deg): ok=%d center_err=%.5f px (< 0.01) analytic=%.5f px (< 0.05) render=%.4f px (< 0.30) sensor_span=%.1fx%.1f px\n",
	       factory_ok, fac_cen_err, fac_analytic_max, fac_render_max, fac_span_x, fac_span_y);

	cpu_pipe_destroy(cp);
	free(src);
	free(dst);

	if (total_oob != 0 || global_max_rn > 0.908f ||
	    lid115_span < 260.0f || !orient_ok ||
	    mean_err_px >= 0.10 || max_err_px >= 0.30 ||
	    main_cen_err >= 0.01 || main_aspect_err >= 1e-4 ||
	    main_grid_analytic_max >= 0.05 || main_render_max_err >= 0.30 ||
	    main_hline_max_dev >= 0.30 || main_vline_max_dev >= 0.30 ||
	    !main_tone_ok || !factory_ok ||
	    !main_corners_ok || main_pitch_max_err >= 0.05 || !main_fb_ok ||
	    !legacy_ok || crop_err_tl > 0.01 || crop_err_br > 0.01) {
		fprintf(stderr, "HOMOGRAPHY TEST FAILED\n");
		return 1;
	}
	printf("HOMOGRAPHY TEST PASSED\n");
	return 0;
}

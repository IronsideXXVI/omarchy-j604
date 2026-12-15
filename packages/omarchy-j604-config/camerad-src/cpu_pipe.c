/* SPDX-License-Identifier: MIT */
#include "camerad.h"

#include <errno.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

/*
 * Fixed-point 16.4 coordinate LUT entry for fast CPU fallback bilinear warp.
 * x_fp == -1 marks an out-of-bounds pixel (clamped to Rec.709 limited black).
 */
struct lut_entry {
	int32_t x_fp;
	int32_t y_fp;
	float r_norm;
};

struct lut_cache {
	struct camerad_geom geom;
	bool valid;
	struct lut_entry *y_lut;
	struct lut_entry *uv_lut;
	uint32_t out_w;
	uint32_t out_h;
};

struct cpu_pipe {
	struct lut_cache main_cache;
	struct lut_cache desk_cache;
};

static bool geom_same(const struct camerad_geom *a, const struct camerad_geom *b)
{
	return memcmp(a, b, sizeof(*a)) == 0;
}

static inline float clampf(float x, float lo, float hi)
{
	if (x < lo)
		return lo;
	if (x > hi)
		return hi;
	return x;
}

static int build_lut(struct lut_cache *c, const struct camerad_geom *g,
		     uint32_t out_w, uint32_t out_h, bool is_desk)
{
	size_t y_n = (size_t)out_w * out_h;
	size_t uv_w = out_w / 2u;
	size_t uv_h = out_h / 2u;
	size_t uv_n = uv_w * uv_h;

	if (c->valid && c->out_w == out_w && c->out_h == out_h &&
	    geom_same(&c->geom, g))
		return 0;

	if (!c->y_lut || c->out_w != out_w || c->out_h != out_h) {
		free(c->y_lut);
		free(c->uv_lut);
		c->y_lut = malloc(y_n * sizeof(*c->y_lut));
		c->uv_lut = malloc(uv_n * sizeof(*c->uv_lut));
		if (!c->y_lut || !c->uv_lut) {
			free(c->y_lut);
			free(c->uv_lut);
			c->y_lut = NULL;
			c->uv_lut = NULL;
			c->valid = false;
			return -ENOMEM;
		}
		c->out_w = out_w;
		c->out_h = out_h;
	}

	for (uint32_t y = 0; y < out_h; y++) {
		float v = ((float)y + 0.5f) / (float)out_h;
		struct lut_entry *row = c->y_lut + (size_t)y * out_w;

		for (uint32_t x = 0; x < out_w; x++) {
			float u = ((float)x + 0.5f) / (float)out_w;
			float su = 0.0f, sv = 0.0f, r_norm = 0.0f;
			bool ok = is_desk
				? camerad_desk_map_uv_r(g, u, v, &su, &sv, &r_norm)
				: camerad_main_map_uv(g, u, v, &su, &sv);
			if (!ok) {
				row[x].x_fp = -1;
				row[x].y_fp = -1;
				row[x].r_norm = 0.0f;
			} else {
				float px = su * (float)g->src_w - 0.5f;
				float py = sv * (float)g->src_h - 0.5f;
				if (px < 0.0f)
					px = 0.0f;
				if (py < 0.0f)
					py = 0.0f;
				if (px > (float)(g->src_w - 1u))
					px = (float)(g->src_w - 1u);
				if (py > (float)(g->src_h - 1u))
					py = (float)(g->src_h - 1u);
				row[x].x_fp = (int32_t)(px * 16.0f + 0.5f);
				row[x].y_fp = (int32_t)(py * 16.0f + 0.5f);
				row[x].r_norm = r_norm;
			}
		}
	}

	for (uint32_t y = 0; y < uv_h; y++) {
		float v = ((float)y + 0.5f) / (float)uv_h;
		struct lut_entry *row = c->uv_lut + (size_t)y * uv_w;
		uint32_t src_uv_w = g->src_w / 2u;
		uint32_t src_uv_h = g->src_h / 2u;

		for (uint32_t x = 0; x < uv_w; x++) {
			float u = ((float)x + 0.5f) / (float)uv_w;
			float su = 0.0f, sv = 0.0f;
			bool ok = is_desk ? camerad_desk_map_uv(g, u, v, &su, &sv)
					  : camerad_main_map_uv(g, u, v, &su, &sv);
			if (!ok) {
				row[x].x_fp = -1;
				row[x].y_fp = -1;
				row[x].r_norm = 0.0f;
			} else {
				float px = su * (float)src_uv_w - 0.5f;
				float py = sv * (float)src_uv_h - 0.5f;
				if (px < 0.0f)
					px = 0.0f;
				if (py < 0.0f)
					py = 0.0f;
				if (px > (float)(src_uv_w - 1u))
					px = (float)(src_uv_w - 1u);
				if (py > (float)(src_uv_h - 1u))
					py = (float)(src_uv_h - 1u);
				row[x].x_fp = (int32_t)(px * 16.0f + 0.5f);
				row[x].y_fp = (int32_t)(py * 16.0f + 0.5f);
				row[x].r_norm = 0.0f;
			}
		}
	}

	c->geom = *g;
	c->valid = true;
	return 0;
}

static inline uint8_t clamp_u8(int v, int lo, int hi)
{
	if (v < lo)
		return (uint8_t)lo;
	if (v > hi)
		return (uint8_t)hi;
	return (uint8_t)v;
}

static inline float sample_y_bilinear_f(const uint8_t *src_y,
					uint32_t src_w, uint32_t src_h,
					uint32_t src_stride,
					int32_t xfp, int32_t yfp)
{
	int32_t max_xfp = (int32_t)((src_w - 1u) << 4);
	int32_t max_yfp = (int32_t)((src_h - 1u) << 4);
	uint32_t x0, y0, x1, y1, fx, fy;
	uint32_t p00, p10, p01, p11, num;

	if (xfp < 0)
		xfp = 0;
	else if (xfp > max_xfp)
		xfp = max_xfp;
	if (yfp < 0)
		yfp = 0;
	else if (yfp > max_yfp)
		yfp = max_yfp;

	x0 = (uint32_t)(xfp >> 4);
	y0 = (uint32_t)(yfp >> 4);
	fx = (uint32_t)(xfp & 15);
	fy = (uint32_t)(yfp & 15);
	x1 = (x0 + 1u < src_w) ? (x0 + 1u) : x0;
	y1 = (y0 + 1u < src_h) ? (y0 + 1u) : y0;

	p00 = src_y[(size_t)y0 * src_stride + x0];
	p10 = src_y[(size_t)y0 * src_stride + x1];
	p01 = src_y[(size_t)y1 * src_stride + x0];
	p11 = src_y[(size_t)y1 * src_stride + x1];

	num = (16u - fx) * (16u - fy) * p00 +
	      fx * (16u - fy) * p10 +
	      (16u - fx) * fy * p01 +
	      fx * fy * p11;
	return (float)num * (1.0f / (256.0f * 255.0f));
}

static void warp_plane_y(const struct lut_cache *c, const uint8_t *src_y,
			 uint32_t src_w, uint32_t src_h, uint32_t src_stride,
			 float desk_sharpen, float desk_lift, float desk_contrast,
			 float main_black_floor, float main_gamma,
			 uint8_t *dst_y)
{
	uint32_t out_w = c->out_w;
	uint32_t out_h = c->out_h;
	bool do_sharp = desk_sharpen > 0.001f;
	bool do_lift = desk_lift > 0.001f;
	bool do_contrast = desk_contrast > 0.001f;
	bool do_tone = do_lift || do_contrast;
	bool do_main_floor = main_black_floor > 0.0f;
	bool do_main_gamma = fabsf(main_gamma - 1.0f) > 1e-4f;
	bool do_main_tone = do_main_floor || do_main_gamma;

	for (uint32_t y = 0; y < out_h; y++) {
		const struct lut_entry *lrow = c->y_lut + (size_t)y * out_w;
		uint8_t *drow = dst_y + (size_t)y * out_w;
		float v = ((float)y + 0.5f) / (float)out_h;
		float persp = 1.0f + 0.25f * v;

		for (uint32_t x = 0; x < out_w; x++) {
			int32_t xfp = lrow[x].x_fp;
			int32_t yfp = lrow[x].y_fp;
			float yf;

			if (xfp < 0) {
				drow[x] = 16;
				continue;
			}

			yf = sample_y_bilinear_f(src_y, src_w, src_h, src_stride,
						 xfp, yfp);

			if (do_sharp) {
				float e = sample_y_bilinear_f(src_y, src_w, src_h,
							      src_stride, xfp + 16, yfp);
				float w = sample_y_bilinear_f(src_y, src_w, src_h,
							      src_stride, xfp - 16, yfp);
				float s = sample_y_bilinear_f(src_y, src_w, src_h,
							      src_stride, xfp, yfp + 16);
				float n = sample_y_bilinear_f(src_y, src_w, src_h,
							      src_stride, xfp, yfp - 16);
				float blur = 0.25f * (n + s + e + w);
				float detail = yf - blur;
				float t = clampf((fabsf(detail) - (1.2f / 255.0f)) /
						 ((4.0f - 1.2f) / 255.0f),
						 0.0f, 1.0f);
				float core = t * t * (3.0f - 2.0f * t);
				float y_sharp = yf + desk_sharpen * persp * detail * core;
				float lo = yf, hi = yf;

				if (n < lo) lo = n;
				if (s < lo) lo = s;
				if (e < lo) lo = e;
				if (w < lo) lo = w;
				if (n > hi) hi = n;
				if (s > hi) hi = s;
				if (e > hi) hi = e;
				if (w > hi) hi = w;
				yf = clampf(y_sharp, lo - 0.045f, hi + 0.045f);
			}

			if (do_tone) {
				float L = clampf((yf - (16.0f / 255.0f)) *
						 (255.0f / 219.0f),
						 0.0f, 1.0f);
				if (do_lift) {
					float rn = lrow[x].r_norm;
					float rn2 = rn * rn;
					if (rn2 > 1.0f)
						rn2 = 1.0f;
					float vig = 0.50f + 0.80f * rn2;
					float gain = 1.0f + 1.85f * desk_lift * vig;
					L = (gain * L) / (1.0f + (gain - 1.0f) * L);
				}
				if (do_contrast) {
					L = clampf(L + desk_contrast * L * (1.0f - L) *
						   (2.0f * L - 1.0f),
						   0.0f, 1.0f);
				}
				yf = L * (219.0f / 255.0f) + (16.0f / 255.0f);
			}

			if (do_main_tone) {
				float t = clampf((yf - (16.0f / 255.0f)) *
						 (255.0f / 219.0f),
						 0.0f, 1.0f);
				if (do_main_floor)
					t = clampf((t - main_black_floor) /
						   (1.0f - main_black_floor),
						   0.0f, 1.0f);
				if (do_main_gamma && t > 0.0f)
					t = powf(t, main_gamma);
				yf = (16.0f / 255.0f) + t * (219.0f / 255.0f);
			}

			drow[x] = clamp_u8((int)lroundf(yf * 255.0f), 16, 235);
		}
	}
}

static void warp_plane_uv(const struct lut_cache *c, const uint8_t *src_uv,
			  uint32_t src_w, uint32_t src_h, uint32_t src_stride,
			  float chroma_scale, uint8_t *dst_uv)
{
	uint32_t out_uv_w = c->out_w / 2u;
	uint32_t out_uv_h = c->out_h / 2u;
	uint32_t src_uv_w = src_w / 2u;
	uint32_t src_uv_h = src_h / 2u;
	bool scale_chroma = fabsf(chroma_scale - 1.0f) > 1e-4f;

	for (uint32_t y = 0; y < out_uv_h; y++) {
		const struct lut_entry *lrow = c->uv_lut + (size_t)y * out_uv_w;
		uint8_t *drow = dst_uv + (size_t)y * c->out_w;

		for (uint32_t x = 0; x < out_uv_w; x++) {
			int32_t xfp = lrow[x].x_fp;
			int32_t yfp = lrow[x].y_fp;
			uint32_t x0, y0, x1, y1, fx, fy;
			const uint8_t *r0, *r1;
			uint32_t unum, vnum;
			int ui, vi;

			if (xfp < 0) {
				drow[2u * x] = 128;
				drow[2u * x + 1u] = 128;
				continue;
			}
			x0 = (uint32_t)(xfp >> 4);
			y0 = (uint32_t)(yfp >> 4);
			fx = (uint32_t)(xfp & 15);
			fy = (uint32_t)(yfp & 15);
			x1 = (x0 + 1u < src_uv_w) ? (x0 + 1u) : x0;
			y1 = (y0 + 1u < src_uv_h) ? (y0 + 1u) : y0;

			r0 = src_uv + (size_t)y0 * src_stride;
			r1 = src_uv + (size_t)y1 * src_stride;

			unum = (16u - fx) * (16u - fy) * r0[2u * x0] +
			       fx * (16u - fy) * r0[2u * x1] +
			       (16u - fx) * fy * r1[2u * x0] +
			       fx * fy * r1[2u * x1];
			vnum = (16u - fx) * (16u - fy) * r0[2u * x0 + 1u] +
			       fx * (16u - fy) * r0[2u * x1 + 1u] +
			       (16u - fx) * fy * r1[2u * x0 + 1u] +
			       fx * fy * r1[2u * x1 + 1u];

			if (scale_chroma) {
				float uf = (float)unum * (1.0f / 256.0f);
				float vf = (float)vnum * (1.0f / 256.0f);
				ui = (int)lroundf(128.0f + (uf - 128.0f) * chroma_scale);
				vi = (int)lroundf(128.0f + (vf - 128.0f) * chroma_scale);
			} else {
				ui = (int)((unum + 128u) >> 8);
				vi = (int)((vnum + 128u) >> 8);
			}

			drow[2u * x] = clamp_u8(ui, 16, 240);
			drow[2u * x + 1u] = clamp_u8(vi, 16, 240);
		}
	}
}

struct cpu_pipe *cpu_pipe_create(void)
{
	return calloc(1, sizeof(struct cpu_pipe));
}

void cpu_pipe_destroy(struct cpu_pipe *cp)
{
	if (!cp)
		return;
	free(cp->main_cache.y_lut);
	free(cp->main_cache.uv_lut);
	free(cp->desk_cache.y_lut);
	free(cp->desk_cache.uv_lut);
	free(cp);
}

int cpu_pipe_render_main(struct cpu_pipe *cp, const struct camerad_geom *g,
			 const uint8_t *src_nv12, uint32_t src_stride,
			 uint8_t *out_nv12)
{
	int rc;

	if (!cp || !g || !src_nv12 || !out_nv12)
		return -EINVAL;
	rc = build_lut(&cp->main_cache, g, MAIN_OUT_WIDTH, MAIN_OUT_HEIGHT, false);
	if (rc < 0)
		return rc;
	warp_plane_y(&cp->main_cache, src_nv12, g->src_w, g->src_h, src_stride,
		     0.0f, 0.0f, 0.0f, g->main_black_floor, g->main_gamma,
		     out_nv12);
	warp_plane_uv(&cp->main_cache, src_nv12 + (size_t)src_stride * g->src_h,
		      g->src_w, g->src_h, src_stride, 1.0f,
		      out_nv12 + (size_t)MAIN_OUT_WIDTH * MAIN_OUT_HEIGHT);
	return 0;
}

int cpu_pipe_render_desk(struct cpu_pipe *cp, const struct camerad_geom *g,
			 const uint8_t *src_nv12, uint32_t src_stride,
			 uint8_t *out_nv12)
{
	int rc;

	if (!cp || !g || !src_nv12 || !out_nv12)
		return -EINVAL;
	rc = build_lut(&cp->desk_cache, g, DESK_OUT_WIDTH, DESK_OUT_HEIGHT, true);
	if (rc < 0)
		return rc;
	warp_plane_y(&cp->desk_cache, src_nv12, g->src_w, g->src_h, src_stride,
		     g->desk_sharpen, g->desk_lift, g->desk_contrast,
		     0.0f, 1.0f, out_nv12);
	warp_plane_uv(&cp->desk_cache, src_nv12 + (size_t)src_stride * g->src_h,
		      g->src_w, g->src_h, src_stride, g->desk_chroma,
		      out_nv12 + (size_t)DESK_OUT_WIDTH * DESK_OUT_HEIGHT);
	return 0;
}

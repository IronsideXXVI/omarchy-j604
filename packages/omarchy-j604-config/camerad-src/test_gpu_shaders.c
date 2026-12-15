/* SPDX-License-Identifier: MIT */
#define _GNU_SOURCE
#include "camerad.h"

#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl3.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/*
 * Include gpu_pipe.c directly to test the exact shaders, FBO targets,
 * and render passes on either hardware DRM/GBM (/dev/dri/renderD128)
 * or Mesa's surfaceless software renderer (EGL_PLATFORM_SURFACELESS_MESA).
 */
#include "gpu_pipe.c"

static double now_ms(void)
{
	struct timespec ts;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec * 1e-6;
}

static struct gpu_pipe *create_surfaceless_gpu_pipe(void)
{
	struct gpu_pipe *gp = calloc(1, sizeof(*gp));
	EGLint major = 0, minor = 0, ncfg = 0;
	EGLConfig cfg = NULL;
	static const EGLint cfg_attribs[] = {
		EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT,
		EGL_NONE
	};
	static const EGLint ctx_attribs[] = {
		EGL_CONTEXT_CLIENT_VERSION, 3,
		EGL_NONE
	};
	PFNEGLGETPLATFORMDISPLAYEXTPROC get_platform_display =
		(PFNEGLGETPLATFORMDISPLAYEXTPROC)eglGetProcAddress("eglGetPlatformDisplayEXT");

	if (!gp)
		return NULL;
	gp->drm_fd = -1;
	gp->dpy = get_platform_display
		? get_platform_display(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, NULL)
		: eglGetDisplay(EGL_DEFAULT_DISPLAY);
	if (gp->dpy == EGL_NO_DISPLAY || !eglInitialize(gp->dpy, &major, &minor)) {
		fprintf(stderr, "surfaceless EGL init failed: 0x%x\n", eglGetError());
		free(gp);
		return NULL;
	}
	eglBindAPI(EGL_OPENGL_ES_API);
	eglChooseConfig(gp->dpy, cfg_attribs, &cfg, 1, &ncfg);
	gp->ctx = eglCreateContext(gp->dpy, cfg, EGL_NO_CONTEXT, ctx_attribs);
	if (gp->ctx == EGL_NO_CONTEXT ||
	    !eglMakeCurrent(gp->dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, gp->ctx)) {
		fprintf(stderr, "surfaceless GLES3 context failed: 0x%x\n", eglGetError());
		gpu_pipe_destroy(gp);
		return NULL;
	}

	if (gpu_pipe_init_gl(gp) < 0) {
		gpu_pipe_destroy(gp);
		return NULL;
	}

	printf("Surfaceless GLES3 ready: %s (hist=%s)\n",
	       (const char *)glGetString(GL_RENDERER),
	       gp->hist_fp16 ? "R16F/RG16F" : "R8/RG8");
	return gp;
}

static uint32_t xorshift32(uint32_t *state)
{
	uint32_t x = *state;

	x ^= x << 13;
	x ^= x >> 17;
	x ^= x << 5;
	*state = x;
	return x;
}

/* Approximate Gaussian N(0, sigma^2) using CLT sum of 6 uniform draws */
static double rand_gauss(uint32_t *rng, double sigma)
{
	double s = 0.0;

	for (int i = 0; i < 6; i++)
		s += (double)(xorshift32(rng) & 0xFFFFu) * (1.0 / 65536.0) - 0.5;
	/* Var(sum of 6 U(-0.5, 0.5)) = 6 / 12 = 0.5 -> std = sqrt(0.5) */
	return s * (sigma * 1.4142135623730951);
}

static inline uint8_t clamp_u8_i(int v, int lo, int hi)
{
	if (v < lo)
		return (uint8_t)lo;
	if (v > hi)
		return (uint8_t)hi;
	return (uint8_t)v;
}

/*
 * Test 1a: Exact CPU mathematical verification of 9-bilinear-tap Catmull-Rom
 * (B=0, C=0.5) and Mitchell-Netravali (B=1/3, C=1/3) identities against
 * 16-tap reference kernels, plus Catmull-Rom zero-blur impulse check.
 */
static double sample_bilinear_clamp(const double grid[32][32], int N, double u, double v)
{
	double cx = u * (double)N - 0.5;
	double cy = v * (double)N - 0.5;
	if (cx < 0.0) cx = 0.0;
	if (cx > (double)(N - 1)) cx = (double)(N - 1);
	if (cy < 0.0) cy = 0.0;
	if (cy > (double)(N - 1)) cy = (double)(N - 1);
	int x0 = (int)floor(cx), y0 = (int)floor(cy);
	int x1 = (x0 + 1 < N) ? (x0 + 1) : x0;
	int y1 = (y0 + 1 < N) ? (y0 + 1) : y0;
	double ax = cx - (double)x0, ay = cy - (double)y0;
	double r0 = (1.0 - ax) * grid[y0][x0] + ax * grid[y0][x1];
	double r1 = (1.0 - ax) * grid[y1][x0] + ax * grid[y1][x1];
	return (1.0 - ay) * r0 + ay * r1;
}

static int test_bicubic9_math_exact(double *max_err_cr_out, double *max_err_mn_out)
{
	const int N = 32;
	double grid[32][32];
	uint32_t rng = 0x51A7BEEFu;
	double max_err_cr = 0.0, max_err_mn = 0.0;

	for (int y = 0; y < N; y++) {
		for (int x = 0; x < N; x++)
			grid[y][x] = (16.0 + (double)(xorshift32(&rng) % 220u)) / 255.0;
	}

	for (int t = 0; t < 10000; t++) {
		double u = (double)(xorshift32(&rng) & 0xFFFFFFu) / (double)0x1000000u;
		double v = (double)(xorshift32(&rng) & 0xFFFFFFu) / (double)0x1000000u;

		double px = u * (double)N - 0.5;
		double py = v * (double)N - 0.5;
		int ix = (int)floor(px);
		int iy = (int)floor(py);
		double fx = px - (double)ix;
		double fy = py - (double)iy;
		double fx2 = fx * fx, fx3 = fx2 * fx;
		double fy2 = fy * fy, fy3 = fy2 * fy;

		/* 0 = Catmull-Rom (B=0, C=0.5), 1 = Mitchell-Netravali (B=1/3, C=1/3) */
		for (int k = 0; k < 2; k++) {
			double wx[4], wy[4];
			if (k == 0) {
				wx[0] = -0.5 * fx + fx2 - 0.5 * fx3;
				wx[1] = 1.0 - 2.5 * fx2 + 1.5 * fx3;
				wx[2] = 0.5 * fx + 2.0 * fx2 - 1.5 * fx3;
				wx[3] = -0.5 * fx2 + 0.5 * fx3;
				wy[0] = -0.5 * fy + fy2 - 0.5 * fy3;
				wy[1] = 1.0 - 2.5 * fy2 + 1.5 * fy3;
				wy[2] = 0.5 * fy + 2.0 * fy2 - 1.5 * fy3;
				wy[3] = -0.5 * fy2 + 0.5 * fy3;
			} else {
				wx[0] = (1.0 - 9.0 * fx + 15.0 * fx2 - 7.0 * fx3) / 18.0;
				wx[1] = (16.0 - 36.0 * fx2 + 21.0 * fx3) / 18.0;
				wx[2] = (1.0 + 9.0 * fx + 27.0 * fx2 - 21.0 * fx3) / 18.0;
				wx[3] = (-6.0 * fx2 + 7.0 * fx3) / 18.0;
				wy[0] = (1.0 - 9.0 * fy + 15.0 * fy2 - 7.0 * fy3) / 18.0;
				wy[1] = (16.0 - 36.0 * fy2 + 21.0 * fy3) / 18.0;
				wy[2] = (1.0 + 9.0 * fy + 27.0 * fy2 - 21.0 * fy3) / 18.0;
				wy[3] = (-6.0 * fy2 + 7.0 * fy3) / 18.0;
			}

			double ref16 = 0.0;
			for (int dy = -1; dy <= 2; dy++) {
				int sy = iy + dy;
				if (sy < 0) sy = 0;
				if (sy >= N) sy = N - 1;
				double row = 0.0;
				for (int dx = -1; dx <= 2; dx++) {
					int sx = ix + dx;
					if (sx < 0) sx = 0;
					if (sx >= N) sx = N - 1;
					row += wx[dx + 1] * grid[sy][sx];
				}
				ref16 += wy[dy + 1] * row;
			}

			double w12x = wx[1] + wx[2], w12y = wy[1] + wy[2];
			double cx[3] = {
				((double)ix - 0.5) / (double)N,
				((double)ix + 0.5 + wx[2] / w12x) / (double)N,
				((double)ix + 2.5) / (double)N,
			};
			double cy[3] = {
				((double)iy - 0.5) / (double)N,
				((double)iy + 0.5 + wy[2] / w12y) / (double)N,
				((double)iy + 2.5) / (double)N,
			};
			double kwx[3] = { wx[0], w12x, wx[3] };
			double kwy[3] = { wy[0], w12y, wy[3] };
			double val9 = 0.0;
			for (int j = 0; j < 3; j++) {
				double row = 0.0;
				for (int i = 0; i < 3; i++)
					row += kwx[i] * sample_bilinear_clamp(grid, N, cx[i], cy[j]);
				val9 += kwy[j] * row;
			}
			double err = fabs(val9 - ref16);
			if (k == 0 && err > max_err_cr) max_err_cr = err;
			if (k == 1 && err > max_err_mn) max_err_mn = err;
		}
	}

	/* Verify Catmull-Rom interpolates integer texel centers with zero blur */
	memset(grid, 0, sizeof(grid));
	grid[16][16] = 1.0;
	double u0 = 16.5 / (double)N, v0 = 16.5 / (double)N;
	double impulse = sample_bilinear_clamp(grid, N, u0, v0);
	if (fabs(impulse - 1.0) > 1e-12)
		return -1;

	*max_err_cr_out = max_err_cr;
	*max_err_mn_out = max_err_mn;
	return (max_err_cr < 1e-6 && max_err_mn < 1e-6) ? 0 : -1;
}

/*
 * Test 1b: Live GLES3 hardware-bilinear shader check comparing the exact
 * sample_catmull9_y / sample_mitchell9_uv GLSL code against reference 16-tap
 * texelFetch across 256x256 fractional offsets.
 */
static int test_bicubic9_gl_shader(struct gpu_pipe *gp,
				   double *max_err_y_fp_out, double *max_err_uv_fp_out,
				   double *max_err_y_u8_out, double *max_err_uv_u8_out)
{
	static const char *k_fs_verify =
		"#version 300 es\n"
		"precision highp float;\n"
		"uniform sampler2D u_tex_y;\n"
		"uniform sampler2D u_tex_uv;\n"
		"uniform vec2 u_tex_size;\n"
		"uniform vec2 u_out_size;\n"
		"out vec4 fragColor;\n"
		"\n"
		"float sample_catmull9_y(sampler2D tex, vec2 uv, vec2 tex_size) {\n"
		"    vec2 p = uv * tex_size - vec2(0.5);\n"
		"    vec2 i0 = floor(p);\n"
		"    vec2 f = p - i0;\n"
		"    vec2 f2 = f * f;\n"
		"    vec2 f3 = f2 * f;\n"
		"    vec2 w0 = -0.5 * f + f2 - 0.5 * f3;\n"
		"    vec2 w1 = 1.0 - 2.5 * f2 + 1.5 * f3;\n"
		"    vec2 w2 = 0.5 * f + 2.0 * f2 - 1.5 * f3;\n"
		"    vec2 w3 = -0.5 * f2 + 0.5 * f3;\n"
		"    vec2 w12 = w1 + w2;\n"
		"    vec2 inv_size = 1.0 / tex_size;\n"
		"    vec2 t0 = (i0 - vec2(0.5)) * inv_size;\n"
		"    vec2 t12 = (i0 + vec2(0.5) + w2 / w12) * inv_size;\n"
		"    vec2 t3 = (i0 + vec2(2.5)) * inv_size;\n"
		"    float r0 = w0.x * texture(tex, vec2(t0.x, t0.y)).r +\n"
		"               w12.x * texture(tex, vec2(t12.x, t0.y)).r +\n"
		"               w3.x * texture(tex, vec2(t3.x, t0.y)).r;\n"
		"    float r12 = w0.x * texture(tex, vec2(t0.x, t12.y)).r +\n"
		"                w12.x * texture(tex, vec2(t12.x, t12.y)).r +\n"
		"                w3.x * texture(tex, vec2(t3.x, t12.y)).r;\n"
		"    float r3 = w0.x * texture(tex, vec2(t0.x, t3.y)).r +\n"
		"               w12.x * texture(tex, vec2(t12.x, t3.y)).r +\n"
		"               w3.x * texture(tex, vec2(t3.x, t3.y)).r;\n"
		"    return w0.y * r0 + w12.y * r12 + w3.y * r3;\n"
		"}\n"
		"\n"
		"vec2 sample_mitchell9_uv(sampler2D tex, vec2 uv, vec2 tex_size) {\n"
		"    vec2 p = uv * tex_size - vec2(0.5);\n"
		"    vec2 i0 = floor(p);\n"
		"    vec2 f = p - i0;\n"
		"    vec2 f2 = f * f;\n"
		"    vec2 f3 = f2 * f;\n"
		"    vec2 w0 = (1.0 - 9.0 * f + 15.0 * f2 - 7.0 * f3) * (1.0 / 18.0);\n"
		"    vec2 w1 = (16.0 - 36.0 * f2 + 21.0 * f3) * (1.0 / 18.0);\n"
		"    vec2 w2 = (1.0 + 9.0 * f + 27.0 * f2 - 21.0 * f3) * (1.0 / 18.0);\n"
		"    vec2 w3 = (-6.0 * f2 + 7.0 * f3) * (1.0 / 18.0);\n"
		"    vec2 w12 = w1 + w2;\n"
		"    vec2 inv_size = 1.0 / tex_size;\n"
		"    vec2 t0 = (i0 - vec2(0.5)) * inv_size;\n"
		"    vec2 t12 = (i0 + vec2(0.5) + w2 / w12) * inv_size;\n"
		"    vec2 t3 = (i0 + vec2(2.5)) * inv_size;\n"
		"    vec2 r0 = w0.x * texture(tex, vec2(t0.x, t0.y)).rg +\n"
		"              w12.x * texture(tex, vec2(t12.x, t0.y)).rg +\n"
		"              w3.x * texture(tex, vec2(t3.x, t0.y)).rg;\n"
		"    vec2 r12 = w0.x * texture(tex, vec2(t0.x, t12.y)).rg +\n"
		"               w12.x * texture(tex, vec2(t12.x, t12.y)).rg +\n"
		"               w3.x * texture(tex, vec2(t3.x, t12.y)).rg;\n"
		"    vec2 r3 = w0.x * texture(tex, vec2(t0.x, t3.y)).rg +\n"
		"              w12.x * texture(tex, vec2(t12.x, t3.y)).rg +\n"
		"              w3.x * texture(tex, vec2(t3.x, t3.y)).rg;\n"
		"    return w0.y * r0 + w12.y * r12 + w3.y * r3;\n"
		"}\n"
		"\n"
		"void main() {\n"
		"    vec2 uv = gl_FragCoord.xy / u_out_size;\n"
		"    vec2 p = uv * u_tex_size - vec2(0.5);\n"
		"    ivec2 i0 = ivec2(floor(p));\n"
		"    vec2 f = p - vec2(i0);\n"
		"    vec2 f2 = f * f;\n"
		"    vec2 f3 = f2 * f;\n"
		"    vec2 cw0 = -0.5 * f + f2 - 0.5 * f3;\n"
		"    vec2 cw1 = 1.0 - 2.5 * f2 + 1.5 * f3;\n"
		"    vec2 cw2 = 0.5 * f + 2.0 * f2 - 1.5 * f3;\n"
		"    vec2 cw3 = -0.5 * f2 + 0.5 * f3;\n"
		"    vec2 mw0 = (1.0 - 9.0 * f + 15.0 * f2 - 7.0 * f3) * (1.0 / 18.0);\n"
		"    vec2 mw1 = (16.0 - 36.0 * f2 + 21.0 * f3) * (1.0 / 18.0);\n"
		"    vec2 mw2 = (1.0 + 9.0 * f + 27.0 * f2 - 21.0 * f3) * (1.0 / 18.0);\n"
		"    vec2 mw3 = (-6.0 * f2 + 7.0 * f3) * (1.0 / 18.0);\n"
		"    float cwx[4] = float[4](cw0.x, cw1.x, cw2.x, cw3.x);\n"
		"    float cwy[4] = float[4](cw0.y, cw1.y, cw2.y, cw3.y);\n"
		"    float mwx[4] = float[4](mw0.x, mw1.x, mw2.x, mw3.x);\n"
		"    float mwy[4] = float[4](mw0.y, mw1.y, mw2.y, mw3.y);\n"
		"    ivec2 maxi = ivec2(u_tex_size) - ivec2(1);\n"
		"    float ref_y = 0.0;\n"
		"    vec2 ref_uv = vec2(0.0);\n"
		"    for (int dy = -1; dy <= 2; dy++) {\n"
		"        int sy = clamp(i0.y + dy, 0, maxi.y);\n"
		"        float ry = 0.0;\n"
		"        vec2 ruv = vec2(0.0);\n"
		"        for (int dx = -1; dx <= 2; dx++) {\n"
		"            int sx = clamp(i0.x + dx, 0, maxi.x);\n"
		"            ry += cwx[dx + 1] * texelFetch(u_tex_y, ivec2(sx, sy), 0).r;\n"
		"            ruv += mwx[dx + 1] * texelFetch(u_tex_uv, ivec2(sx, sy), 0).rg;\n"
		"        }\n"
		"        ref_y += cwy[dy + 1] * ry;\n"
		"        ref_uv += mwy[dy + 1] * ruv;\n"
		"    }\n"
		"    float cr9_y = sample_catmull9_y(u_tex_y, uv, u_tex_size);\n"
		"    vec2 mn9_uv = sample_mitchell9_uv(u_tex_uv, uv, u_tex_size);\n"
		"    float ey = abs(cr9_y - ref_y);\n"
		"    float eu = abs(mn9_uv.x - ref_uv.x);\n"
		"    float ev = abs(mn9_uv.y - ref_uv.y);\n"
		"    /* Scale by 100x so 0..0.01 maps to 0..255 (resolution 3.9e-5) */\n"
		"    fragColor = vec4(clamp(ey * 100.0, 0.0, 1.0),\n"
		"                     clamp(eu * 100.0, 0.0, 1.0),\n"
		"                     clamp(ev * 100.0, 0.0, 1.0), 1.0);\n"
		"}\n";

	const uint32_t tw = 64u, th = 64u;
	const uint32_t ow = 256u, oh = 256u;
	uint8_t src_y_u8[64 * 64];
	uint8_t src_uv_u8[64 * 64 * 2];
	float src_y_f[64 * 64];
	float src_uv_f[64 * 64 * 2];
	uint8_t out_rgba[256 * 256 * 4];
	GLuint prog, tex_y, tex_uv;
	struct fbo_target fbo;

	memset(&fbo, 0, sizeof(fbo));
	for (uint32_t y = 0; y < th; y++) {
		for (uint32_t x = 0; x < tw; x++) {
			double s = 0.5 + 0.35 * sin(0.35 * x + 0.21 * y) *
					 cos(0.27 * x - 0.31 * y);
			double su = 0.5 + 0.30 * cos(0.29 * x + 0.17 * y);
			double sv = 0.5 + 0.30 * sin(0.19 * x - 0.33 * y);
			src_y_u8[y * tw + x] = clamp_u8_i((int)lround(16.0 + 219.0 * s), 16, 235);
			src_uv_u8[(y * tw + x) * 2u] = clamp_u8_i((int)lround(16.0 + 224.0 * su), 16, 240);
			src_uv_u8[(y * tw + x) * 2u + 1u] = clamp_u8_i((int)lround(16.0 + 224.0 * sv), 16, 240);
			src_y_f[y * tw + x] = (float)src_y_u8[y * tw + x] / 255.0f;
			src_uv_f[(y * tw + x) * 2u] = (float)src_uv_u8[(y * tw + x) * 2u] / 255.0f;
			src_uv_f[(y * tw + x) * 2u + 1u] = (float)src_uv_u8[(y * tw + x) * 2u + 1u] / 255.0f;
		}
	}

	prog = link_program(k_fs_verify);
	if (!prog)
		return -1;

	glGenTextures(1, &tex_y);
	glGenTextures(1, &tex_uv);
	glPixelStorei(GL_UNPACK_ALIGNMENT, 1);

	glBindTexture(GL_TEXTURE_2D, tex_y);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

	glBindTexture(GL_TEXTURE_2D, tex_uv);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	glBindTexture(GL_TEXTURE_2D, 0);

	if (create_fbo_target(&fbo, ow, oh, GL_RGBA8, GL_RGBA,
			      GL_UNSIGNED_BYTE, GL_NEAREST, false) < 0) {
		glDeleteTextures(1, &tex_y);
		glDeleteTextures(1, &tex_uv);
		glDeleteProgram(prog);
		return -1;
	}

	/* Pass A: GL_R16F/GL_RG16F float-filtered textures (pure shader math check) */
	glBindTexture(GL_TEXTURE_2D, tex_y);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_R16F, (GLsizei)tw, (GLsizei)th, 0,
		     GL_RED, GL_FLOAT, src_y_f);
	glBindTexture(GL_TEXTURE_2D, tex_uv);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_RG16F, (GLsizei)tw, (GLsizei)th, 0,
		     GL_RG, GL_FLOAT, src_uv_f);
	glBindTexture(GL_TEXTURE_2D, 0);

	glBindFramebuffer(GL_FRAMEBUFFER, fbo.fbo);
	glViewport(0, 0, (GLsizei)ow, (GLsizei)oh);
	glUseProgram(prog);
	glActiveTexture(GL_TEXTURE0);
	glBindTexture(GL_TEXTURE_2D, tex_y);
	glUniform1i(glGetUniformLocation(prog, "u_tex_y"), 0);
	glActiveTexture(GL_TEXTURE1);
	glBindTexture(GL_TEXTURE_2D, tex_uv);
	glUniform1i(glGetUniformLocation(prog, "u_tex_uv"), 1);
	glUniform2f(glGetUniformLocation(prog, "u_tex_size"), (float)tw, (float)th);
	glUniform2f(glGetUniformLocation(prog, "u_out_size"), (float)ow, (float)oh);
	glBindVertexArray(gp->vao);
	glDrawArrays(GL_TRIANGLES, 0, 3);
	glPixelStorei(GL_PACK_ALIGNMENT, 1);
	glReadPixels(0, 0, (GLsizei)ow, (GLsizei)oh, GL_RGBA, GL_UNSIGNED_BYTE, out_rgba);

	double max_ey_fp = 0.0, max_euv_fp = 0.0;
	for (size_t i = 0; i < (size_t)ow * oh; i++) {
		double ey = (double)out_rgba[i * 4u] / 25500.0;
		double eu = (double)out_rgba[i * 4u + 1u] / 25500.0;
		double ev = (double)out_rgba[i * 4u + 2u] / 25500.0;
		if (ey > max_ey_fp) max_ey_fp = ey;
		if (eu > max_euv_fp) max_euv_fp = eu;
		if (ev > max_euv_fp) max_euv_fp = ev;
	}

	/* Pass B: GL_R8/GL_RG8 8-bit hardware-filtered textures (< 1 LSB = 1/255) */
	glBindTexture(GL_TEXTURE_2D, tex_y);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, (GLsizei)tw, (GLsizei)th, 0,
		     GL_RED, GL_UNSIGNED_BYTE, src_y_u8);
	glBindTexture(GL_TEXTURE_2D, tex_uv);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_RG8, (GLsizei)tw, (GLsizei)th, 0,
		     GL_RG, GL_UNSIGNED_BYTE, src_uv_u8);
	glActiveTexture(GL_TEXTURE0);
	glBindTexture(GL_TEXTURE_2D, tex_y);
	glActiveTexture(GL_TEXTURE1);
	glBindTexture(GL_TEXTURE_2D, tex_uv);
	glDrawArrays(GL_TRIANGLES, 0, 3);
	glReadPixels(0, 0, (GLsizei)ow, (GLsizei)oh, GL_RGBA, GL_UNSIGNED_BYTE, out_rgba);

	glActiveTexture(GL_TEXTURE1);
	glBindTexture(GL_TEXTURE_2D, 0);
	glActiveTexture(GL_TEXTURE0);
	glBindTexture(GL_TEXTURE_2D, 0);
	glBindFramebuffer(GL_FRAMEBUFFER, 0);

	destroy_fbo_target(&fbo);
	glDeleteTextures(1, &tex_y);
	glDeleteTextures(1, &tex_uv);
	glDeleteProgram(prog);

	double max_ey_u8 = 0.0, max_euv_u8 = 0.0;
	for (size_t i = 0; i < (size_t)ow * oh; i++) {
		double ey = (double)out_rgba[i * 4u] / 25500.0;
		double eu = (double)out_rgba[i * 4u + 1u] / 25500.0;
		double ev = (double)out_rgba[i * 4u + 2u] / 25500.0;
		if (ey > max_ey_u8) max_ey_u8 = ey;
		if (eu > max_euv_u8) max_euv_u8 = eu;
		if (ev > max_euv_u8) max_euv_u8 = ev;
	}
	*max_err_y_fp_out = max_ey_fp;
	*max_err_uv_fp_out = max_euv_fp;
	*max_err_y_u8_out = max_ey_u8;
	*max_err_uv_u8_out = max_euv_u8;
	return (glGetError() == GL_NO_ERROR &&
		max_ey_fp < 1e-3 && max_euv_fp < 1e-3 &&
		max_ey_u8 < (1.0 / 255.0) && max_euv_u8 < (1.0 / 255.0)) ? 0 : -1;
}

static void fill_noisy_frame(uint8_t *buf, uint32_t w, uint32_t h,
			     uint32_t stride, uint32_t seed, bool add_step)
{
	uint32_t rng = seed;
	uint8_t *uv = buf + (size_t)stride * h;

	for (uint32_t y = 0; y < h; y++) {
		uint8_t *row = buf + (size_t)y * stride;
		bool in_y_box = add_step && y >= (h * 3u) / 10u && y < (h * 7u) / 10u;
		for (uint32_t x = 0; x < w; x++) {
			int n = (int)lround(rand_gauss(&rng, 3.5));
			int base = 58; /* dim-room wall luma */
			if (in_y_box && x >= (w * 3u) / 10u && x < (w * 7u) / 10u)
				base = 178; /* +120 code sudden step */
			row[x] = clamp_u8_i(base + n, 16, 235);
		}
	}
	for (uint32_t y = 0; y < h / 2u; y++) {
		uint8_t *row = uv + (size_t)y * stride;
		bool in_y_box = add_step && y >= (h * 3u) / 20u && y < (h * 7u) / 20u;
		for (uint32_t x = 0; x < w / 2u; x++) {
			int nu = (int)lround(rand_gauss(&rng, 2.0));
			int nv = (int)lround(rand_gauss(&rng, 2.0));
			int bu = 108;
			int bv = 148;
			if (in_y_box && x >= (w * 3u) / 20u && x < (w * 7u) / 20u) {
				bu = 148; /* +40 code step */
				bv = 108; /* -40 code step */
			}
			row[2u * x]     = clamp_u8_i(bu + nu, 16, 240);
			row[2u * x + 1] = clamp_u8_i(bv + nv, 16, 240);
		}
	}
}

/*
 * Synthetic face + sharp hair/eye detail + dim room wall with configurable
 * base wall/skin luma, noise sigma, and optional global TV-like luma flicker,
 * shifted horizontally by shift_x pixels (for static & moving MCTF tests).
 */
static void fill_face_scene_ex(uint8_t *buf, uint32_t w, uint32_t h,
			       uint32_t stride, int shift_x,
			       uint32_t seed, double y_sigma, double uv_sigma,
			       int wall_y, int skin_y, double flicker_y)
{
	uint32_t rng = seed;
	uint8_t *uv = buf + (size_t)stride * h;
	const int face_x0 = (int)(w / 2u) - 180 + shift_x;
	const int face_x1 = (int)(w / 2u) + 180 + shift_x;
	const int face_y0 = (int)(h / 2u) - 220;
	const int face_y1 = (int)(h / 2u) + 220;
	const int hair_y = skin_y - 60;

	for (uint32_t y = 0; y < h; y++) {
		uint8_t *row = buf + (size_t)y * stride;
		int iy = (int)y;
		for (uint32_t x = 0; x < w; x++) {
			int ix = (int)x;
			int base = wall_y;
			if (ix >= face_x0 && ix < face_x1 &&
			    iy >= face_y0 && iy < face_y1) {
				base = skin_y;
				/* Sharp dark eye/beard horizontal bars */
				if ((iy >= face_y0 + 110 && iy < face_y0 + 124 &&
				     ix >= face_x0 + 70 && ix < face_x0 + 140) ||
				    (iy >= face_y0 + 110 && iy < face_y0 + 124 &&
				     ix >= face_x0 + 220 && ix < face_x0 + 290))
					base = 30;
				/* Fine 2-px vertical hair/texture lines */
				if (iy >= face_y0 + 20 && iy < face_y0 + 70 &&
				    ((ix - face_x0) % 8) < 2)
					base = hair_y;
			}
			double n = (y_sigma > 0.0) ? rand_gauss(&rng, y_sigma) : 0.0;
			row[x] = clamp_u8_i((int)lround((double)base + flicker_y + n), 16, 235);
		}
	}

	const int uv_fx0 = face_x0 / 2;
	const int uv_fx1 = face_x1 / 2;
	const int uv_fy0 = face_y0 / 2;
	const int uv_fy1 = face_y1 / 2;
	for (uint32_t y = 0; y < h / 2u; y++) {
		uint8_t *row = uv + (size_t)y * stride;
		int iy = (int)y;
		for (uint32_t x = 0; x < w / 2u; x++) {
			int ix = (int)x;
			int bu = 128, bv = 128;
			if (ix >= uv_fx0 && ix < uv_fx1 &&
			    iy >= uv_fy0 && iy < uv_fy1) {
				bu = 110; /* warm skin chroma */
				bv = 148;
			}
			int nu = (uv_sigma > 0.0) ? (int)lround(rand_gauss(&rng, uv_sigma)) : 0;
			int nv = (uv_sigma > 0.0) ? (int)lround(rand_gauss(&rng, uv_sigma)) : 0;
			row[2u * x]     = clamp_u8_i(bu + nu, 16, 240);
			row[2u * x + 1] = clamp_u8_i(bv + nv, 16, 240);
		}
	}
}

static void fill_face_scene(uint8_t *buf, uint32_t w, uint32_t h,
			    uint32_t stride, int shift_x,
			    uint32_t seed, double y_sigma, double uv_sigma)
{
	fill_face_scene_ex(buf, w, h, stride, shift_x, seed, y_sigma, uv_sigma,
			   58, 148, 0.0);
}

static void fill_desk_noisy_frame(uint8_t *buf, uint32_t w, uint32_t h,
				  uint32_t stride, uint32_t seed,
				  double y_sigma, double uv_sigma,
				  bool add_step)
{
	uint32_t rng = seed;
	uint8_t *uv = buf + (size_t)stride * h;

	for (uint32_t y = 0; y < h; y++) {
		uint8_t *row = buf + (size_t)y * stride;
		/* Lower-sensor desk projection region */
		bool in_y_box = add_step && y >= (h * 55u) / 100u && y < (h * 96u) / 100u;
		for (uint32_t x = 0; x < w; x++) {
			int n = (int)lround(rand_gauss(&rng, y_sigma));
			int base = 72;
			if (in_y_box && x >= (w * 20u) / 100u && x < (w * 80u) / 100u)
				base = 192; /* +120 code sudden step on desk */
			row[x] = clamp_u8_i(base + n, 16, 235);
		}
	}
	for (uint32_t y = 0; y < h / 2u; y++) {
		uint8_t *row = uv + (size_t)y * stride;
		bool in_y_box = add_step && y >= (h * 55u) / 200u && y < (h * 96u) / 200u;
		for (uint32_t x = 0; x < w / 2u; x++) {
			int nu = (int)lround(rand_gauss(&rng, uv_sigma));
			int nv = (int)lround(rand_gauss(&rng, uv_sigma));
			int bu = 108;
			int bv = 148;
			if (in_y_box && x >= (w * 20u) / 200u && x < (w * 80u) / 200u) {
				bu = 148; /* +40 code step */
				bv = 108; /* -40 code step */
			}
			row[2u * x]     = clamp_u8_i(bu + nu, 16, 240);
			row[2u * x + 1] = clamp_u8_i(bv + nv, 16, 240);
		}
	}
}

static double region_std_y(const uint8_t *y_plane, uint32_t stride,
			   uint32_t x0, uint32_t y0, uint32_t x1, uint32_t y1)
{
	double sum = 0.0, sum2 = 0.0;
	size_t n = 0;

	for (uint32_t y = y0; y < y1; y++) {
		const uint8_t *row = y_plane + (size_t)y * stride;
		for (uint32_t x = x0; x < x1; x++) {
			double v = (double)row[x];
			sum += v;
			sum2 += v * v;
			n++;
		}
	}
	if (n == 0)
		return 0.0;
	double mean = sum / (double)n;
	double var = sum2 / (double)n - mean * mean;
	return var > 0.0 ? sqrt(var) : 0.0;
}

static double region_std_uv(const uint8_t *uv_plane, uint32_t stride,
			    uint32_t x0, uint32_t y0, uint32_t x1, uint32_t y1)
{
	double su = 0.0, su2 = 0.0, sv = 0.0, sv2 = 0.0;
	size_t n = 0;

	for (uint32_t y = y0; y < y1; y++) {
		const uint8_t *row = uv_plane + (size_t)y * stride;
		for (uint32_t x = x0; x < x1; x++) {
			double u = (double)row[2u * x];
			double v = (double)row[2u * x + 1u];
			su += u; su2 += u * u;
			sv += v; sv2 += v * v;
			n++;
		}
	}
	if (n == 0)
		return 0.0;
	double mu = su / (double)n, mv = sv / (double)n;
	double vu = su2 / (double)n - mu * mu;
	double vv = sv2 / (double)n - mv * mv;
	if (vu < 0.0) vu = 0.0;
	if (vv < 0.0) vv = 0.0;
	return 0.5 * (sqrt(vu) + sqrt(vv));
}

int main(int argc, char **argv)
{
	const char *render_node = CAMERAD_DEFAULT_RENDER_NODE;
	bool force_surfaceless = false;
	bool force_drm = false;
	int bench_frames = -1; /* -1 = auto (100 on HW GPU, 10 on software) */
	bool is_hw_gpu = false;
	struct gpu_pipe *gp = NULL;
	struct cpu_pipe *cp = NULL;

	for (int i = 1; i < argc; i++) {
		if (strcmp(argv[i], "--surfaceless") == 0) {
			force_surfaceless = true;
		} else if (strcmp(argv[i], "--drm") == 0) {
			force_drm = true;
			if (i + 1 < argc && argv[i + 1][0] != '-')
				render_node = argv[++i];
		} else if (strcmp(argv[i], "--bench") == 0) {
			bench_frames = 100;
			if (i + 1 < argc && argv[i + 1][0] >= '0' && argv[i + 1][0] <= '9')
				bench_frames = atoi(argv[++i]);
		} else if (strcmp(argv[i], "--no-bench") == 0) {
			bench_frames = 0;
		}
	}

	if (!force_surfaceless && (force_drm || access(render_node, R_OK | W_OK) == 0)) {
		gp = gpu_pipe_create(render_node);
		if (gp)
			is_hw_gpu = true;
		else if (force_drm)
			return 1;
	}
	if (!gp)
		gp = create_surfaceless_gpu_pipe();
	if (bench_frames < 0)
		bench_frames = is_hw_gpu ? 100 : 10;

	cp = cpu_pipe_create();

	const uint32_t sw = 3040u, sh = 2880u, stride = 3072u;
	size_t src_sz = (size_t)stride * sh * 3u / 2u;
	size_t main_sz = (size_t)MAIN_OUT_WIDTH * MAIN_OUT_HEIGHT * 3u / 2u;
	size_t desk_sz = (size_t)DESK_OUT_WIDTH * DESK_OUT_HEIGHT * 3u / 2u;
	const size_t y_plane_sz = (size_t)MAIN_OUT_WIDTH * MAIN_OUT_HEIGHT;
	const size_t uv_plane_sz = y_plane_sz / 2u;

	uint8_t *src = malloc(src_sz);
	uint8_t *gpu_main = malloc(main_sz);
	uint8_t *cpu_main = malloc(main_sz);
	uint8_t *gpu_desk = malloc(desk_sz);
	uint8_t *cpu_desk = malloc(desk_sz);
	uint8_t *src_1080 = malloc(main_sz);

	if (!gp || !cp || !src || !gpu_main || !cpu_main || !gpu_desk || !cpu_desk || !src_1080) {
		fprintf(stderr, "init failed\n");
		return 1;
	}

	int fails = 0;

	/* ------------------------------------------------------------------
	 * Test 1: Mathematical & GLES3 exactness of 9-tap Catmull-Rom (Y) &
	 * Mitchell-Netravali (UV) bicubic resampling
	 * ------------------------------------------------------------------ */
	double cr_math_err = 0.0, mn_math_err = 0.0;
	double bc_gl_ey_fp = 0.0, bc_gl_euv_fp = 0.0;
	double bc_gl_ey_u8 = 0.0, bc_gl_euv_u8 = 0.0;
	int bc_math_rc = test_bicubic9_math_exact(&cr_math_err, &mn_math_err);
	int bc_gl_rc = test_bicubic9_gl_shader(gp, &bc_gl_ey_fp, &bc_gl_euv_fp,
					       &bc_gl_ey_u8, &bc_gl_euv_u8);
	printf("Bicubic 9-tap vs 16-tap exactness: cpu_math(CR=%.2e,MN=%.2e < 1e-6), gl_fp16(Y=%.5f,UV=%.5f < 1e-3), gl_u8(Y=%.5f,UV=%.5f < 1/255)\n",
	       cr_math_err, mn_math_err, bc_gl_ey_fp, bc_gl_euv_fp, bc_gl_ey_u8, bc_gl_euv_u8);
	if (bc_math_rc != 0 || bc_gl_rc != 0)
		fails++;

	/* ------------------------------------------------------------------
	 * Test 2: GPU vs CPU geometry, stride, tone curve & Desk View parity
	 * ------------------------------------------------------------------ */
	memset(src, 0, src_sz);
	for (uint32_t y = 0; y < sh; y++) {
		uint8_t *row = src + (size_t)y * stride;
		for (uint32_t x = 0; x < sw; x++)
			row[x] = (uint8_t)(20u + (x * 100u) / sw + (y * 100u) / sh);
	}
	uint8_t *uv = src + (size_t)stride * sh;
	for (uint32_t y = 0; y < sh / 2u; y++) {
		uint8_t *row = uv + (size_t)y * stride;
		for (uint32_t x = 0; x < sw / 2u; x++) {
			row[2u * x]     = (uint8_t)(40u + (x * 160u) / (sw / 2u));
			row[2u * x + 1] = (uint8_t)(200u - (y * 160u) / (sh / 2u));
		}
	}

	struct camerad_config cfg;
	struct camerad_geom g;

	/* 2a. Default neutral Rec.709 (floor=0.0, gamma=1.0), main_denoise=0 */
	camerad_config_defaults(&cfg);
	cfg.main_denoise = 0.0f;
	cfg.desk_sharpen = 0.0f;
	camerad_compute_geom(&cfg, sw, sh, &g);
	gpu_pipe_reset_history(gp);
	gpu_pipe_upload_nv12(gp, src, sw, sh, stride);
	gpu_pipe_render_main(gp, &g, gpu_main);
	gpu_pipe_render_desk(gp, &g, gpu_desk);
	cpu_pipe_render_main(cp, &g, src, stride, cpu_main);
	cpu_pipe_render_desk(cp, &g, src, stride, cpu_desk);
	GLenum err1 = glGetError();
	int max_diff_main = 0, max_diff_desk = 0;
	double mean_diff_main = 0.0, mean_diff_desk = 0.0;
	for (size_t i = 0; i < main_sz; i++) {
		int d = abs((int)gpu_main[i] - (int)cpu_main[i]);
		if (d > max_diff_main) max_diff_main = d;
		mean_diff_main += d;
	}
	for (size_t i = 0; i < desk_sz; i++) {
		int d = abs((int)gpu_desk[i] - (int)cpu_desk[i]);
		if (d > max_diff_desk) max_diff_desk = d;
		mean_diff_desk += d;
	}
	mean_diff_main /= (double)main_sz;
	mean_diff_desk /= (double)desk_sz;

	/* 2b. Optional tone curve override (floor=0.03, gamma=1.15) */
	camerad_config_defaults(&cfg);
	cfg.main_denoise = 0.0f;
	cfg.main_black_floor = 0.03f;
	cfg.main_gamma = 1.15f;
	camerad_compute_geom(&cfg, sw, sh, &g);
	gpu_pipe_reset_history(gp);
	gpu_pipe_render_main(gp, &g, gpu_main);
	cpu_pipe_render_main(cp, &g, src, stride, cpu_main);
	int max_diff_tone = 0;
	for (size_t i = 0; i < main_sz; i++) {
		int d = abs((int)gpu_main[i] - (int)cpu_main[i]);
		if (d > max_diff_tone) max_diff_tone = d;
	}

	/* 2c. Desk View with default sharpen=0.40 (main_denoise=0 for exact CPU match) */
	camerad_config_defaults(&cfg);
	cfg.main_denoise = 0.0f;
	camerad_compute_geom(&cfg, sw, sh, &g);
	gpu_pipe_reset_history(gp);
	gpu_pipe_render_desk(gp, &g, gpu_desk);
	cpu_pipe_render_desk(cp, &g, src, stride, cpu_desk);
	GLenum err2 = glGetError();
	int max_diff_sharp = 0;
	double mean_diff_sharp = 0.0;
	for (size_t i = 0; i < desk_sz; i++) {
		int d = abs((int)gpu_desk[i] - (int)cpu_desk[i]);
		if (d > max_diff_sharp) max_diff_sharp = d;
		mean_diff_sharp += d;
	}
	mean_diff_sharp /= (double)desk_sz;

	/* 2d. Main rectilinear pitch=8 k1=0.05 k2=-0.02 */
	camerad_config_defaults(&cfg);
	cfg.main_denoise = 0.0f;
	cfg.main_pitch_deg = 8.0f;
	cfg.k1 = 0.05f;
	cfg.k2 = -0.02f;
	camerad_compute_geom(&cfg, sw, sh, &g);
	gpu_pipe_reset_history(gp);
	gpu_pipe_render_main(gp, &g, gpu_main);
	cpu_pipe_render_main(cp, &g, src, stride, cpu_main);
	GLenum err3 = glGetError();
	int max_diff_pitch = 0;
	for (size_t i = 0; i < main_sz; i++) {
		int d = abs((int)gpu_main[i] - (int)cpu_main[i]);
		if (d > max_diff_pitch) max_diff_pitch = d;
	}

	/* 2e. Main legacy fallback (fov=0, main_k1=-0.05) */
	camerad_config_defaults(&cfg);
	cfg.main_denoise = 0.0f;
	cfg.main_fov_deg = 0.0f;
	cfg.main_k1 = -0.05f;
	camerad_compute_geom(&cfg, sw, sh, &g);
	gpu_pipe_reset_history(gp);
	gpu_pipe_render_main(gp, &g, gpu_main);
	cpu_pipe_render_main(cp, &g, src, stride, cpu_main);
	GLenum err4 = glGetError();
	int max_diff_leg = 0;
	for (size_t i = 0; i < main_sz; i++) {
		int d = abs((int)gpu_main[i] - (int)cpu_main[i]);
		if (d > max_diff_leg) max_diff_leg = d;
	}

	/* 2f. Main 1080p preset0 fallback */
	for (uint32_t y = 0; y < MAIN_OUT_HEIGHT; y++) {
		uint8_t *row = src_1080 + (size_t)y * MAIN_OUT_WIDTH;
		for (uint32_t x = 0; x < MAIN_OUT_WIDTH; x++)
			row[x] = (uint8_t)(20u + (x * 100u) / MAIN_OUT_WIDTH +
					   (y * 100u) / MAIN_OUT_HEIGHT);
	}
	uint8_t *uv1080 = src_1080 + y_plane_sz;
	for (uint32_t y = 0; y < MAIN_OUT_HEIGHT / 2u; y++) {
		uint8_t *row = uv1080 + (size_t)y * MAIN_OUT_WIDTH;
		for (uint32_t x = 0; x < MAIN_OUT_WIDTH / 2u; x++) {
			row[2u * x]     = (uint8_t)(40u + (x * 160u) / (MAIN_OUT_WIDTH / 2u));
			row[2u * x + 1] = (uint8_t)(200u - (y * 160u) / (MAIN_OUT_HEIGHT / 2u));
		}
	}
	camerad_config_defaults(&cfg);
	cfg.main_denoise = 0.0f;
	camerad_compute_geom(&cfg, MAIN_OUT_WIDTH, MAIN_OUT_HEIGHT, &g);
	gpu_pipe_reset_history(gp);
	gpu_pipe_upload_nv12(gp, src_1080, MAIN_OUT_WIDTH, MAIN_OUT_HEIGHT, MAIN_OUT_WIDTH);
	gpu_pipe_render_main(gp, &g, gpu_main);
	cpu_pipe_render_main(cp, &g, src_1080, MAIN_OUT_WIDTH, cpu_main);
	GLenum err5 = glGetError();
	int max_diff_fb = 0;
	for (size_t i = 0; i < main_sz; i++) {
		int d = abs((int)gpu_main[i] - (int)cpu_main[i]);
		if (d > max_diff_fb) max_diff_fb = d;
	}

	/* 2g. Main factory 0x7002 8-term radial distortion polynomial GPU vs CPU parity */
	camerad_config_defaults(&cfg);
	cfg.main_denoise = 0.0f;
	cfg.calib.valid = true;
	cfg.calib.active_w = 3040u;
	cfg.calib.active_h = 2880u;
	cfg.calib.fx_mm = 1.371772289f;
	cfg.calib.fy_mm = 1.367100000f;
	cfg.calib.pitch_mm = 0.00089990234f;
	cfg.calib.ref_radius_mm = 1.3844367f;
	cfg.calib.cx_px = 1526.643f;
	cfg.calib.cy_px = 1360.223f;
	static const double j604_fwd[8] = {
		0.0, -9.395953, 3.825745, 15.921083,
		-14.783312, 4.167458, -0.047827, -0.094569
	};
	memcpy(cfg.calib.fwd_poly, j604_fwd, sizeof(j604_fwd));
	camerad_compute_geom(&cfg, sw, sh, &g);
	gpu_pipe_reset_history(gp);
	gpu_pipe_upload_nv12(gp, src, sw, sh, stride);
	gpu_pipe_render_main(gp, &g, gpu_main);
	cpu_pipe_render_main(cp, &g, src, stride, cpu_main);
	GLenum err6 = glGetError();
	int max_diff_fac = 0;
	double mean_diff_fac = 0.0;
	for (size_t i = 0; i < main_sz; i++) {
		int d = abs((int)gpu_main[i] - (int)cpu_main[i]);
		if (d > max_diff_fac) max_diff_fac = d;
		mean_diff_fac += d;
	}
	mean_diff_fac /= (double)main_sz;

	printf("GPU vs CPU parity: main_68=%.4f(max=%d) factory=%.4f(max=%d,use=%d) tone(0.03,1.15)=max:%d pitch=max:%d leg=max:%d fb1080=max:%d desk0=%.4f(max=%d) desk0.4=%.4f(max=%d)\n",
	       mean_diff_main, max_diff_main, mean_diff_fac, max_diff_fac, g.main_use_factory,
	       max_diff_tone, max_diff_pitch, max_diff_leg, max_diff_fb,
	       mean_diff_desk, max_diff_desk, mean_diff_sharp, max_diff_sharp);
	if (err1 || err2 || err3 || err4 || err5 || err6 ||
	    !g.main_use_factory ||
	    max_diff_main > 2 || max_diff_fac > 2 || max_diff_tone > 2 ||
	    max_diff_pitch > 2 || max_diff_leg > 2 || max_diff_fb > 2 ||
	    max_diff_desk > 1 || max_diff_sharp > 1)
		fails++;

	/* ------------------------------------------------------------------
	 * Test 3: R16F/RG16F temporal quantization lock-in convergence test
	 * ------------------------------------------------------------------ */
	struct camerad_config cfg_id;
	struct camerad_geom g_id;
	camerad_config_defaults(&cfg_id);
	cfg_id.main_fov_deg = 0.0f; /* 1:1 1080p identity */
	camerad_compute_geom(&cfg_id, MAIN_OUT_WIDTH, MAIN_OUT_HEIGHT, &g_id);

	memset(src_1080, 120, y_plane_sz);
	memset(src_1080 + y_plane_sz, 128, uv_plane_sz);
	gpu_pipe_reset_history(gp);
	gpu_pipe_upload_nv12(gp, src_1080, MAIN_OUT_WIDTH, MAIN_OUT_HEIGHT, MAIN_OUT_WIDTH);
	gpu_pipe_render_main(gp, &g_id, gpu_main);

	/* Now step by +1 code in Y, +1 in U, -1 in V (would lock at 120/128 on R8/RG8!) */
	memset(src_1080, 121, y_plane_sz);
	for (size_t i = 0; i < uv_plane_sz; i += 2u) {
		src_1080[y_plane_sz + i]     = 129;
		src_1080[y_plane_sz + i + 1] = 127;
	}
	gpu_pipe_upload_nv12(gp, src_1080, MAIN_OUT_WIDTH, MAIN_OUT_HEIGHT, MAIN_OUT_WIDTH);
	for (int f = 0; f < 12; f++)
		gpu_pipe_render_main(gp, &g_id, gpu_main);

	size_t mid_y = (size_t)(MAIN_OUT_HEIGHT / 2u) * MAIN_OUT_WIDTH + (MAIN_OUT_WIDTH / 2u);
	size_t mid_uv = y_plane_sz + (size_t)(MAIN_OUT_HEIGHT / 4u) * MAIN_OUT_WIDTH +
			(MAIN_OUT_WIDTH / 2u);
	uint8_t conv_y = gpu_main[mid_y];
	uint8_t conv_u = gpu_main[mid_uv];
	uint8_t conv_v = gpu_main[mid_uv + 1u];
	bool fp16_conv_ok = !gp->hist_fp16 || (conv_y == 121 && conv_u == 129 && conv_v == 127);
	printf("History precision (%s) +1-code convergence after 12 frames: Y=%u(exp=121) U=%u(exp=129) V=%u(exp=127) ok=%d\n",
	       gp->hist_fp16 ? "R16F/RG16F" : "R8/RG8", conv_y, conv_u, conv_v, fp16_conv_ok);
	if (!fp16_conv_ok)
		fails++;

	/* ------------------------------------------------------------------
	 * Test 4a: Static-frame MCTF + Bilateral (3040x2880 -> 1080p, sigma=3.5)
	 * ------------------------------------------------------------------ */
	uint8_t *prev_out = malloc(main_sz);
	uint8_t *cur_out = malloc(main_sz);
	uint8_t *ref_den = malloc(main_sz);
	if (!prev_out || !cur_out || !ref_den) {
		fprintf(stderr, "OOM\n");
		return 1;
	}

	struct camerad_config cfg_base, cfg_den;
	struct camerad_geom g_base, g_den;
	camerad_config_defaults(&cfg_base);
	cfg_base.main_denoise = 0.0f;
	camerad_compute_geom(&cfg_base, sw, sh, &g_base);

	camerad_config_defaults(&cfg_den);
	camerad_compute_geom(&cfg_den, sw, sh, &g_den);

	double base_dy_sum = 0.0, base_duv_sum = 0.0;
	double den_dy_sum = 0.0, den_duv_sum = 0.0;
	double base_spatial_y = 0.0, den_spatial_y = 0.0;
	double base_spatial_uv = 0.0, den_spatial_uv = 0.0;
	const int n_static = 6;

	gpu_pipe_reset_history(gp);
	for (int f = 0; f < n_static; f++) {
		fill_face_scene(src, sw, sh, stride, 0,
				0x12345678u + (uint32_t)f * 9973u, 3.5, 2.0);
		gpu_pipe_upload_nv12(gp, src, sw, sh, stride);
		gpu_pipe_render_main(gp, &g_base, cur_out);
		if (f >= 2) {
			for (size_t i = 0; i < y_plane_sz; i++)
				base_dy_sum += abs((int)cur_out[i] - (int)prev_out[i]);
			for (size_t i = 0; i < uv_plane_sz; i++)
				base_duv_sum += abs((int)cur_out[y_plane_sz + i] - (int)prev_out[y_plane_sz + i]);
		}
		memcpy(prev_out, cur_out, main_sz);
	}
	base_spatial_y = region_std_y(cur_out, MAIN_OUT_WIDTH, 100u, 100u, 450u, 400u);
	base_spatial_uv = region_std_uv(cur_out + y_plane_sz, MAIN_OUT_WIDTH, 50u, 50u, 225u, 200u);
	double base_dy = base_dy_sum / ((double)(n_static - 2) * (double)y_plane_sz);
	double base_duv = base_duv_sum / ((double)(n_static - 2) * (double)uv_plane_sz);

	gpu_pipe_reset_history(gp);
	for (int f = 0; f < n_static; f++) {
		fill_face_scene(src, sw, sh, stride, 0,
				0x12345678u + (uint32_t)f * 9973u, 3.5, 2.0);
		gpu_pipe_upload_nv12(gp, src, sw, sh, stride);
		gpu_pipe_render_main(gp, &g_den, cur_out);
		if (f >= 2) {
			for (size_t i = 0; i < y_plane_sz; i++)
				den_dy_sum += abs((int)cur_out[i] - (int)prev_out[i]);
			for (size_t i = 0; i < uv_plane_sz; i++)
				den_duv_sum += abs((int)cur_out[y_plane_sz + i] - (int)prev_out[y_plane_sz + i]);
		}
		memcpy(prev_out, cur_out, main_sz);
	}
	den_spatial_y = region_std_y(cur_out, MAIN_OUT_WIDTH, 100u, 100u, 450u, 400u);
	den_spatial_uv = region_std_uv(cur_out + y_plane_sz, MAIN_OUT_WIDTH, 50u, 50u, 225u, 200u);
	double den_dy = den_dy_sum / ((double)(n_static - 2) * (double)y_plane_sz);
	double den_duv = den_duv_sum / ((double)(n_static - 2) * (double)uv_plane_sz);
	double dy_ratio = (den_dy > 1e-6) ? (base_dy / den_dy) : 0.0;
	double duv_ratio = (den_duv > 1e-6) ? (base_duv / den_duv) : 0.0;
	double sy_ratio = (den_spatial_y > 1e-6) ? (base_spatial_y / den_spatial_y) : 0.0;
	double suv_ratio = (den_spatial_uv > 1e-6) ? (base_spatial_uv / den_spatial_uv) : 0.0;

	printf("Static MCTF (3040x2880, sigma=3.5): dY %.4f->%.4f (%.2fx), dUV %.4f->%.4f (%.2fx), dim_wall stdY %.3f->%.3f (%.2fx vs bsp, %.2fx vs raw3.5), stdUV %.3f->%.3f (%.2fx)\n",
	       base_dy, den_dy, dy_ratio, base_duv, den_duv, duv_ratio,
	       base_spatial_y, den_spatial_y, sy_ratio, 3.5 / den_spatial_y,
	       base_spatial_uv, den_spatial_uv, suv_ratio);
	if (dy_ratio <= 2.5 || duv_ratio <= 3.5 || sy_ratio <= 2.0 || suv_ratio <= 2.0)
		fails++;

	/* ------------------------------------------------------------------
	 * Test 4b: Sudden step / occlusion zero-ghosting & history reset test
	 * ------------------------------------------------------------------ */
	fill_noisy_frame(src, sw, sh, stride, 0x9ABCDEF1u, true);
	gpu_pipe_upload_nv12(gp, src, sw, sh, stride);
	gpu_pipe_render_main(gp, &g_den, cur_out);

	/* Reference fresh single-frame render with identical g_den (no prior history) */
	gpu_pipe_reset_history(gp);
	gpu_pipe_render_main(gp, &g_den, ref_den);

	/* Verify second reset produces byte-exact identical output */
	gpu_pipe_reset_history(gp);
	gpu_pipe_render_main(gp, &g_den, prev_out);
	int max_reset_diff = 0;
	for (size_t i = 0; i < main_sz; i++) {
		int d = abs((int)prev_out[i] - (int)ref_den[i]);
		if (d > max_reset_diff)
			max_reset_diff = d;
	}

	int max_ghost_y = 0, max_ghost_uv = 0;
	for (uint32_t y = 440u; y < 640u; y++) {
		for (uint32_t x = 760u; x < 1160u; x++) {
			size_t idx = (size_t)y * MAIN_OUT_WIDTH + x;
			int d = abs((int)cur_out[idx] - (int)ref_den[idx]);
			if (d > max_ghost_y)
				max_ghost_y = d;
		}
	}
	for (uint32_t y = 220u; y < 320u; y++) {
		for (uint32_t x = 380u; x < 580u; x++) {
			size_t idx = y_plane_sz + (size_t)y * MAIN_OUT_WIDTH + 2u * x;
			int du = abs((int)cur_out[idx] - (int)ref_den[idx]);
			int dv = abs((int)cur_out[idx + 1u] - (int)ref_den[idx + 1u]);
			if (du > max_ghost_uv) max_ghost_uv = du;
			if (dv > max_ghost_uv) max_ghost_uv = dv;
		}
	}
	printf("Sudden step ghost & reset: ghost_Y=%d (exp=0), ghost_UV=%d (exp=0), reset_diff=%d (exp=0)\n",
	       max_ghost_y, max_ghost_uv, max_reset_diff);
	if (max_ghost_y != 0 || max_ghost_uv != 0 || max_reset_diff != 0)
		fails++;

	/* ------------------------------------------------------------------
	 * Test 4c: Moving synthetic face/edge (+2 px/frame, dim noise sigma=3.5)
	 * Verifies: moving skin noise suppression, edge sharpness, zero trailing
	 * ghosting, and zero chroma bleed across face boundary!
	 * ------------------------------------------------------------------ */
	gpu_pipe_reset_history(gp);
	const int n_move = 6;
	int final_shift = 0;
	for (int f = 0; f < n_move; f++) {
		final_shift = f * 2;
		fill_face_scene(src_1080, MAIN_OUT_WIDTH, MAIN_OUT_HEIGHT,
				MAIN_OUT_WIDTH, final_shift,
				0x77771111u + (uint32_t)f * 4099u, 3.5, 2.0);
		gpu_pipe_upload_nv12(gp, src_1080, MAIN_OUT_WIDTH, MAIN_OUT_HEIGHT, MAIN_OUT_WIDTH);
		gpu_pipe_render_main(gp, &g_id, cur_out);
	}
	int fx0 = (int)(MAIN_OUT_WIDTH / 2u) - 180 + final_shift;
	int fx1 = (int)(MAIN_OUT_WIDTH / 2u) + 180 + final_shift;

	/* Moving skin interior noise (well inside face, below eye bars) */
	double move_skin_std_y = region_std_y(cur_out, MAIN_OUT_WIDTH,
					      (uint32_t)(fx0 + 40), 560u,
					      (uint32_t)(fx1 - 40), 700u);
	double move_skin_std_uv = region_std_uv(cur_out + y_plane_sz, MAIN_OUT_WIDTH,
						(uint32_t)((fx0 + 40) / 2), 280u,
						(uint32_t)((fx1 - 40) / 2), 350u);

	/* Trailing wake behind moving left edge (newly uncovered dim wall, Y=58) */
	double wake_err_sum = 0.0;
	size_t wake_n = 0;
	for (uint32_t y = 440u; y < 640u; y++) {
		const uint8_t *row = cur_out + (size_t)y * MAIN_OUT_WIDTH;
		for (int x = fx0 - 14; x < fx0 - 2; x++) {
			wake_err_sum += fabs((double)row[x] - 58.0);
			wake_n++;
		}
	}
	double wake_mae = wake_err_sum / (double)wake_n;

	/* Edge sharpness across moving face right boundary (fx1-2 inside vs fx1+2 outside) */
	double edge_in_sum = 0.0, edge_out_sum = 0.0;
	double edge_u_in = 0.0, edge_u_out = 0.0;
	for (uint32_t y = 500u; y < 600u; y++) {
		const uint8_t *row = cur_out + (size_t)y * MAIN_OUT_WIDTH;
		edge_in_sum += (double)row[fx1 - 2];
		edge_out_sum += (double)row[fx1 + 2];
	}
	for (uint32_t y = 250u; y < 300u; y++) {
		const uint8_t *row = cur_out + y_plane_sz + (size_t)y * MAIN_OUT_WIDTH;
		edge_u_in += (double)row[2u * (uint32_t)(fx1 / 2 - 2)];
		edge_u_out += (double)row[2u * (uint32_t)(fx1 / 2 + 2)];
	}
	double edge_contrast = (edge_in_sum - edge_out_sum) / 100.0; /* true step = 148 - 58 = 90 */
	double chroma_step = (edge_u_out - edge_u_in) / 50.0;        /* true step = 128 - 110 = 18 */

	/* Fine 2-px vertical hair/texture contrast retention inside moving face */
	double hair_dark_sum = 0.0, hair_skin_sum = 0.0;
	int hair_n = 0;
	for (uint32_t y = (uint32_t)(MAIN_OUT_HEIGHT / 2u - 195);
	     y < (uint32_t)(MAIN_OUT_HEIGHT / 2u - 155); y++) {
		const uint8_t *row = cur_out + (size_t)y * MAIN_OUT_WIDTH;
		for (int gx = 16; gx < 320; gx += 8) {
			hair_dark_sum += (double)row[fx0 + gx];
			hair_skin_sum += (double)row[fx0 + gx + 4];
			hair_n++;
		}
	}
	double hair_contrast = (hair_skin_sum - hair_dark_sum) / (double)hair_n; /* true = 148 - 88 = 60 */

	printf("Moving face MCTF (+2px/f, sigma=3.5): skin_stdY=%.3f (< 1.5, raw=3.5), skin_stdUV=%.3f (< 0.8), wake_MAE=%.3f (< 2.5), edge=%.1f/90 (> 80), hair_2px=%.1f/60 (> 45), chroma_edge=%.1f/18 (> 15)\n",
	       move_skin_std_y, move_skin_std_uv, wake_mae, edge_contrast, hair_contrast, chroma_step);
	if (move_skin_std_y >= 1.5 || move_skin_std_uv >= 0.8 ||
	    wake_mae >= 2.5 || edge_contrast <= 80.0 ||
	    hair_contrast <= 45.0 || chroma_step <= 15.0)
		fails++;

	/* Fast motion (+8 px/frame, beyond +/-2 MV radius): verify spatial bilateral
	 * takeover (no noise eruption) + zero trailing ghosting */
	gpu_pipe_reset_history(gp);
	int fast_shift = 0;
	for (int f = 0; f < 4; f++) {
		fast_shift = f * 8;
		fill_face_scene(src_1080, MAIN_OUT_WIDTH, MAIN_OUT_HEIGHT,
				MAIN_OUT_WIDTH, fast_shift,
				0x44442222u + (uint32_t)f * 7919u, 3.5, 2.0);
		gpu_pipe_upload_nv12(gp, src_1080, MAIN_OUT_WIDTH, MAIN_OUT_HEIGHT, MAIN_OUT_WIDTH);
		gpu_pipe_render_main(gp, &g_id, cur_out);
	}
	int ffx0 = (int)(MAIN_OUT_WIDTH / 2u) - 180 + fast_shift;
	int ffx1 = (int)(MAIN_OUT_WIDTH / 2u) + 180 + fast_shift;
	double fast_skin_std = region_std_y(cur_out, MAIN_OUT_WIDTH,
					    (uint32_t)(ffx0 + 40), 560u,
					    (uint32_t)(ffx1 - 40), 700u);
	double fast_wake_sum = 0.0;
	size_t fast_wake_n = 0;
	for (uint32_t y = 440u; y < 640u; y++) {
		const uint8_t *row = cur_out + (size_t)y * MAIN_OUT_WIDTH;
		for (int x = ffx0 - 14; x < ffx0 - 2; x++) {
			fast_wake_sum += fabs((double)row[x] - 58.0);
			fast_wake_n++;
		}
	}
	double fast_wake_mae = fast_wake_sum / (double)fast_wake_n;
	printf("Fast motion (+8px/f, sigma=3.5): skin_stdY=%.3f (< 1.5, raw=3.5), wake_MAE=%.3f (< 2.0)\n",
	       fast_skin_std, fast_wake_mae);
	if (fast_skin_std >= 1.5 || fast_wake_mae >= 2.0)
		fails++;

	/* ------------------------------------------------------------------
	 * Test 4d: Zero 4-pixel horizontal striping (phase shift invariance)
	 * Test moving vertical edge landing at all 4 phases x % 4 in {0,1,2,3}!
	 * ------------------------------------------------------------------ */
	uint8_t phase_prof_y[4][33];
	uint8_t phase_prof_uv[2][33 * 2];

	for (int phase = 0; phase < 4; phase++) {
		int x_edge = 960 + phase;
		/* Frame 0: vertical edge at x_edge - 24 */
		memset(src_1080, 60, y_plane_sz);
		memset(src_1080 + y_plane_sz, 128, uv_plane_sz);
		for (uint32_t y = 400u; y < 680u; y++) {
			uint8_t *row = src_1080 + (size_t)y * MAIN_OUT_WIDTH;
			for (int x = x_edge - 24; x < x_edge + 120; x++)
				row[x] = 160;
		}
		gpu_pipe_reset_history(gp);
		gpu_pipe_upload_nv12(gp, src_1080, MAIN_OUT_WIDTH, MAIN_OUT_HEIGHT, MAIN_OUT_WIDTH);
		gpu_pipe_render_main(gp, &g_id, cur_out);

		/* Frame 1: edge shifts to x_edge (tests motion + bilateral at phase % 4) */
		memset(src_1080, 60, y_plane_sz);
		for (uint32_t y = 400u; y < 680u; y++) {
			uint8_t *row = src_1080 + (size_t)y * MAIN_OUT_WIDTH;
			for (int x = x_edge; x < x_edge + 120; x++)
				row[x] = 160;
		}
		for (uint32_t y = 200u; y < 340u; y++) {
			uint8_t *row = src_1080 + y_plane_sz + (size_t)y * MAIN_OUT_WIDTH;
			for (int x = x_edge / 2; x < (x_edge + 120) / 2; x++) {
				row[2u * x]     = 100;
				row[2u * x + 1] = 156;
			}
		}
		gpu_pipe_upload_nv12(gp, src_1080, MAIN_OUT_WIDTH, MAIN_OUT_HEIGHT, MAIN_OUT_WIDTH);
		gpu_pipe_render_main(gp, &g_id, cur_out);

		const uint8_t *yrow = cur_out + (size_t)540u * MAIN_OUT_WIDTH;
		for (int k = -16; k <= 16; k++)
			phase_prof_y[phase][k + 16] = yrow[x_edge + k];

		if (phase == 0 || phase == 2) {
			int pidx = phase / 2;
			const uint8_t *uvrow = cur_out + y_plane_sz + (size_t)270u * MAIN_OUT_WIDTH;
			for (int k = -16; k <= 16; k++) {
				int cx = x_edge / 2 + k;
				phase_prof_uv[pidx][(k + 16) * 2]     = uvrow[2u * cx];
				phase_prof_uv[pidx][(k + 16) * 2 + 1] = uvrow[2u * cx + 1];
			}
		}
	}

	int max_phase_diff_y = 0, max_phase_diff_uv = 0;
	for (int phase = 1; phase < 4; phase++) {
		for (int i = 0; i < 33; i++) {
			int d = abs((int)phase_prof_y[phase][i] - (int)phase_prof_y[0][i]);
			if (d > max_phase_diff_y)
				max_phase_diff_y = d;
		}
	}
	for (int i = 0; i < 66; i++) {
		int d = abs((int)phase_prof_uv[1][i] - (int)phase_prof_uv[0][i]);
		if (d > max_phase_diff_uv)
			max_phase_diff_uv = d;
	}
	printf("Per-pixel 4-phase shift invariance (zero 4-px striping): max_phase_diff_Y=%d (exp=0), max_phase_diff_UV=%d (exp=0)\n",
	       max_phase_diff_y, max_phase_diff_uv);
	if (max_phase_diff_y != 0 || max_phase_diff_uv != 0)
		fails++;

	/* ------------------------------------------------------------------
	 * Test 4e: High-noise dark-room Main Camera MCTF test
	 * (meanY=90, raw sigma_Y=5.5, sigma_UV=2.2, TV-like +1.5 global flicker)
	 * Verifies static noise & flicker suppression, moving +2 px/f face skin
	 * & edge/hair/chroma preservation, and sudden step zero-ghosting.
	 * ------------------------------------------------------------------ */
	{
		double dr_dy_sum = 0.0, dr_duv_sum = 0.0;
		const int n_dr = 8;

		gpu_pipe_reset_history(gp);
		for (int f = 0; f < n_dr; f++) {
			double flicker = (f & 1) ? 1.5 : 0.0;
			fill_face_scene_ex(src, sw, sh, stride, 0,
					   0xD4120001u + (uint32_t)f * 131071u,
					   5.5, 2.2, 90, 180, flicker);
			gpu_pipe_upload_nv12(gp, src, sw, sh, stride);
			gpu_pipe_render_main(gp, &g_den, cur_out);
			if (f >= 3) {
				for (size_t i = 0; i < y_plane_sz; i++)
					dr_dy_sum += abs((int)cur_out[i] - (int)prev_out[i]);
				for (size_t i = 0; i < uv_plane_sz; i++)
					dr_duv_sum += abs((int)cur_out[y_plane_sz + i] - (int)prev_out[y_plane_sz + i]);
			}
			memcpy(prev_out, cur_out, main_sz);
		}
		double dr_dy = dr_dy_sum / ((double)(n_dr - 3) * (double)y_plane_sz);
		double dr_duv = dr_duv_sum / ((double)(n_dr - 3) * (double)uv_plane_sz);
		double dr_std_y = region_std_y(cur_out, MAIN_OUT_WIDTH, 100u, 100u, 450u, 400u);
		double dr_std_uv = region_std_uv(cur_out + y_plane_sz, MAIN_OUT_WIDTH, 50u, 50u, 225u, 200u);

		/* Dark-room sudden step zero-ghosting check (step center to bright Y=230, UV=160/96) */
		{
			uint32_t rng_s = 0xD4129999u;
			uint8_t *uv_s = src + (size_t)stride * sh;
			for (uint32_t y = 0; y < sh; y++) {
				uint8_t *row = src + (size_t)y * stride;
				bool in_y = y >= (sh * 3u) / 10u && y < (sh * 7u) / 10u;
				for (uint32_t x = 0; x < sw; x++) {
					int base = (in_y && x >= (sw * 3u) / 10u && x < (sw * 7u) / 10u) ? 230 : 90;
					int n = (int)lround(rand_gauss(&rng_s, 5.5));
					row[x] = clamp_u8_i(base + n, 16, 235);
				}
			}
			for (uint32_t y = 0; y < sh / 2u; y++) {
				uint8_t *row = uv_s + (size_t)y * stride;
				bool in_y = y >= (sh * 3u) / 20u && y < (sh * 7u) / 20u;
				for (uint32_t x = 0; x < sw / 2u; x++) {
					bool in_box = in_y && x >= (sw * 3u) / 20u && x < (sw * 7u) / 20u;
					int bu = in_box ? 160 : 128;
					int bv = in_box ? 96 : 128;
					int nu = (int)lround(rand_gauss(&rng_s, 2.2));
					int nv = (int)lround(rand_gauss(&rng_s, 2.2));
					row[2u * x]     = clamp_u8_i(bu + nu, 16, 240);
					row[2u * x + 1] = clamp_u8_i(bv + nv, 16, 240);
				}
			}
		}
		gpu_pipe_upload_nv12(gp, src, sw, sh, stride);
		gpu_pipe_render_main(gp, &g_den, cur_out);
		gpu_pipe_reset_history(gp);
		gpu_pipe_render_main(gp, &g_den, ref_den);
		int dr_ghost_y = 0, dr_ghost_uv = 0;
		for (uint32_t y = 440u; y < 640u; y++) {
			for (uint32_t x = 760u; x < 1160u; x++) {
				size_t idx = (size_t)y * MAIN_OUT_WIDTH + x;
				int d = abs((int)cur_out[idx] - (int)ref_den[idx]);
				if (d > dr_ghost_y)
					dr_ghost_y = d;
			}
		}
		for (uint32_t y = 220u; y < 320u; y++) {
			for (uint32_t x = 380u; x < 580u; x++) {
				size_t idx = y_plane_sz + (size_t)y * MAIN_OUT_WIDTH + 2u * x;
				int du = abs((int)cur_out[idx] - (int)ref_den[idx]);
				int dv = abs((int)cur_out[idx + 1u] - (int)ref_den[idx + 1u]);
				if (du > dr_ghost_uv) dr_ghost_uv = du;
				if (dv > dr_ghost_uv) dr_ghost_uv = dv;
			}
		}

		/* Dark-room moving +2 px/f face with raw sigma_Y=5.5, sigma_UV=2.2, +1.5 flicker */
		gpu_pipe_reset_history(gp);
		int dr_shift1080 = 0;
		for (int f = 0; f < 6; f++) {
			double flicker = (f & 1) ? 1.5 : 0.0;
			dr_shift1080 = f * 2;
			fill_face_scene_ex(src_1080, MAIN_OUT_WIDTH, MAIN_OUT_HEIGHT,
					   MAIN_OUT_WIDTH, dr_shift1080,
					   0xD4125555u + (uint32_t)f * 32771u,
					   5.5, 2.2, 58, 148, flicker);
			gpu_pipe_upload_nv12(gp, src_1080, MAIN_OUT_WIDTH, MAIN_OUT_HEIGHT, MAIN_OUT_WIDTH);
			gpu_pipe_render_main(gp, &g_id, cur_out);
		}
		int dfx0 = (int)(MAIN_OUT_WIDTH / 2u) - 180 + dr_shift1080;
		int dfx1 = (int)(MAIN_OUT_WIDTH / 2u) + 180 + dr_shift1080;
		double dr_move_skin_y = region_std_y(cur_out, MAIN_OUT_WIDTH,
						     (uint32_t)(dfx0 + 40), 560u,
						     (uint32_t)(dfx1 - 40), 700u);
		double dr_move_skin_uv = region_std_uv(cur_out + y_plane_sz, MAIN_OUT_WIDTH,
						       (uint32_t)((dfx0 + 40) / 2), 280u,
						       (uint32_t)((dfx1 - 40) / 2), 350u);
		double dr_e_in = 0.0, dr_e_out = 0.0, dr_u_in = 0.0, dr_u_out = 0.0;
		for (uint32_t y = 500u; y < 600u; y++) {
			const uint8_t *row = cur_out + (size_t)y * MAIN_OUT_WIDTH;
			dr_e_in += (double)row[dfx1 - 2];
			dr_e_out += (double)row[dfx1 + 2];
		}
		for (uint32_t y = 250u; y < 300u; y++) {
			const uint8_t *row = cur_out + y_plane_sz + (size_t)y * MAIN_OUT_WIDTH;
			dr_u_in += (double)row[2u * (uint32_t)(dfx1 / 2 - 2)];
			dr_u_out += (double)row[2u * (uint32_t)(dfx1 / 2 + 2)];
		}
		double dr_edge = (dr_e_in - dr_e_out) / 100.0;
		double dr_chroma_edge = (dr_u_out - dr_u_in) / 50.0;
		double dr_h_dark = 0.0, dr_h_skin = 0.0;
		int dr_hn = 0;
		for (uint32_t y = (uint32_t)(MAIN_OUT_HEIGHT / 2u - 195);
		     y < (uint32_t)(MAIN_OUT_HEIGHT / 2u - 155); y++) {
			const uint8_t *row = cur_out + (size_t)y * MAIN_OUT_WIDTH;
			for (int gx = 16; gx < 320; gx += 8) {
				dr_h_dark += (double)row[dfx0 + gx];
				dr_h_skin += (double)row[dfx0 + gx + 4];
				dr_hn++;
			}
		}
		double dr_hair = (dr_h_skin - dr_h_dark) / (double)dr_hn;

		printf("Dark-room static (meanY=90, sigmaY=5.5, sigmaUV=2.2, +1.5 flicker): dY=%.4f (< 0.90), dUV=%.4f (< 0.12), stdY=%.3f (< 1.5), stdUV=%.3f (< 0.35), ghost_Y=%d, ghost_UV=%d\n",
		       dr_dy, dr_duv, dr_std_y, dr_std_uv, dr_ghost_y, dr_ghost_uv);
		printf("Dark-room moving (+2px/f, sigmaY=5.5, sigmaUV=2.2, +1.5 flicker): skin_stdY=%.3f (< 2.65), skin_stdUV=%.3f (< 0.45), edge=%.1f/90 (> 80), hair_2px=%.1f/60 (> 55), chroma_edge=%.1f/18 (> 15)\n",
		       dr_move_skin_y, dr_move_skin_uv, dr_edge, dr_hair, dr_chroma_edge);
		if (dr_dy >= 0.90 || dr_duv >= 0.12 || dr_std_y >= 1.5 || dr_std_uv >= 0.35 ||
		    dr_ghost_y != 0 || dr_ghost_uv != 0 ||
		    dr_move_skin_y >= 2.65 || dr_move_skin_uv >= 0.45 ||
		    dr_edge <= 80.0 || dr_hair <= 55.0 || dr_chroma_edge <= 15.0)
			fails++;
	}

	/* ------------------------------------------------------------------
	 * Test 4f: Desk View R16F/RG16F MCTF (static dY/dUV > 3x drop + ghost=0)
	 * ------------------------------------------------------------------ */
	{
		const size_t desk_y_sz = (size_t)DESK_OUT_WIDTH * DESK_OUT_HEIGHT;
		const size_t desk_uv_sz = desk_y_sz / 2u;
		uint8_t *desk_prev = malloc(desk_sz);
		uint8_t *desk_ref = malloc(desk_sz);
		if (!desk_prev || !desk_ref) {
			fprintf(stderr, "OOM\n");
			return 1;
		}

		struct camerad_config dcfg_base, dcfg_den;
		struct camerad_geom dg_base, dg_den;
		camerad_config_defaults(&dcfg_base);
		dcfg_base.main_denoise = 0.0f;
		camerad_compute_geom(&dcfg_base, sw, sh, &dg_base);

		camerad_config_defaults(&dcfg_den);
		camerad_compute_geom(&dcfg_den, sw, sh, &dg_den);

		const int n_desk = 6;
		double dbase_dy_sum = 0.0, dbase_duv_sum = 0.0;
		double dden_dy_sum = 0.0, dden_duv_sum = 0.0;

		gpu_pipe_reset_history(gp);
		for (int f = 0; f < n_desk; f++) {
			fill_desk_noisy_frame(src, sw, sh, stride,
					      0xCAFE0001u + (uint32_t)f * 8191u,
					      3.5, 2.0, false);
			gpu_pipe_upload_nv12(gp, src, sw, sh, stride);
			gpu_pipe_render_desk(gp, &dg_base, gpu_desk);
			if (f >= 2) {
				for (size_t i = 0; i < desk_y_sz; i++)
					dbase_dy_sum += abs((int)gpu_desk[i] - (int)desk_prev[i]);
				for (size_t i = 0; i < desk_uv_sz; i++)
					dbase_duv_sum += abs((int)gpu_desk[desk_y_sz + i] - (int)desk_prev[desk_y_sz + i]);
			}
			memcpy(desk_prev, gpu_desk, desk_sz);
		}
		double dbase_dy = dbase_dy_sum / ((double)(n_desk - 2) * (double)desk_y_sz);
		double dbase_duv = dbase_duv_sum / ((double)(n_desk - 2) * (double)desk_uv_sz);
		double dbase_std_y = region_std_y(gpu_desk, DESK_OUT_WIDTH, 600u, 450u, 1320u, 990u);
		double dbase_std_uv = region_std_uv(gpu_desk + desk_y_sz, DESK_OUT_WIDTH, 300u, 225u, 660u, 495u);

		gpu_pipe_reset_history(gp);
		for (int f = 0; f < n_desk; f++) {
			fill_desk_noisy_frame(src, sw, sh, stride,
					      0xCAFE0001u + (uint32_t)f * 8191u,
					      3.5, 2.0, false);
			gpu_pipe_upload_nv12(gp, src, sw, sh, stride);
			gpu_pipe_render_desk(gp, &dg_den, gpu_desk);
			if (f >= 2) {
				for (size_t i = 0; i < desk_y_sz; i++)
					dden_dy_sum += abs((int)gpu_desk[i] - (int)desk_prev[i]);
				for (size_t i = 0; i < desk_uv_sz; i++)
					dden_duv_sum += abs((int)gpu_desk[desk_y_sz + i] - (int)desk_prev[desk_y_sz + i]);
			}
			memcpy(desk_prev, gpu_desk, desk_sz);
		}
		double dden_dy = dden_dy_sum / ((double)(n_desk - 2) * (double)desk_y_sz);
		double dden_duv = dden_duv_sum / ((double)(n_desk - 2) * (double)desk_uv_sz);
		double desk_std_y = region_std_y(gpu_desk, DESK_OUT_WIDTH, 600u, 450u, 1320u, 990u);
		double desk_std_uv = region_std_uv(gpu_desk + desk_y_sz, DESK_OUT_WIDTH, 300u, 225u, 660u, 495u);
		double desk_dy_ratio = (dden_dy > 1e-6) ? (dbase_dy / dden_dy) : 0.0;
		double desk_duv_ratio = (dden_duv > 1e-6) ? (dbase_duv / dden_duv) : 0.0;

		/* Desk View sudden step zero-ghosting & history reset test */
		fill_desk_noisy_frame(src, sw, sh, stride, 0xCAFEBEEFu, 3.5, 2.0, true);
		gpu_pipe_upload_nv12(gp, src, sw, sh, stride);
		gpu_pipe_render_desk(gp, &dg_den, gpu_desk);

		gpu_pipe_reset_history(gp);
		gpu_pipe_render_desk(gp, &dg_den, desk_ref);

		gpu_pipe_reset_history(gp);
		gpu_pipe_render_desk(gp, &dg_den, desk_prev);
		int desk_reset_diff = 0;
		for (size_t i = 0; i < desk_sz; i++) {
			int d = abs((int)desk_prev[i] - (int)desk_ref[i]);
			if (d > desk_reset_diff)
				desk_reset_diff = d;
		}

		int desk_ghost_y = 0, desk_ghost_uv = 0;
		double step_mean_y = 0.0;
		size_t step_n = 0;
		for (uint32_t y = 520u; y < 920u; y++) {
			for (uint32_t x = 700u; x < 1220u; x++) {
				size_t idx = (size_t)y * DESK_OUT_WIDTH + x;
				int d = abs((int)gpu_desk[idx] - (int)desk_ref[idx]);
				if (d > desk_ghost_y)
					desk_ghost_y = d;
				step_mean_y += (double)desk_ref[idx];
				step_n++;
			}
		}
		step_mean_y /= (double)step_n;
		for (uint32_t y = 260u; y < 460u; y++) {
			for (uint32_t x = 350u; x < 610u; x++) {
				size_t idx = desk_y_sz + (size_t)y * DESK_OUT_WIDTH + 2u * x;
				int du = abs((int)gpu_desk[idx] - (int)desk_ref[idx]);
				int dv = abs((int)gpu_desk[idx + 1u] - (int)desk_ref[idx + 1u]);
				if (du > desk_ghost_uv) desk_ghost_uv = du;
				if (dv > desk_ghost_uv) desk_ghost_uv = dv;
			}
		}

		printf("Desk View R16F/RG16F MCTF (sharpen=%.2f, raw_sigma=3.5): dY %.4f->%.4f (%.2fx > 3), dUV %.4f->%.4f (%.2fx > 3), flat_stdY %.3f->%.3f, flat_stdUV %.3f->%.3f, step_Y=%.1f ghost_Y=%d ghost_UV=%d reset=%d\n",
		       dcfg_den.desk_sharpen, dbase_dy, dden_dy, desk_dy_ratio,
		       dbase_duv, dden_duv, desk_duv_ratio,
		       dbase_std_y, desk_std_y, dbase_std_uv, desk_std_uv,
		       step_mean_y, desk_ghost_y, desk_ghost_uv, desk_reset_diff);
		if (desk_dy_ratio <= 3.0 || desk_duv_ratio <= 3.0 ||
		    desk_std_y >= 2.2 || desk_std_uv >= 1.2 ||
		    step_mean_y < 180.0 ||
		    desk_ghost_y != 0 || desk_ghost_uv != 0 || desk_reset_diff != 0)
			fails++;

		free(desk_prev);
		free(desk_ref);
	}

	GLenum err_tests = glGetError();
	if (err_tests != GL_NO_ERROR) {
		fprintf(stderr, "GL error during tests: 0x%x\n", err_tests);
		fails++;
	}

	/* ------------------------------------------------------------------
	 * Test 5: Full 1920x1080 + 1920x1440 render benchmark loop
	 * ------------------------------------------------------------------ */
	if (bench_frames > 0) {
		camerad_config_defaults(&cfg);
		camerad_compute_geom(&cfg, sw, sh, &g);
		fill_face_scene(src, sw, sh, stride, 0, 0x13579BDFu, 3.5, 2.0);
		gpu_pipe_reset_history(gp);

		/* Warmup */
		for (int i = 0; i < 3; i++) {
			gpu_pipe_upload_nv12(gp, src, sw, sh, stride);
			gpu_pipe_render_main(gp, &g, gpu_main);
			gpu_pipe_render_desk(gp, &g, gpu_desk);
		}
		glFinish();

		double t0 = now_ms();
		for (int i = 0; i < bench_frames; i++) {
			gpu_pipe_upload_nv12(gp, src, sw, sh, stride);
			gpu_pipe_render_main(gp, &g, gpu_main);
		}
		glFinish();
		double t_main = now_ms() - t0;

		/* Main Camera HW-AVE bypass path (main_denoise=0 -> skips Pass 2 GPU MCTF) */
		struct camerad_geom g_bypass = g;
		g_bypass.main_denoise = 0.0f;
		double t0b = now_ms();
		for (int i = 0; i < bench_frames; i++) {
			gpu_pipe_upload_nv12(gp, src, sw, sh, stride);
			gpu_pipe_render_main(gp, &g_bypass, gpu_main);
		}
		glFinish();
		double t_main_bypass = now_ms() - t0b;

		double t1 = now_ms();
		for (int i = 0; i < bench_frames; i++) {
			gpu_pipe_upload_nv12(gp, src, sw, sh, stride);
			gpu_pipe_render_desk(gp, &g, gpu_desk);
		}
		glFinish();
		double t_desk = now_ms() - t1;

		double t2 = now_ms();
		for (int i = 0; i < bench_frames; i++) {
			gpu_pipe_upload_nv12(gp, src, sw, sh, stride);
			gpu_pipe_render_main(gp, &g, gpu_main);
			gpu_pipe_render_desk(gp, &g, gpu_desk);
		}
		glFinish();
		double t_both = now_ms() - t2;

		printf("Benchmark (%d frames, %s, hist=%s):\n",
		       bench_frames, is_hw_gpu ? "HW-GPU" : "llvmpipe",
		       gp->hist_fp16 ? "R16F/RG16F" : "R8/RG8");
		printf("  Main 1920x1080 (upload+dewarp+MCTF+pack+readback): %.2f ms/frame (%.1f fps)\n",
		       t_main / bench_frames, 1000.0 * bench_frames / t_main);
		printf("  Main 1920x1080 (HW-AVE bypass, skip GPU MCTF):     %.2f ms/frame (%.1f fps)\n",
		       t_main_bypass / bench_frames, 1000.0 * bench_frames / t_main_bypass);
		printf("  Desk 1920x1440 (upload+dewarp+MCTF+pack+readback): %.2f ms/frame (%.1f fps)\n",
		       t_desk / bench_frames, 1000.0 * bench_frames / t_desk);
		printf("  Main+Desk combined:                                %.2f ms/frame (%.1f fps)\n",
		       t_both / bench_frames, 1000.0 * bench_frames / t_both);
	}

	GLenum err_final = glGetError();
	if (err_final != GL_NO_ERROR) {
		fprintf(stderr, "GL error at end: 0x%x\n", err_final);
		fails++;
	}

	free(prev_out);
	free(cur_out);
	free(ref_den);
	free(src_1080);
	free(src);
	free(gpu_main);
	free(cpu_main);
	free(gpu_desk);
	free(cpu_desk);
	gpu_pipe_destroy(gp);
	cpu_pipe_destroy(cp);

	if (fails != 0) {
		fprintf(stderr, "GPU SHADER VERIFICATION FAILED (%d checks failed)\n", fails);
		return 1;
	}
	printf("GPU SHADER & PACKING TEST PASSED (all checks, glErr=0x0)\n");
	return 0;
}

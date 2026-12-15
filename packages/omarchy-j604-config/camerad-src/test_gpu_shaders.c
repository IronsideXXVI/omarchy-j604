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

/* Include gpu_pipe.c directly to test the exact shaders & rendering passes
 * on Mesa's surfaceless software renderer (EGL_PLATFORM_SURFACELESS_MESA). */
#include "gpu_pipe.c"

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
		free(gp);
		return NULL;
	}

	glGenVertexArrays(1, &gp->vao);
	glGenTextures(1, &gp->tex_src_y);
	glGenTextures(1, &gp->tex_src_uv);
	glBindTexture(GL_TEXTURE_2D, gp->tex_src_y);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	glBindTexture(GL_TEXTURE_2D, gp->tex_src_uv);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

	if (init_main_prog(&gp->prog_main_y, k_fs_main_y) < 0 ||
	    init_main_prog(&gp->prog_main_uv, k_fs_main_uv) < 0 ||
	    init_desk_prog(&gp->prog_desk_y, k_fs_desk_y) < 0 ||
	    init_desk_prog(&gp->prog_desk_uv, k_fs_desk_uv) < 0)
		return NULL;

	if (create_fbo_target(&gp->main_y, MAIN_OUT_WIDTH / 4u, MAIN_OUT_HEIGHT) < 0 ||
	    create_fbo_target(&gp->main_uv, MAIN_OUT_WIDTH / 4u, MAIN_OUT_HEIGHT / 2u) < 0 ||
	    create_fbo_target(&gp->desk_y, DESK_OUT_WIDTH / 4u, DESK_OUT_HEIGHT) < 0 ||
	    create_fbo_target(&gp->desk_uv, DESK_OUT_WIDTH / 4u, DESK_OUT_HEIGHT / 2u) < 0)
		return NULL;

	printf("Surfaceless GLES3 ready: %s\n", (const char *)glGetString(GL_RENDERER));
	return gp;
}

int main(void)
{
	struct camerad_config cfg;
	struct camerad_geom g;
	struct gpu_pipe *gp = create_surfaceless_gpu_pipe();
	struct cpu_pipe *cp = cpu_pipe_create();
	/* Test non-trivial stride (3072 > 3040) to verify GL_UNPACK_ROW_LENGTH! */
	const uint32_t sw = 3040u, sh = 2880u, stride = 3072u;
	size_t src_sz = (size_t)stride * sh * 3u / 2u;
	size_t main_sz = (size_t)MAIN_OUT_WIDTH * MAIN_OUT_HEIGHT * 3u / 2u;
	size_t desk_sz = (size_t)DESK_OUT_WIDTH * DESK_OUT_HEIGHT * 3u / 2u;
	uint8_t *src = malloc(src_sz);
	uint8_t *gpu_main = malloc(main_sz);
	uint8_t *cpu_main = malloc(main_sz);
	uint8_t *gpu_desk = malloc(desk_sz);
	uint8_t *cpu_desk = malloc(desk_sz);

	if (!gp || !cp || !src || !gpu_main || !cpu_main || !gpu_desk || !cpu_desk) {
		fprintf(stderr, "init failed\n");
		return 1;
	}

	/* Fill smooth gradient in Y, U, V (distinguishes flip, stride, byte-packing!) */
	memset(src, 0, src_sz);
	for (uint32_t y = 0; y < sh; y++) {
		uint8_t *row = src + (size_t)y * stride;
		for (uint32_t x = 0; x < sw; x++) {
			row[x] = (uint8_t)(20u + (x * 100u) / sw + (y * 100u) / sh);
		}
	}
	uint8_t *uv = src + (size_t)stride * sh;
	for (uint32_t y = 0; y < sh / 2u; y++) {
		uint8_t *row = uv + (size_t)y * stride;
		for (uint32_t x = 0; x < sw / 2u; x++) {
			row[2u * x]     = (uint8_t)(40u + (x * 160u) / (sw / 2u));
			row[2u * x + 1] = (uint8_t)(200u - (y * 160u) / (sh / 2u));
		}
	}

	camerad_config_defaults(&cfg);
	cfg.desk_sharpen = 0.0f; /* Compare pure equidistant warp + radial lift + contrast + chroma against CPU */
	camerad_compute_geom(&cfg, sw, sh, &g);

	gpu_pipe_upload_nv12(gp, src, sw, sh, stride);
	gpu_pipe_render_main(gp, &g, gpu_main);
	gpu_pipe_render_desk(gp, &g, gpu_desk);

	cpu_pipe_render_main(cp, &g, src, stride, cpu_main);
	cpu_pipe_render_desk(cp, &g, src, stride, cpu_desk);

	GLenum err = glGetError();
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

	/* Also verify GPU shader with default sharpen=0.40 has zero GL errors and matches CPU */
	camerad_config_defaults(&cfg);
	camerad_compute_geom(&cfg, sw, sh, &g);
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

	/* Verify Main rectilinear with non-zero pitch + k1 + k2 matches CPU */
	camerad_config_defaults(&cfg);
	cfg.main_pitch_deg = 8.0f;
	cfg.k1 = 0.05f;
	cfg.k2 = -0.02f;
	camerad_compute_geom(&cfg, sw, sh, &g);
	gpu_pipe_render_main(gp, &g, gpu_main);
	cpu_pipe_render_main(cp, &g, src, stride, cpu_main);
	GLenum err3 = glGetError();
	int max_diff_main_pitch = 0;
	double mean_diff_main_pitch = 0.0;
	for (size_t i = 0; i < main_sz; i++) {
		int d = abs((int)gpu_main[i] - (int)cpu_main[i]);
		if (d > max_diff_main_pitch) max_diff_main_pitch = d;
		mean_diff_main_pitch += d;
	}
	mean_diff_main_pitch /= (double)main_sz;

	/* Verify Main legacy fallback (main_fov_deg = 0.0, main_k1 = -0.05) matches CPU */
	camerad_config_defaults(&cfg);
	cfg.main_fov_deg = 0.0f;
	cfg.main_k1 = -0.05f;
	camerad_compute_geom(&cfg, sw, sh, &g);
	gpu_pipe_render_main(gp, &g, gpu_main);
	cpu_pipe_render_main(cp, &g, src, stride, cpu_main);
	GLenum err4 = glGetError();
	int max_diff_main_leg = 0;
	double mean_diff_main_leg = 0.0;
	for (size_t i = 0; i < main_sz; i++) {
		int d = abs((int)gpu_main[i] - (int)cpu_main[i]);
		if (d > max_diff_main_leg) max_diff_main_leg = d;
		mean_diff_main_leg += d;
	}
	mean_diff_main_leg /= (double)main_sz;

	/* Verify Main rectilinear 1920x1080 preset0 fallback matches CPU */
	const uint32_t sw_fb = 1920u, sh_fb = 1080u;
	size_t src_fb_sz = (size_t)sw_fb * sh_fb * 3u / 2u;
	uint8_t *src_fb = malloc(src_fb_sz);
	if (!src_fb) {
		fprintf(stderr, "OOM\n");
		return 1;
	}
	for (uint32_t y = 0; y < sh_fb; y++) {
		uint8_t *row = src_fb + (size_t)y * sw_fb;
		for (uint32_t x = 0; x < sw_fb; x++)
			row[x] = (uint8_t)(20u + (x * 100u) / sw_fb + (y * 100u) / sh_fb);
	}
	uint8_t *uv_fb = src_fb + (size_t)sw_fb * sh_fb;
	for (uint32_t y = 0; y < sh_fb / 2u; y++) {
		uint8_t *row = uv_fb + (size_t)y * sw_fb;
		for (uint32_t x = 0; x < sw_fb / 2u; x++) {
			row[2u * x]     = (uint8_t)(40u + (x * 160u) / (sw_fb / 2u));
			row[2u * x + 1] = (uint8_t)(200u - (y * 160u) / (sh_fb / 2u));
		}
	}
	camerad_config_defaults(&cfg);
	camerad_compute_geom(&cfg, sw_fb, sh_fb, &g);
	gpu_pipe_upload_nv12(gp, src_fb, sw_fb, sh_fb, sw_fb);
	gpu_pipe_render_main(gp, &g, gpu_main);
	cpu_pipe_render_main(cp, &g, src_fb, sw_fb, cpu_main);
	GLenum err5 = glGetError();
	int max_diff_main_fb = 0;
	double mean_diff_main_fb = 0.0;
	for (size_t i = 0; i < main_sz; i++) {
		int d = abs((int)gpu_main[i] - (int)cpu_main[i]);
		if (d > max_diff_main_fb) max_diff_main_fb = d;
		mean_diff_main_fb += d;
	}
	mean_diff_main_fb /= (double)main_sz;
	free(src_fb);

	printf("GPU vs CPU Main NV12 rectilinear 68 deg (stride=%u): mean_diff=%.4f, max_diff=%d, glErr=0x%x\n",
	       stride, mean_diff_main, max_diff_main, err);
	printf("GPU vs CPU Main NV12 pitch=8 k1=0.05 k2=-0.02: mean_diff=%.4f, max_diff=%d, glErr=0x%x\n",
	       mean_diff_main_pitch, max_diff_main_pitch, err3);
	printf("GPU vs CPU Main NV12 legacy fov=0 k1=-0.05: mean_diff=%.4f, max_diff=%d, glErr=0x%x\n",
	       mean_diff_main_leg, max_diff_main_leg, err4);
	printf("GPU vs CPU Main NV12 1080p preset0 fallback: mean_diff=%.4f, max_diff=%d, glErr=0x%x\n",
	       mean_diff_main_fb, max_diff_main_fb, err5);
	printf("GPU vs CPU Desk NV12 (stride=%u, sharpen=0.00): mean_diff=%.4f, max_diff=%d, glErr=0x%x\n",
	       stride, mean_diff_desk, max_diff_desk, err);
	printf("GPU vs CPU Desk NV12 (stride=%u, sharpen=%.2f): mean_diff=%.4f, max_diff=%d, glErr=0x%x\n",
	       stride, cfg.desk_sharpen, mean_diff_sharp, max_diff_sharp, err2);

	gpu_pipe_destroy(gp);
	cpu_pipe_destroy(cp);
	free(src); free(gpu_main); free(cpu_main); free(gpu_desk); free(cpu_desk);

	if (err != GL_NO_ERROR || err2 != GL_NO_ERROR ||
	    err3 != GL_NO_ERROR || err4 != GL_NO_ERROR || err5 != GL_NO_ERROR ||
	    max_diff_main > 2 || max_diff_main_pitch > 2 ||
	    max_diff_main_leg > 2 || max_diff_main_fb > 2 ||
	    max_diff_desk > 2 || max_diff_sharp > 2) {
		fprintf(stderr, "GPU SHADER VERIFICATION FAILED\n");
		return 1;
	}
	printf("GPU SHADER & PACKING TEST PASSED\n");
	return 0;
}

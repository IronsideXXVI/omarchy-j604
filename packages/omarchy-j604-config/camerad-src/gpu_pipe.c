/* SPDX-License-Identifier: MIT */
#define _GNU_SOURCE
#include "camerad.h"

#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl3.h>
#include <errno.h>
#include <fcntl.h>
#include <gbm.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

struct fbo_target {
	GLuint fbo;
	GLuint tex;
	uint32_t w;
	uint32_t h;
};

struct dewarp_prog {
	GLuint prog;
	GLint u_tex;
	GLint u_src_size;
	GLint u_out_size;
	GLint u_crop;
	GLint u_main_k1;
	GLint u_intr;       /* main_cx, main_cy, main_f_px, main_f_rect */
	GLint u_dist;       /* k1, k2, main_cos_p, main_sin_p */
	GLint u_sensor_win; /* main_win_x0, main_win_y0, main_win_w, main_win_h */
	GLint u_factory;    /* main_fx_mm, main_fy_mm, 1/main_pitch_mm, use_factory */
	GLint u_fwd0;       /* main_fwd_poly[0..3] */
	GLint u_fwd1;       /* main_fwd_poly[4..7] */
	GLint u_main_gamma;
	GLint u_main_black_floor;
};

struct mctf_y_prog {
	GLuint prog;
	GLint u_cur_tex;
	GLint u_prev_tex;
	GLint u_out_size;
	GLint u_main_denoise;
	GLint u_main_hist_valid;
	GLint u_hist_bias;
};

struct mctf_uv_prog {
	GLuint prog;
	GLint u_cur_uv;
	GLint u_prev_uv;
	GLint u_cur_y;
	GLint u_prev_y;
	GLint u_uv_size;
	GLint u_main_denoise;
	GLint u_main_hist_valid;
	GLint u_hist_bias;
};

struct pack_prog {
	GLuint prog;
	GLint u_tex;
	GLint u_hist_bias;
};

struct desk_prog {
	GLuint prog;
	GLint u_tex;
	GLint u_src_size;
	GLint u_out_size;
	GLint u_intr;    /* cx, cy, f_px, 0 */
	GLint u_dist;    /* k1, k2, cos_a, sin_a */
	GLint u_desk;    /* desk_near, desk_far, desk_width, 0 */
	GLint u_enhance; /* desk_sharpen, desk_lift, desk_contrast, desk_chroma */
};

struct gpu_pipe {
	int drm_fd;
	struct gbm_device *gbm;
	EGLDisplay dpy;
	EGLContext ctx;
	GLuint vao;

	GLuint tex_src_y;
	GLuint tex_src_uv;
	uint32_t src_w;
	uint32_t src_h;

	/* Main Camera 3-pass pipeline: dewarp -> per-pixel MCTF -> NV12 pack */
	struct fbo_target main_dewarp_y;
	struct fbo_target main_dewarp_uv;
	struct fbo_target main_hist_y[2];
	struct fbo_target main_hist_uv[2];
	struct fbo_target main_pack_y;
	struct fbo_target main_pack_uv;
	bool hist_fp16;
	int main_idx;
	bool main_hist_valid;

	/* Desk View 3-pass pipeline: dewarp -> per-pixel MCTF -> NV12 pack */
	struct fbo_target desk_dewarp_y;
	struct fbo_target desk_dewarp_uv;
	struct fbo_target desk_hist_y[2];
	struct fbo_target desk_hist_uv[2];
	struct fbo_target desk_pack_y;
	struct fbo_target desk_pack_uv;
	int desk_idx;
	bool desk_hist_valid;

	struct dewarp_prog prog_main_dewarp_y;
	struct dewarp_prog prog_main_dewarp_uv;
	struct mctf_y_prog prog_main_mctf_y;
	struct mctf_uv_prog prog_main_mctf_uv;
	struct pack_prog prog_pack_y;
	struct pack_prog prog_pack_uv;
	struct desk_prog prog_desk_y;
	struct desk_prog prog_desk_uv;
};

static const char *k_vs_src =
	"#version 300 es\n"
	"void main() {\n"
	"    vec2 pos = vec2((gl_VertexID == 1) ? 3.0 : -1.0,\n"
	"                    (gl_VertexID == 2) ? 3.0 : -1.0);\n"
	"    gl_Position = vec4(pos, 0.0, 1.0);\n"
	"}\n";

/*
 * Pass 1a: Main Camera rectilinear pinhole warp (Y plane) into full-resolution
 * 1920x1080 GL_R8 FBO using exact 9-tap hardware-bilinear Catmull-Rom bicubic
 * resampling (B=0, C=0.5, zero integer-pixel blur) and Apple 0x7002 factory
 * 8-term radial distortion polynomial (equidistant fallback when unavailable).
 */
static const char *k_fs_main_dewarp_y =
	"#version 300 es\n"
	"precision highp float;\n"
	"uniform sampler2D u_tex;\n"
	"uniform vec2 u_src_size;\n"
	"uniform vec2 u_out_size;\n"
	"uniform vec4 u_crop;\n"
	"uniform float u_main_k1;\n"
	"uniform vec4 u_intr;\n"
	"uniform vec4 u_dist;\n"
	"uniform vec4 u_sensor_win;\n"
	"uniform vec4 u_factory;\n"
	"uniform vec4 u_fwd0;\n"
	"uniform vec4 u_fwd1;\n"
	"uniform float u_main_gamma;\n"
	"uniform float u_main_black_floor;\n"
	"out vec4 fragColor;\n"
	"\n"
	"float sample_catmull9_y(sampler2D tex, vec2 uv, vec2 tex_size) {\n"
	"    if (uv.x < 0.0 || uv.x > 1.0 || uv.y < 0.0 || uv.y > 1.0)\n"
	"        return 16.0 / 255.0;\n"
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
	"    float y = w0.y * r0 + w12.y * r12 + w3.y * r3;\n"
	"    return clamp(y, 16.0 / 255.0, 235.0 / 255.0);\n"
	"}\n"
	"\n"
	"float tone_main_y(float y) {\n"
	"    if (u_main_black_floor <= 0.0 && abs(u_main_gamma - 1.0) <= 1e-4)\n"
	"        return y;\n"
	"    float t = clamp((y - (16.0 / 255.0)) * (255.0 / 219.0), 0.0, 1.0);\n"
	"    if (u_main_black_floor > 0.0)\n"
	"        t = clamp((t - u_main_black_floor) / (1.0 - u_main_black_floor), 0.0, 1.0);\n"
	"    if (abs(u_main_gamma - 1.0) > 1e-4 && t > 0.0)\n"
	"        t = pow(t, u_main_gamma);\n"
	"    return clamp((16.0 / 255.0) + t * (219.0 / 255.0), 16.0 / 255.0, 235.0 / 255.0);\n"
	"}\n"
	"\n"
	"vec2 map_main(float u, float v) {\n"
	"    float aspect = u_out_size.x / u_out_size.y;\n"
	"    if (u_intr.w > 0.0) {\n"
	"        float rx = (u - 0.5) * 2.0;\n"
	"        float ry = (v - 0.5) * 2.0 / aspect;\n"
	"        float rz = u_intr.w;\n"
	"        float ry2 = u_dist.z * ry - u_dist.w * rz;\n"
	"        float rz2 = u_dist.w * ry + u_dist.z * rz;\n"
	"        if (rz2 <= 1e-4)\n"
	"            return vec2(-1.0, -1.0);\n"
	"        if (u_factory.w > 0.5) {\n"
	"            float dx = u_factory.x * (rx / rz2);\n"
	"            float dy = u_factory.y * (ry2 / rz2);\n"
	"            float r2 = dx * dx + dy * dy;\n"
	"            float p = u_fwd1.w;\n"
	"            p = p * r2 + u_fwd1.z;\n"
	"            p = p * r2 + u_fwd1.y;\n"
	"            p = p * r2 + u_fwd1.x;\n"
	"            p = p * r2 + u_fwd0.w;\n"
	"            p = p * r2 + u_fwd0.z;\n"
	"            p = p * r2 + u_fwd0.y;\n"
	"            p = p * r2 + u_fwd0.x;\n"
	"            float sc = 1.0 + 0.01 * p;\n"
	"            if (sc <= 0.0)\n"
	"                return vec2(-1.0, -1.0);\n"
	"            float sx = u_intr.x + (dx * sc) * u_factory.z;\n"
	"            float sy = u_intr.y + (dy * sc) * u_factory.z;\n"
	"            return (vec2(sx, sy) - u_sensor_win.xy) / u_sensor_win.zw;\n"
	"        }\n"
	"        float r_xy = length(vec2(rx, ry2));\n"
	"        float theta = atan(r_xy, rz2);\n"
	"        float t2 = theta * theta;\n"
	"        float r_px = u_intr.z * theta * (1.0 + u_dist.x * t2 + u_dist.y * t2 * t2);\n"
	"        if (r_px < 0.0)\n"
	"            return vec2(-1.0, -1.0);\n"
	"        float sc = (r_xy > 1e-6) ? (r_px / r_xy) : 0.0;\n"
	"        float sx = u_intr.x + rx * sc;\n"
	"        float sy = u_intr.y + ry2 * sc;\n"
	"        return (vec2(sx, sy) - u_sensor_win.xy) / u_sensor_win.zw;\n"
	"    }\n"
	"    float nx = (u - 0.5) * 2.0;\n"
	"    float ny = (v - 0.5) * 2.0;\n"
	"    float inv_diag = inversesqrt(aspect * aspect + 1.0);\n"
	"    float ax = nx * aspect * inv_diag;\n"
	"    float ay = ny * inv_diag;\n"
	"    float r2 = ax * ax + ay * ay;\n"
	"    float sc = 1.0 + u_main_k1 * r2;\n"
	"    float du = 0.5 + 0.5 * nx * sc;\n"
	"    float dv = 0.5 + 0.5 * ny * sc;\n"
	"    return u_crop.xy + vec2(du, dv) * u_crop.zw;\n"
	"}\n"
	"\n"
	"void main() {\n"
	"    vec2 uv_out = gl_FragCoord.xy / u_out_size;\n"
	"    float y = tone_main_y(sample_catmull9_y(u_tex, map_main(uv_out.x, uv_out.y), u_src_size));\n"
	"    fragColor = vec4(y, 0.0, 0.0, 1.0);\n"
	"}\n";

/*
 * Pass 1b: Main Camera rectilinear pinhole warp (UV plane) into 960x540 GL_RG8
 * FBO using exact 9-tap hardware-bilinear Mitchell-Netravali (B=1/3, C=1/3)
 * resampling (crisp chroma with zero edge ringing) and factory 0x7002 polynomial.
 */
static const char *k_fs_main_dewarp_uv =
	"#version 300 es\n"
	"precision highp float;\n"
	"uniform sampler2D u_tex;\n"
	"uniform vec2 u_src_size;\n"
	"uniform vec2 u_out_size;\n"
	"uniform vec4 u_crop;\n"
	"uniform float u_main_k1;\n"
	"uniform vec4 u_intr;\n"
	"uniform vec4 u_dist;\n"
	"uniform vec4 u_sensor_win;\n"
	"uniform vec4 u_factory;\n"
	"uniform vec4 u_fwd0;\n"
	"uniform vec4 u_fwd1;\n"
	"out vec4 fragColor;\n"
	"\n"
	"vec2 sample_mitchell9_uv(sampler2D tex, vec2 uv, vec2 tex_size) {\n"
	"    if (uv.x < 0.0 || uv.x > 1.0 || uv.y < 0.0 || uv.y > 1.0)\n"
	"        return vec2(128.0 / 255.0);\n"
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
	"    vec2 c = w0.y * r0 + w12.y * r12 + w3.y * r3;\n"
	"    return clamp(c, 16.0 / 255.0, 240.0 / 255.0);\n"
	"}\n"
	"\n"
	"vec2 map_main(float u, float v) {\n"
	"    float aspect = u_out_size.x / u_out_size.y;\n"
	"    if (u_intr.w > 0.0) {\n"
	"        float rx = (u - 0.5) * 2.0;\n"
	"        float ry = (v - 0.5) * 2.0 / aspect;\n"
	"        float rz = u_intr.w;\n"
	"        float ry2 = u_dist.z * ry - u_dist.w * rz;\n"
	"        float rz2 = u_dist.w * ry + u_dist.z * rz;\n"
	"        if (rz2 <= 1e-4)\n"
	"            return vec2(-1.0, -1.0);\n"
	"        if (u_factory.w > 0.5) {\n"
	"            float dx = u_factory.x * (rx / rz2);\n"
	"            float dy = u_factory.y * (ry2 / rz2);\n"
	"            float r2 = dx * dx + dy * dy;\n"
	"            float p = u_fwd1.w;\n"
	"            p = p * r2 + u_fwd1.z;\n"
	"            p = p * r2 + u_fwd1.y;\n"
	"            p = p * r2 + u_fwd1.x;\n"
	"            p = p * r2 + u_fwd0.w;\n"
	"            p = p * r2 + u_fwd0.z;\n"
	"            p = p * r2 + u_fwd0.y;\n"
	"            p = p * r2 + u_fwd0.x;\n"
	"            float sc = 1.0 + 0.01 * p;\n"
	"            if (sc <= 0.0)\n"
	"                return vec2(-1.0, -1.0);\n"
	"            float sx = u_intr.x + (dx * sc) * u_factory.z;\n"
	"            float sy = u_intr.y + (dy * sc) * u_factory.z;\n"
	"            return (vec2(sx, sy) - u_sensor_win.xy) / u_sensor_win.zw;\n"
	"        }\n"
	"        float r_xy = length(vec2(rx, ry2));\n"
	"        float theta = atan(r_xy, rz2);\n"
	"        float t2 = theta * theta;\n"
	"        float r_px = u_intr.z * theta * (1.0 + u_dist.x * t2 + u_dist.y * t2 * t2);\n"
	"        if (r_px < 0.0)\n"
	"            return vec2(-1.0, -1.0);\n"
	"        float sc = (r_xy > 1e-6) ? (r_px / r_xy) : 0.0;\n"
	"        float sx = u_intr.x + rx * sc;\n"
	"        float sy = u_intr.y + ry2 * sc;\n"
	"        return (vec2(sx, sy) - u_sensor_win.xy) / u_sensor_win.zw;\n"
	"    }\n"
	"    float nx = (u - 0.5) * 2.0;\n"
	"    float ny = (v - 0.5) * 2.0;\n"
	"    float inv_diag = inversesqrt(aspect * aspect + 1.0);\n"
	"    float ax = nx * aspect * inv_diag;\n"
	"    float ay = ny * inv_diag;\n"
	"    float r2 = ax * ax + ay * ay;\n"
	"    float sc = 1.0 + u_main_k1 * r2;\n"
	"    float du = 0.5 + 0.5 * nx * sc;\n"
	"    float dv = 0.5 + 0.5 * ny * sc;\n"
	"    return u_crop.xy + vec2(du, dv) * u_crop.zw;\n"
	"}\n"
	"\n"
	"void main() {\n"
	"    vec2 half_out = u_out_size * 0.5;\n"
	"    vec2 uv_out = gl_FragCoord.xy / half_out;\n"
	"    vec2 c = sample_mitchell9_uv(u_tex, map_main(uv_out.x, uv_out.y), u_src_size * 0.5);\n"
	"    fragColor = vec4(c.x, c.y, 0.0, 1.0);\n"
	"}\n";

/*
 * Pass 2a: Per-pixel Motion-Compensated Spatio-Temporal Filter (Y plane)
 * into GL_R16F (fallback GL_R8) ping-pong history FBO (shared by Main Camera
 * and Desk View):
 *   1. Dark-room calibrated shadow-adaptive 13-tap edge-preserving bilateral.
 *   2. 9-candidate motion-compensated 5-tap cross patch-SAD temporal filter
 *      over (0,0), (+/-1,0), (0,+/-1), (+/-2,0), (0,+/-2) using 25 deduplicated
 *      L1-local fetches, plus shadow-adaptive impulse ghost guard.
 *   3. Adaptive spatial mix + shadow-safe coring edge clarity (applied
 *      before IIR temporal merge to prevent feedback runaway).
 */
static const char *k_fs_main_mctf_y =
	"#version 300 es\n"
	"precision highp float;\n"
	"uniform sampler2D u_cur_tex;\n"
	"uniform sampler2D u_prev_tex;\n"
	"uniform vec2 u_out_size;\n"
	"uniform float u_main_denoise;\n"
	"uniform float u_main_hist_valid;\n"
	"uniform float u_hist_bias;\n"
	"out vec4 fragColor;\n"
	"\n"
	"float fetch_c(ivec2 p, ivec2 maxi) {\n"
	"    return texelFetch(u_cur_tex, clamp(p, ivec2(0), maxi), 0).r;\n"
	"}\n"
	"\n"
	"float fetch_p(ivec2 p, ivec2 maxi) {\n"
	"    return texelFetch(u_prev_tex, clamp(p, ivec2(0), maxi), 0).r + u_hist_bias;\n"
	"}\n"
	"\n"
	"void main() {\n"
	"    ivec2 p = ivec2(gl_FragCoord.xy);\n"
	"    ivec2 maxi = ivec2(u_out_size) - ivec2(1);\n"
	"    float c = texelFetch(u_cur_tex, p, 0).r;\n"
	"    if (u_main_denoise <= 0.001) {\n"
	"        fragColor = vec4(c - u_hist_bias, 0.0, 0.0, 1.0);\n"
	"        return;\n"
	"    }\n"
	"\n"
	"    /* 1. Shadow-adaptive 13-tap edge-preserving spatial bilateral */\n"
	"    float c_l = fetch_c(p + ivec2(-1,  0), maxi);\n"
	"    float c_r = fetch_c(p + ivec2( 1,  0), maxi);\n"
	"    float c_u = fetch_c(p + ivec2( 0, -1), maxi);\n"
	"    float c_d = fetch_c(p + ivec2( 0,  1), maxi);\n"
	"\n"
	"    float shadow_boost = clamp((135.0 / 255.0 - c) / (115.0 / 255.0), 0.0, 1.0);\n"
	"    float sigma_r = (4.5 / 255.0) * (1.0 + 0.90 * shadow_boost);\n"
	"    float inv_2s2 = -0.5 / (sigma_r * sigma_r);\n"
	"\n"
	"    float acc = c;\n"
	"    float wsum = 1.0;\n"
	"    float d, w, v;\n"
	"\n"
	"    d = c_l - c; w = 0.85 * exp(d * d * inv_2s2); acc += w * c_l; wsum += w;\n"
	"    d = c_r - c; w = 0.85 * exp(d * d * inv_2s2); acc += w * c_r; wsum += w;\n"
	"    d = c_u - c; w = 0.85 * exp(d * d * inv_2s2); acc += w * c_u; wsum += w;\n"
	"    d = c_d - c; w = 0.85 * exp(d * d * inv_2s2); acc += w * c_d; wsum += w;\n"
	"\n"
	"    v = fetch_c(p + ivec2(-1, -1), maxi); d = v - c; w = 0.60 * exp(d * d * inv_2s2); acc += w * v; wsum += w;\n"
	"    v = fetch_c(p + ivec2( 1, -1), maxi); d = v - c; w = 0.60 * exp(d * d * inv_2s2); acc += w * v; wsum += w;\n"
	"    v = fetch_c(p + ivec2(-1,  1), maxi); d = v - c; w = 0.60 * exp(d * d * inv_2s2); acc += w * v; wsum += w;\n"
	"    v = fetch_c(p + ivec2( 1,  1), maxi); d = v - c; w = 0.60 * exp(d * d * inv_2s2); acc += w * v; wsum += w;\n"
	"\n"
	"    v = fetch_c(p + ivec2(-2,  0), maxi); d = v - c; w = 0.45 * exp(d * d * inv_2s2); acc += w * v; wsum += w;\n"
	"    v = fetch_c(p + ivec2( 2,  0), maxi); d = v - c; w = 0.45 * exp(d * d * inv_2s2); acc += w * v; wsum += w;\n"
	"    v = fetch_c(p + ivec2( 0, -2), maxi); d = v - c; w = 0.45 * exp(d * d * inv_2s2); acc += w * v; wsum += w;\n"
	"    v = fetch_c(p + ivec2( 0,  2), maxi); d = v - c; w = 0.45 * exp(d * d * inv_2s2); acc += w * v; wsum += w;\n"
	"\n"
	"    float y_bilat = acc / wsum;\n"
	"\n"
	"    /* 2. Static-first motion-compensated 5-tap cross patch-SAD temporal filter */\n"
	"    float motion = 1.0;\n"
	"    float t_weight = 0.0;\n"
	"    float prev_mc = c;\n"
	"\n"
	"    if (u_main_hist_valid > 0.5) {\n"
	"        float p00  = fetch_p(p, maxi);\n"
	"        float pm10 = fetch_p(p + ivec2(-1,  0), maxi);\n"
	"        float pp10 = fetch_p(p + ivec2( 1,  0), maxi);\n"
	"        float p0m1 = fetch_p(p + ivec2( 0, -1), maxi);\n"
	"        float p0p1 = fetch_p(p + ivec2( 0,  1), maxi);\n"
	"\n"
	"        float sad0 = 0.2 * (abs(c - p00) + abs(c_l - pm10) + abs(c_r - pp10) +\n"
	"                            abs(c_u - p0m1) + abs(c_d - p0p1));\n"
	"        float best_sad = sad0;\n"
	"        prev_mc = p00;\n"
	"\n"
	"        /* Only search non-zero MVs when (0,0) exceeds shadow-adaptive noise floor;\n"
	"         * prevents noise-blob chasing in dark rooms and skips 20 fetches across\n"
	"         * static background tiles. */\n"
	"        if (sad0 > (4.5 + 2.0 * shadow_boost) / 255.0) {\n"
	"            float best_score = sad0 * 0.65 - (1.0 / 255.0);\n"
	"            float pm1m1 = fetch_p(p + ivec2(-1, -1), maxi);\n"
	"            float pp1m1 = fetch_p(p + ivec2( 1, -1), maxi);\n"
	"            float pm1p1 = fetch_p(p + ivec2(-1,  1), maxi);\n"
	"            float pp1p1 = fetch_p(p + ivec2( 1,  1), maxi);\n"
	"            float pm20  = fetch_p(p + ivec2(-2,  0), maxi);\n"
	"            float pp20  = fetch_p(p + ivec2( 2,  0), maxi);\n"
	"            float p0m2  = fetch_p(p + ivec2( 0, -2), maxi);\n"
	"            float p0p2  = fetch_p(p + ivec2( 0,  2), maxi);\n"
	"\n"
	"            float sad;\n"
	"            sad = 0.2 * (abs(c - pm10) + abs(c_l - pm20) + abs(c_r - p00) +\n"
	"                         abs(c_u - pm1m1) + abs(c_d - pm1p1));\n"
	"            if (sad < best_score) { best_score = sad; best_sad = sad; prev_mc = pm10; }\n"
	"\n"
	"            sad = 0.2 * (abs(c - pp10) + abs(c_l - p00) + abs(c_r - pp20) +\n"
	"                         abs(c_u - pp1m1) + abs(c_d - pp1p1));\n"
	"            if (sad < best_score) { best_score = sad; best_sad = sad; prev_mc = pp10; }\n"
	"\n"
	"            sad = 0.2 * (abs(c - p0m1) + abs(c_l - pm1m1) + abs(c_r - pp1m1) +\n"
	"                         abs(c_u - p0m2) + abs(c_d - p00));\n"
	"            if (sad < best_score) { best_score = sad; best_sad = sad; prev_mc = p0m1; }\n"
	"\n"
	"            sad = 0.2 * (abs(c - p0p1) + abs(c_l - pm1p1) + abs(c_r - pp1p1) +\n"
	"                         abs(c_u - p00) + abs(c_d - p0p2));\n"
	"            if (sad < best_score) { best_score = sad; best_sad = sad; prev_mc = p0p1; }\n"
	"\n"
	"            sad = 0.2 * (abs(c - pm20) +\n"
	"                         abs(c_l - fetch_p(p + ivec2(-3,  0), maxi)) + abs(c_r - pm10) +\n"
	"                         abs(c_u - fetch_p(p + ivec2(-2, -1), maxi)) +\n"
	"                         abs(c_d - fetch_p(p + ivec2(-2,  1), maxi)));\n"
	"            if (sad < best_score) { best_score = sad; best_sad = sad; prev_mc = pm20; }\n"
	"\n"
	"            sad = 0.2 * (abs(c - pp20) +\n"
	"                         abs(c_l - pp10) + abs(c_r - fetch_p(p + ivec2( 3,  0), maxi)) +\n"
	"                         abs(c_u - fetch_p(p + ivec2( 2, -1), maxi)) +\n"
	"                         abs(c_d - fetch_p(p + ivec2( 2,  1), maxi)));\n"
	"            if (sad < best_score) { best_score = sad; best_sad = sad; prev_mc = pp20; }\n"
	"\n"
	"            sad = 0.2 * (abs(c - p0m2) +\n"
	"                         abs(c_l - fetch_p(p + ivec2(-1, -2), maxi)) +\n"
	"                         abs(c_r - fetch_p(p + ivec2( 1, -2), maxi)) +\n"
	"                         abs(c_u - fetch_p(p + ivec2( 0, -3), maxi)) + abs(c_d - p0m1));\n"
	"            if (sad < best_score) { best_score = sad; best_sad = sad; prev_mc = p0m2; }\n"
	"\n"
	"            sad = 0.2 * (abs(c - p0p2) +\n"
	"                         abs(c_l - fetch_p(p + ivec2(-1,  2), maxi)) +\n"
	"                         abs(c_r - fetch_p(p + ivec2( 1,  2), maxi)) +\n"
	"                         abs(c_u - p0p1) + abs(c_d - fetch_p(p + ivec2( 0,  3), maxi)));\n"
	"            if (sad < best_score) { best_score = sad; best_sad = sad; prev_mc = p0p2; }\n"
	"        }\n"
	"\n"
	"        motion = smoothstep((4.5 + 1.5 * shadow_boost) / 255.0,\n"
	"                            (14.0 + 3.0 * shadow_boost) / 255.0, best_sad);\n"
	"        t_weight = clamp(u_main_denoise * 1.15, 0.0, 0.82) * (1.0 - motion);\n"
	"        float pix_diff = abs(c - prev_mc);\n"
	"        t_weight *= (1.0 - smoothstep((12.0 + 4.0 * shadow_boost) / 255.0,\n"
	"                                      (28.0 + 6.0 * shadow_boost) / 255.0, pix_diff));\n"
	"    }\n"
	"\n"
	"    /* 3. Adaptive spatial mix + shadow-safe coring edge clarity before IIR blend */\n"
	"    float den_scale = clamp(u_main_denoise / 0.65, 0.0, 1.0);\n"
	"    float spatial_mix = mix(0.75, 1.00, motion) * den_scale;\n"
	"    float detail = c - y_bilat;\n"
	"    float core_lo = (6.5 + 4.5 * shadow_boost) / 255.0;\n"
	"    float core_hi = (16.0 + 6.0 * shadow_boost) / 255.0;\n"
	"    float core = smoothstep(core_lo, core_hi, abs(detail));\n"
	"    float y_clean = clamp(mix(c, y_bilat, spatial_mix) + 0.20 * detail * core * den_scale,\n"
	"                          16.0 / 255.0, 235.0 / 255.0);\n"
	"    float y_out = clamp(mix(y_clean, prev_mc, t_weight), 16.0 / 255.0, 235.0 / 255.0);\n"
	"    fragColor = vec4(y_out - u_hist_bias, 0.0, 0.0, 1.0);\n"
	"}\n";

/*
 * Pass 2b: Joint Luma-Guided 13-Tap Edge-Preserving Chroma Bilateral +
 * Per-Pixel Luma+Chroma 5-Tap Cross Patch-SAD Temporal Blend into GL_RG16F
 * (fallback GL_RG8) ping-pong history FBO (shared by Main Camera and Desk View).
 */
static const char *k_fs_main_mctf_uv =
	"#version 300 es\n"
	"precision highp float;\n"
	"uniform sampler2D u_cur_uv;\n"
	"uniform sampler2D u_prev_uv;\n"
	"uniform sampler2D u_cur_y;\n"
	"uniform sampler2D u_prev_y;\n"
	"uniform vec2 u_uv_size;\n"
	"uniform float u_main_denoise;\n"
	"uniform float u_main_hist_valid;\n"
	"uniform float u_hist_bias;\n"
	"out vec4 fragColor;\n"
	"\n"
	"vec2 fetch_uv(sampler2D t, ivec2 p, ivec2 maxi) {\n"
	"    return texelFetch(t, clamp(p, ivec2(0), maxi), 0).rg;\n"
	"}\n"
	"\n"
	"float sample_y_for_uv(sampler2D t, ivec2 p, ivec2 maxi, vec2 inv_uv) {\n"
	"    ivec2 q = clamp(p, ivec2(0), maxi);\n"
	"    return texture(t, (vec2(q) + vec2(0.5)) * inv_uv).r;\n"
	"}\n"
	"\n"
	"void main() {\n"
	"    ivec2 p = ivec2(gl_FragCoord.xy);\n"
	"    ivec2 maxi = ivec2(u_uv_size) - ivec2(1);\n"
	"    vec2 inv_uv = 1.0 / u_uv_size;\n"
	"    vec2 uv_c = texelFetch(u_cur_uv, p, 0).rg;\n"
	"    if (u_main_denoise <= 0.001) {\n"
	"        fragColor = vec4(uv_c - vec2(u_hist_bias), 0.0, 1.0);\n"
	"        return;\n"
	"    }\n"
	"\n"
	"    float y_c = sample_y_for_uv(u_cur_y, p, maxi, inv_uv);\n"
	"    float shadow_boost = clamp((135.0 / 255.0 - y_c) / (115.0 / 255.0), 0.0, 1.0);\n"
	"\n"
	"    /* 1. Shadow-adaptive joint luma-guided 13-tap edge-preserving chroma bilateral */\n"
	"    float sigma_uv = (9.5 + 4.0 * shadow_boost) / 255.0;\n"
	"    float sigma_y = 14.0 / 255.0;\n"
	"    float inv_2suv2 = -0.5 / (sigma_uv * sigma_uv);\n"
	"    float inv_2sy2  = -0.5 / (sigma_y * sigma_y);\n"
	"\n"
	"    vec2 uv_l = fetch_uv(u_cur_uv, p + ivec2(-1,  0), maxi);\n"
	"    vec2 uv_r = fetch_uv(u_cur_uv, p + ivec2( 1,  0), maxi);\n"
	"    vec2 uv_u = fetch_uv(u_cur_uv, p + ivec2( 0, -1), maxi);\n"
	"    vec2 uv_d = fetch_uv(u_cur_uv, p + ivec2( 0,  1), maxi);\n"
	"    float y_l = sample_y_for_uv(u_cur_y, p + ivec2(-1,  0), maxi, inv_uv);\n"
	"    float y_r = sample_y_for_uv(u_cur_y, p + ivec2( 1,  0), maxi, inv_uv);\n"
	"    float y_u = sample_y_for_uv(u_cur_y, p + ivec2( 0, -1), maxi, inv_uv);\n"
	"    float y_d = sample_y_for_uv(u_cur_y, p + ivec2( 0,  1), maxi, inv_uv);\n"
	"\n"
	"    vec2 acc = uv_c;\n"
	"    float wsum = 1.0;\n"
	"    vec2 duv, q_uv;\n"
	"    float dy_val, q_y, w;\n"
	"\n"
	"    duv = uv_l - uv_c; dy_val = y_l - y_c; w = 0.85 * exp(dot(duv, duv) * inv_2suv2 + dy_val * dy_val * inv_2sy2); acc += w * uv_l; wsum += w;\n"
	"    duv = uv_r - uv_c; dy_val = y_r - y_c; w = 0.85 * exp(dot(duv, duv) * inv_2suv2 + dy_val * dy_val * inv_2sy2); acc += w * uv_r; wsum += w;\n"
	"    duv = uv_u - uv_c; dy_val = y_u - y_c; w = 0.85 * exp(dot(duv, duv) * inv_2suv2 + dy_val * dy_val * inv_2sy2); acc += w * uv_u; wsum += w;\n"
	"    duv = uv_d - uv_c; dy_val = y_d - y_c; w = 0.85 * exp(dot(duv, duv) * inv_2suv2 + dy_val * dy_val * inv_2sy2); acc += w * uv_d; wsum += w;\n"
	"\n"
	"    q_uv = fetch_uv(u_cur_uv, p + ivec2(-1, -1), maxi); q_y = sample_y_for_uv(u_cur_y, p + ivec2(-1, -1), maxi, inv_uv);\n"
	"    duv = q_uv - uv_c; dy_val = q_y - y_c; w = 0.60 * exp(dot(duv, duv) * inv_2suv2 + dy_val * dy_val * inv_2sy2); acc += w * q_uv; wsum += w;\n"
	"\n"
	"    q_uv = fetch_uv(u_cur_uv, p + ivec2( 1, -1), maxi); q_y = sample_y_for_uv(u_cur_y, p + ivec2( 1, -1), maxi, inv_uv);\n"
	"    duv = q_uv - uv_c; dy_val = q_y - y_c; w = 0.60 * exp(dot(duv, duv) * inv_2suv2 + dy_val * dy_val * inv_2sy2); acc += w * q_uv; wsum += w;\n"
	"\n"
	"    q_uv = fetch_uv(u_cur_uv, p + ivec2(-1,  1), maxi); q_y = sample_y_for_uv(u_cur_y, p + ivec2(-1,  1), maxi, inv_uv);\n"
	"    duv = q_uv - uv_c; dy_val = q_y - y_c; w = 0.60 * exp(dot(duv, duv) * inv_2suv2 + dy_val * dy_val * inv_2sy2); acc += w * q_uv; wsum += w;\n"
	"\n"
	"    q_uv = fetch_uv(u_cur_uv, p + ivec2( 1,  1), maxi); q_y = sample_y_for_uv(u_cur_y, p + ivec2( 1,  1), maxi, inv_uv);\n"
	"    duv = q_uv - uv_c; dy_val = q_y - y_c; w = 0.60 * exp(dot(duv, duv) * inv_2suv2 + dy_val * dy_val * inv_2sy2); acc += w * q_uv; wsum += w;\n"
	"\n"
	"    q_uv = fetch_uv(u_cur_uv, p + ivec2(-2,  0), maxi); q_y = sample_y_for_uv(u_cur_y, p + ivec2(-2,  0), maxi, inv_uv);\n"
	"    duv = q_uv - uv_c; dy_val = q_y - y_c; w = 0.45 * exp(dot(duv, duv) * inv_2suv2 + dy_val * dy_val * inv_2sy2); acc += w * q_uv; wsum += w;\n"
	"\n"
	"    q_uv = fetch_uv(u_cur_uv, p + ivec2( 2,  0), maxi); q_y = sample_y_for_uv(u_cur_y, p + ivec2( 2,  0), maxi, inv_uv);\n"
	"    duv = q_uv - uv_c; dy_val = q_y - y_c; w = 0.45 * exp(dot(duv, duv) * inv_2suv2 + dy_val * dy_val * inv_2sy2); acc += w * q_uv; wsum += w;\n"
	"\n"
	"    q_uv = fetch_uv(u_cur_uv, p + ivec2( 0, -2), maxi); q_y = sample_y_for_uv(u_cur_y, p + ivec2( 0, -2), maxi, inv_uv);\n"
	"    duv = q_uv - uv_c; dy_val = q_y - y_c; w = 0.45 * exp(dot(duv, duv) * inv_2suv2 + dy_val * dy_val * inv_2sy2); acc += w * q_uv; wsum += w;\n"
	"\n"
	"    q_uv = fetch_uv(u_cur_uv, p + ivec2( 0,  2), maxi); q_y = sample_y_for_uv(u_cur_y, p + ivec2( 0,  2), maxi, inv_uv);\n"
	"    duv = q_uv - uv_c; dy_val = q_y - y_c; w = 0.45 * exp(dot(duv, duv) * inv_2suv2 + dy_val * dy_val * inv_2sy2); acc += w * q_uv; wsum += w;\n"
	"\n"
	"    vec2 uv_bilat = acc / wsum;\n"
	"\n"
	"    /* 2. Per-pixel luma+chroma 5-tap cross patch-SAD temporal blend */\n"
	"    float motion = 1.0;\n"
	"    float t_weight = 0.0;\n"
	"    vec2 prev_c = uv_c;\n"
	"\n"
	"    if (u_main_hist_valid > 0.5) {\n"
	"        vec2 uv_bias = vec2(u_hist_bias);\n"
	"        prev_c = fetch_uv(u_prev_uv, p, maxi) + uv_bias;\n"
	"        vec2 prev_l = fetch_uv(u_prev_uv, p + ivec2(-1,  0), maxi) + uv_bias;\n"
	"        vec2 prev_r = fetch_uv(u_prev_uv, p + ivec2( 1,  0), maxi) + uv_bias;\n"
	"        vec2 prev_u = fetch_uv(u_prev_uv, p + ivec2( 0, -1), maxi) + uv_bias;\n"
	"        vec2 prev_d = fetch_uv(u_prev_uv, p + ivec2( 0,  1), maxi) + uv_bias;\n"
	"\n"
	"        vec2 d0 = abs(uv_c - prev_c);\n"
	"        vec2 dl = abs(uv_l - prev_l);\n"
	"        vec2 dr = abs(uv_r - prev_r);\n"
	"        vec2 du = abs(uv_u - prev_u);\n"
	"        vec2 dd = abs(uv_d - prev_d);\n"
	"        float uv_sad = 0.1 * ((d0.x + d0.y) + (dl.x + dl.y) + (dr.x + dr.y) +\n"
	"                              (du.x + du.y) + (dd.x + dd.y));\n"
	"\n"
	"        float py_c = sample_y_for_uv(u_prev_y, p, maxi, inv_uv) + u_hist_bias;\n"
	"        float py_l = sample_y_for_uv(u_prev_y, p + ivec2(-1,  0), maxi, inv_uv) + u_hist_bias;\n"
	"        float py_r = sample_y_for_uv(u_prev_y, p + ivec2( 1,  0), maxi, inv_uv) + u_hist_bias;\n"
	"        float py_u = sample_y_for_uv(u_prev_y, p + ivec2( 0, -1), maxi, inv_uv) + u_hist_bias;\n"
	"        float py_d = sample_y_for_uv(u_prev_y, p + ivec2( 0,  1), maxi, inv_uv) + u_hist_bias;\n"
	"\n"
	"        float y_sad = 0.2 * (abs(y_c - py_c) + abs(y_l - py_l) + abs(y_r - py_r) +\n"
	"                             abs(y_u - py_u) + abs(y_d - py_d));\n"
	"\n"
	"        float m_uv = smoothstep(3.5 / 255.0, 10.5 / 255.0, uv_sad);\n"
	"        float m_y = smoothstep((5.0 + 2.0 * shadow_boost) / 255.0,\n"
	"                               (16.0 + 3.0 * shadow_boost) / 255.0, y_sad);\n"
	"        float m_imp = smoothstep(10.0 / 255.0, 24.0 / 255.0, max(d0.x, d0.y));\n"
	"        motion = max(max(m_uv, m_y), m_imp);\n"
	"        t_weight = clamp(u_main_denoise * 1.25, 0.0, 0.85) * (1.0 - motion);\n"
	"    }\n"
	"\n"
	"    float den_scale = clamp(u_main_denoise / 0.65, 0.0, 1.0);\n"
	"    float spatial_mix = den_scale;\n"
	"    vec2 uv_clean = mix(uv_c, uv_bilat, spatial_mix);\n"
	"    vec2 uv_out = clamp(mix(uv_clean, prev_c, t_weight), 16.0 / 255.0, 240.0 / 255.0);\n"
	"    fragColor = vec4(uv_out - vec2(u_hist_bias), 0.0, 1.0);\n"
	"}\n";

/*
 * Pass 3a: Pack 4 horizontal Y pixels from hist_y into RGBA8 (480x1080 or 480x1440).
 */
static const char *k_fs_pack_y =
	"#version 300 es\n"
	"precision highp float;\n"
	"uniform sampler2D u_tex;\n"
	"uniform float u_hist_bias;\n"
	"out vec4 fragColor;\n"
	"\n"
	"void main() {\n"
	"    int fx = int(gl_FragCoord.x);\n"
	"    int fy = int(gl_FragCoord.y);\n"
	"    int x0 = fx * 4;\n"
	"    float y0 = texelFetch(u_tex, ivec2(x0,     fy), 0).r;\n"
	"    float y1 = texelFetch(u_tex, ivec2(x0 + 1, fy), 0).r;\n"
	"    float y2 = texelFetch(u_tex, ivec2(x0 + 2, fy), 0).r;\n"
	"    float y3 = texelFetch(u_tex, ivec2(x0 + 3, fy), 0).r;\n"
	"    fragColor = vec4(y0, y1, y2, y3) + vec4(u_hist_bias);\n"
	"}\n";

/*
 * Pass 3b: Pack 2 interleaved UV pairs from hist_uv into RGBA8 (480x540 or 480x720).
 */
static const char *k_fs_pack_uv =
	"#version 300 es\n"
	"precision highp float;\n"
	"uniform sampler2D u_tex;\n"
	"uniform float u_hist_bias;\n"
	"out vec4 fragColor;\n"
	"\n"
	"void main() {\n"
	"    int fx = int(gl_FragCoord.x);\n"
	"    int fy = int(gl_FragCoord.y);\n"
	"    int x0 = fx * 2;\n"
	"    vec2 c0 = texelFetch(u_tex, ivec2(x0,     fy), 0).rg;\n"
	"    vec2 c1 = texelFetch(u_tex, ivec2(x0 + 1, fy), 0).rg;\n"
	"    fragColor = vec4(c0.x, c0.y, c1.x, c1.y) + vec4(u_hist_bias);\n"
	"}\n";

/*
 * Desk View Pass 1a (Y dewarp): 4-tap hardware-bilinear Cubic B-Spline + 5-tap
 * edge-preserving bilateral pre-filter + perspective-aware coring unsharp mask
 * + radial-vignette Schlick exposure boost + gentle S-curve contrast into
 * 1920x1440 GL_R8 FBO for Desk View MCTF.
 */
static const char *k_fs_desk_dewarp_y =
	"#version 300 es\n"
	"precision highp float;\n"
	"uniform sampler2D u_tex;\n"
	"uniform vec2 u_src_size;\n"
	"uniform vec2 u_out_size;\n"
	"uniform vec4 u_intr;\n"
	"uniform vec4 u_dist;\n"
	"uniform vec4 u_desk;\n"
	"uniform vec4 u_enhance;\n"
	"out vec4 fragColor;\n"
	"\n"
	"vec3 map_desk(float u, float v) {\n"
	"    float xw = (0.5 - u) * u_desk.z;\n"
	"    float yw = 1.0;\n"
	"    float zw = (1.0 - v) * u_desk.x + v * u_desk.y;\n"
	"    float xc = xw;\n"
	"    float yc = u_dist.z * yw + u_dist.w * zw;\n"
	"    float zc = -u_dist.w * yw + u_dist.z * zw;\n"
	"    if (zc <= 1e-4)\n"
	"        return vec3(-1.0, -1.0, 0.0);\n"
	"    float r_xy = length(vec2(xc, yc));\n"
	"    float theta = atan(r_xy, zc);\n"
	"    float r_px = u_intr.z * theta * (1.0 + u_dist.x * theta * theta);\n"
	"    if (r_px < 0.0)\n"
	"        return vec3(-1.0, -1.0, 0.0);\n"
	"    float inv_r = (r_xy > 1e-6) ? (r_px / r_xy) : 0.0;\n"
	"    float sx = u_intr.x + xc * inv_r;\n"
	"    float sy = u_intr.y + yc * inv_r;\n"
	"    float r_norm = r_px / (0.5 * u_src_size.x);\n"
	"    return vec3(vec2(sx, sy) / u_src_size, r_norm);\n"
	"}\n"
	"\n"
	"float sample_mitchell9_y(sampler2D tex, vec2 uv, vec2 tex_size) {\n"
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
	"float eval_desk_y(float u, float v) {\n"
	"    vec3 m = map_desk(u, v);\n"
	"    vec2 uv = m.xy;\n"
	"    float r_norm = m.z;\n"
	"    if (uv.x < 0.0 || uv.x > 1.0 || uv.y < 0.0 || uv.y > 1.0)\n"
	"        return 16.0 / 255.0;\n"
	"    float y = sample_mitchell9_y(u_tex, uv, u_src_size);\n"
	"    vec2 d = 1.0 / u_src_size;\n"
	"    float e = texture(u_tex, uv + vec2(d.x, 0.0)).r;\n"
	"    float w = texture(u_tex, uv - vec2(d.x, 0.0)).r;\n"
	"    float s = texture(u_tex, uv + vec2(0.0, d.y)).r;\n"
	"    float n = texture(u_tex, uv - vec2(0.0, d.y)).r;\n"
	"    float inv_2s2 = -0.5 / ((4.5 / 255.0) * (4.5 / 255.0));\n"
	"    float we = 0.70 * exp((e - y) * (e - y) * inv_2s2);\n"
	"    float ww = 0.70 * exp((w - y) * (w - y) * inv_2s2);\n"
	"    float ws = 0.70 * exp((s - y) * (s - y) * inv_2s2);\n"
	"    float wn = 0.70 * exp((n - y) * (n - y) * inv_2s2);\n"
	"    y = (y + we * e + ww * w + ws * s + wn * n) / (1.0 + we + ww + ws + wn);\n"
	"    if (u_enhance.x > 0.001) {\n"
	"        float blur = 0.25 * (n + s + e + w);\n"
	"        float detail = y - blur;\n"
	"        float core = smoothstep(2.0 / 255.0, 5.5 / 255.0, abs(detail));\n"
	"        float persp = 1.0 + 0.25 * v;\n"
	"        float y_sharp = y + u_enhance.x * persp * detail * core;\n"
	"        float lo = min(y, min(min(n, s), min(e, w))) - 0.045;\n"
	"        float hi = max(y, max(max(n, s), max(e, w))) + 0.045;\n"
	"        y = clamp(y_sharp, lo, hi);\n"
	"    }\n"
	"    if (u_enhance.y > 0.001 || u_enhance.z > 0.001) {\n"
	"        float L = clamp((y - (16.0 / 255.0)) * (255.0 / 219.0), 0.0, 1.0);\n"
	"        if (u_enhance.y > 0.001) {\n"
	"            float vig = 0.50 + 0.80 * min(r_norm * r_norm, 1.0);\n"
	"            float gain = 1.0 + 1.85 * u_enhance.y * vig;\n"
	"            L = (gain * L) / (1.0 + (gain - 1.0) * L);\n"
	"        }\n"
	"        if (u_enhance.z > 0.001) {\n"
	"            L = clamp(L + u_enhance.z * L * (1.0 - L) * (2.0 * L - 1.0), 0.0, 1.0);\n"
	"        }\n"
	"        y = L * (219.0 / 255.0) + (16.0 / 255.0);\n"
	"    }\n"
	"    return clamp(y, 16.0 / 255.0, 235.0 / 255.0);\n"
	"}\n"
	"\n"
	"void main() {\n"
	"    vec2 uv_out = gl_FragCoord.xy / u_out_size;\n"
	"    fragColor = vec4(eval_desk_y(uv_out.x, uv_out.y), 0.0, 0.0, 1.0);\n"
	"}\n";

/*
 * Desk View Pass 1b (UV dewarp): 4-tap Cubic B-Spline + light 5-tap
 * edge-preserving chroma bilateral pre-filter + saturation scaling into
 * 960x720 GL_RG8 FBO for Desk View MCTF.
 */
static const char *k_fs_desk_dewarp_uv =
	"#version 300 es\n"
	"precision highp float;\n"
	"uniform sampler2D u_tex;\n"
	"uniform vec2 u_src_size;\n"
	"uniform vec2 u_out_size;\n"
	"uniform vec4 u_intr;\n"
	"uniform vec4 u_dist;\n"
	"uniform vec4 u_desk;\n"
	"uniform vec4 u_enhance;\n"
	"out vec4 fragColor;\n"
	"\n"
	"vec3 map_desk(float u, float v) {\n"
	"    float xw = (0.5 - u) * u_desk.z;\n"
	"    float yw = 1.0;\n"
	"    float zw = (1.0 - v) * u_desk.x + v * u_desk.y;\n"
	"    float xc = xw;\n"
	"    float yc = u_dist.z * yw + u_dist.w * zw;\n"
	"    float zc = -u_dist.w * yw + u_dist.z * zw;\n"
	"    if (zc <= 1e-4)\n"
	"        return vec3(-1.0, -1.0, 0.0);\n"
	"    float r_xy = length(vec2(xc, yc));\n"
	"    float theta = atan(r_xy, zc);\n"
	"    float r_px = u_intr.z * theta * (1.0 + u_dist.x * theta * theta);\n"
	"    if (r_px < 0.0)\n"
	"        return vec3(-1.0, -1.0, 0.0);\n"
	"    float inv_r = (r_xy > 1e-6) ? (r_px / r_xy) : 0.0;\n"
	"    float sx = u_intr.x + xc * inv_r;\n"
	"    float sy = u_intr.y + yc * inv_r;\n"
	"    float r_norm = r_px / (0.5 * u_src_size.x);\n"
	"    return vec3(vec2(sx, sy) / u_src_size, r_norm);\n"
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
	"vec2 eval_desk_uv(float u, float v) {\n"
	"    vec2 uv = map_desk(u, v).xy;\n"
	"    if (uv.x < 0.0 || uv.x > 1.0 || uv.y < 0.0 || uv.y > 1.0)\n"
	"        return vec2(128.0 / 255.0);\n"
	"    vec2 c = sample_mitchell9_uv(u_tex, uv, u_src_size * 0.5);\n"
	"    vec2 d = 2.0 / u_src_size;\n"
	"    vec2 ce = texture(u_tex, uv + vec2(d.x, 0.0)).rg;\n"
	"    vec2 cw = texture(u_tex, uv - vec2(d.x, 0.0)).rg;\n"
	"    vec2 cs = texture(u_tex, uv + vec2(0.0, d.y)).rg;\n"
	"    vec2 cn = texture(u_tex, uv - vec2(0.0, d.y)).rg;\n"
	"    float inv_2s2 = -0.5 / ((6.0 / 255.0) * (6.0 / 255.0));\n"
	"    vec2 de = ce - c;\n"
	"    vec2 dw = cw - c;\n"
	"    vec2 ds = cs - c;\n"
	"    vec2 dn = cn - c;\n"
	"    float we = 0.70 * exp(dot(de, de) * inv_2s2);\n"
	"    float ww = 0.70 * exp(dot(dw, dw) * inv_2s2);\n"
	"    float ws = 0.70 * exp(dot(ds, ds) * inv_2s2);\n"
	"    float wn = 0.70 * exp(dot(dn, dn) * inv_2s2);\n"
	"    c = (c + we * ce + ww * cw + ws * cs + wn * cn) / (1.0 + we + ww + ws + wn);\n"
	"    c = vec2(128.0 / 255.0) + (c - vec2(128.0 / 255.0)) * u_enhance.w;\n"
	"    return clamp(c, 16.0 / 255.0, 240.0 / 255.0);\n"
	"}\n"
	"\n"
	"void main() {\n"
	"    vec2 half_out = u_out_size * 0.5;\n"
	"    vec2 uv_out = gl_FragCoord.xy / half_out;\n"
	"    vec2 c = eval_desk_uv(uv_out.x, uv_out.y);\n"
	"    fragColor = vec4(c.x, c.y, 0.0, 1.0);\n"
	"}\n";

static GLuint compile_shader(GLenum type, const char *src)
{
	GLuint sh = glCreateShader(type);
	GLint ok = 0;

	if (!sh)
		return 0;
	glShaderSource(sh, 1, &src, NULL);
	glCompileShader(sh);
	glGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
	if (!ok) {
		char log[1024];
		glGetShaderInfoLog(sh, sizeof(log), NULL, log);
		LOG_ERR("GLSL compile failed: %s", log);
		glDeleteShader(sh);
		return 0;
	}
	return sh;
}

static GLuint link_program(const char *fs_src)
{
	GLuint vs = compile_shader(GL_VERTEX_SHADER, k_vs_src);
	GLuint fs = compile_shader(GL_FRAGMENT_SHADER, fs_src);
	GLuint prog;
	GLint ok = 0;

	if (!vs || !fs) {
		if (vs)
			glDeleteShader(vs);
		if (fs)
			glDeleteShader(fs);
		return 0;
	}
	prog = glCreateProgram();
	glAttachShader(prog, vs);
	glAttachShader(prog, fs);
	glLinkProgram(prog);
	glDeleteShader(vs);
	glDeleteShader(fs);
	glGetProgramiv(prog, GL_LINK_STATUS, &ok);
	if (!ok) {
		char log[1024];
		glGetProgramInfoLog(prog, sizeof(log), NULL, log);
		LOG_ERR("GLSL link failed: %s", log);
		glDeleteProgram(prog);
		return 0;
	}
	return prog;
}

static int init_dewarp_prog(struct dewarp_prog *dp, const char *fs_src)
{
	dp->prog = link_program(fs_src);
	if (!dp->prog)
		return -1;
	dp->u_tex = glGetUniformLocation(dp->prog, "u_tex");
	dp->u_src_size = glGetUniformLocation(dp->prog, "u_src_size");
	dp->u_out_size = glGetUniformLocation(dp->prog, "u_out_size");
	dp->u_crop = glGetUniformLocation(dp->prog, "u_crop");
	dp->u_main_k1 = glGetUniformLocation(dp->prog, "u_main_k1");
	dp->u_intr = glGetUniformLocation(dp->prog, "u_intr");
	dp->u_dist = glGetUniformLocation(dp->prog, "u_dist");
	dp->u_sensor_win = glGetUniformLocation(dp->prog, "u_sensor_win");
	dp->u_factory = glGetUniformLocation(dp->prog, "u_factory");
	dp->u_fwd0 = glGetUniformLocation(dp->prog, "u_fwd0");
	dp->u_fwd1 = glGetUniformLocation(dp->prog, "u_fwd1");
	dp->u_main_gamma = glGetUniformLocation(dp->prog, "u_main_gamma");
	dp->u_main_black_floor = glGetUniformLocation(dp->prog, "u_main_black_floor");
	return 0;
}

static int init_mctf_y_prog(struct mctf_y_prog *mp, const char *fs_src)
{
	mp->prog = link_program(fs_src);
	if (!mp->prog)
		return -1;
	mp->u_cur_tex = glGetUniformLocation(mp->prog, "u_cur_tex");
	mp->u_prev_tex = glGetUniformLocation(mp->prog, "u_prev_tex");
	mp->u_out_size = glGetUniformLocation(mp->prog, "u_out_size");
	mp->u_main_denoise = glGetUniformLocation(mp->prog, "u_main_denoise");
	mp->u_main_hist_valid = glGetUniformLocation(mp->prog, "u_main_hist_valid");
	mp->u_hist_bias = glGetUniformLocation(mp->prog, "u_hist_bias");
	return 0;
}

static int init_mctf_uv_prog(struct mctf_uv_prog *mp, const char *fs_src)
{
	mp->prog = link_program(fs_src);
	if (!mp->prog)
		return -1;
	mp->u_cur_uv = glGetUniformLocation(mp->prog, "u_cur_uv");
	mp->u_prev_uv = glGetUniformLocation(mp->prog, "u_prev_uv");
	mp->u_cur_y = glGetUniformLocation(mp->prog, "u_cur_y");
	mp->u_prev_y = glGetUniformLocation(mp->prog, "u_prev_y");
	mp->u_uv_size = glGetUniformLocation(mp->prog, "u_uv_size");
	mp->u_main_denoise = glGetUniformLocation(mp->prog, "u_main_denoise");
	mp->u_main_hist_valid = glGetUniformLocation(mp->prog, "u_main_hist_valid");
	mp->u_hist_bias = glGetUniformLocation(mp->prog, "u_hist_bias");
	return 0;
}

static int init_pack_prog(struct pack_prog *pp, const char *fs_src)
{
	pp->prog = link_program(fs_src);
	if (!pp->prog)
		return -1;
	pp->u_tex = glGetUniformLocation(pp->prog, "u_tex");
	pp->u_hist_bias = glGetUniformLocation(pp->prog, "u_hist_bias");
	return 0;
}

static int init_desk_prog(struct desk_prog *dp, const char *fs_src)
{
	dp->prog = link_program(fs_src);
	if (!dp->prog)
		return -1;
	dp->u_tex = glGetUniformLocation(dp->prog, "u_tex");
	dp->u_src_size = glGetUniformLocation(dp->prog, "u_src_size");
	dp->u_out_size = glGetUniformLocation(dp->prog, "u_out_size");
	dp->u_intr = glGetUniformLocation(dp->prog, "u_intr");
	dp->u_dist = glGetUniformLocation(dp->prog, "u_dist");
	dp->u_desk = glGetUniformLocation(dp->prog, "u_desk");
	dp->u_enhance = glGetUniformLocation(dp->prog, "u_enhance");
	return 0;
}

static void destroy_fbo_target(struct fbo_target *t)
{
	if (t->fbo) {
		glDeleteFramebuffers(1, &t->fbo);
		t->fbo = 0;
	}
	if (t->tex) {
		glDeleteTextures(1, &t->tex);
		t->tex = 0;
	}
	t->w = 0;
	t->h = 0;
}

static int create_fbo_target(struct fbo_target *t, uint32_t w, uint32_t h,
			     GLint internal_fmt, GLenum fmt, GLenum type,
			     GLint filter, bool quiet)
{
	GLenum status;
	GLenum gl_err;

	t->w = w;
	t->h = h;
	glGenTextures(1, &t->tex);
	glBindTexture(GL_TEXTURE_2D, t->tex);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	glTexImage2D(GL_TEXTURE_2D, 0, internal_fmt, (GLsizei)w, (GLsizei)h, 0,
		     fmt, type, NULL);
	gl_err = glGetError();

	glGenFramebuffers(1, &t->fbo);
	glBindFramebuffer(GL_FRAMEBUFFER, t->fbo);
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
			       GL_TEXTURE_2D, t->tex, 0);
	status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
	glBindFramebuffer(GL_FRAMEBUFFER, 0);
	glBindTexture(GL_TEXTURE_2D, 0);

	if (gl_err != GL_NO_ERROR || status != GL_FRAMEBUFFER_COMPLETE) {
		if (!quiet)
			LOG_ERR("FBO %ux%u fmt=0x%x incomplete: status=0x%x err=0x%x",
				w, h, internal_fmt, status, gl_err);
		destroy_fbo_target(t);
		while (glGetError() != GL_NO_ERROR)
			;
		return -1;
	}
	return 0;
}

static int gpu_pipe_init_gl(struct gpu_pipe *gp)
{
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
	glBindTexture(GL_TEXTURE_2D, 0);

	if (init_dewarp_prog(&gp->prog_main_dewarp_y, k_fs_main_dewarp_y) < 0 ||
	    init_dewarp_prog(&gp->prog_main_dewarp_uv, k_fs_main_dewarp_uv) < 0 ||
	    init_mctf_y_prog(&gp->prog_main_mctf_y, k_fs_main_mctf_y) < 0 ||
	    init_mctf_uv_prog(&gp->prog_main_mctf_uv, k_fs_main_mctf_uv) < 0 ||
	    init_pack_prog(&gp->prog_pack_y, k_fs_pack_y) < 0 ||
	    init_pack_prog(&gp->prog_pack_uv, k_fs_pack_uv) < 0 ||
	    init_desk_prog(&gp->prog_desk_y, k_fs_desk_dewarp_y) < 0 ||
	    init_desk_prog(&gp->prog_desk_uv, k_fs_desk_dewarp_uv) < 0)
		return -1;

	/* Intermediate dewarp FBOs (8-bit, GL_LINEAR for UV luma guidance) */
	if (create_fbo_target(&gp->main_dewarp_y, MAIN_OUT_WIDTH, MAIN_OUT_HEIGHT,
			      GL_R8, GL_RED, GL_UNSIGNED_BYTE, GL_LINEAR, false) < 0 ||
	    create_fbo_target(&gp->main_dewarp_uv, MAIN_OUT_WIDTH / 2u, MAIN_OUT_HEIGHT / 2u,
			      GL_RG8, GL_RG, GL_UNSIGNED_BYTE, GL_LINEAR, false) < 0 ||
	    create_fbo_target(&gp->desk_dewarp_y, DESK_OUT_WIDTH, DESK_OUT_HEIGHT,
			      GL_R8, GL_RED, GL_UNSIGNED_BYTE, GL_LINEAR, false) < 0 ||
	    create_fbo_target(&gp->desk_dewarp_uv, DESK_OUT_WIDTH / 2u, DESK_OUT_HEIGHT / 2u,
			      GL_RG8, GL_RG, GL_UNSIGNED_BYTE, GL_LINEAR, false) < 0)
		return -1;

	/*
	 * Prefer 16-bit half-float ping-pong history FBOs (GL_R16F / GL_RG16F)
	 * for both Main Camera and Desk View to prevent 8-bit IIR temporal
	 * quantization lock-in; fall back to GL_R8 / GL_RG8 if unsupported.
	 */
	if (create_fbo_target(&gp->main_hist_y[0], MAIN_OUT_WIDTH, MAIN_OUT_HEIGHT,
			      GL_R16F, GL_RED, GL_HALF_FLOAT, GL_LINEAR, true) == 0 &&
	    create_fbo_target(&gp->main_hist_y[1], MAIN_OUT_WIDTH, MAIN_OUT_HEIGHT,
			      GL_R16F, GL_RED, GL_HALF_FLOAT, GL_LINEAR, true) == 0 &&
	    create_fbo_target(&gp->main_hist_uv[0], MAIN_OUT_WIDTH / 2u, MAIN_OUT_HEIGHT / 2u,
			      GL_RG16F, GL_RG, GL_HALF_FLOAT, GL_LINEAR, true) == 0 &&
	    create_fbo_target(&gp->main_hist_uv[1], MAIN_OUT_WIDTH / 2u, MAIN_OUT_HEIGHT / 2u,
			      GL_RG16F, GL_RG, GL_HALF_FLOAT, GL_LINEAR, true) == 0 &&
	    create_fbo_target(&gp->desk_hist_y[0], DESK_OUT_WIDTH, DESK_OUT_HEIGHT,
			      GL_R16F, GL_RED, GL_HALF_FLOAT, GL_LINEAR, true) == 0 &&
	    create_fbo_target(&gp->desk_hist_y[1], DESK_OUT_WIDTH, DESK_OUT_HEIGHT,
			      GL_R16F, GL_RED, GL_HALF_FLOAT, GL_LINEAR, true) == 0 &&
	    create_fbo_target(&gp->desk_hist_uv[0], DESK_OUT_WIDTH / 2u, DESK_OUT_HEIGHT / 2u,
			      GL_RG16F, GL_RG, GL_HALF_FLOAT, GL_LINEAR, true) == 0 &&
	    create_fbo_target(&gp->desk_hist_uv[1], DESK_OUT_WIDTH / 2u, DESK_OUT_HEIGHT / 2u,
			      GL_RG16F, GL_RG, GL_HALF_FLOAT, GL_LINEAR, true) == 0) {
		gp->hist_fp16 = true;
	} else {
		destroy_fbo_target(&gp->main_hist_y[0]);
		destroy_fbo_target(&gp->main_hist_y[1]);
		destroy_fbo_target(&gp->main_hist_uv[0]);
		destroy_fbo_target(&gp->main_hist_uv[1]);
		destroy_fbo_target(&gp->desk_hist_y[0]);
		destroy_fbo_target(&gp->desk_hist_y[1]);
		destroy_fbo_target(&gp->desk_hist_uv[0]);
		destroy_fbo_target(&gp->desk_hist_uv[1]);
		gp->hist_fp16 = false;
		if (create_fbo_target(&gp->main_hist_y[0], MAIN_OUT_WIDTH, MAIN_OUT_HEIGHT,
				      GL_R8, GL_RED, GL_UNSIGNED_BYTE, GL_LINEAR, false) < 0 ||
		    create_fbo_target(&gp->main_hist_y[1], MAIN_OUT_WIDTH, MAIN_OUT_HEIGHT,
				      GL_R8, GL_RED, GL_UNSIGNED_BYTE, GL_LINEAR, false) < 0 ||
		    create_fbo_target(&gp->main_hist_uv[0], MAIN_OUT_WIDTH / 2u, MAIN_OUT_HEIGHT / 2u,
				      GL_RG8, GL_RG, GL_UNSIGNED_BYTE, GL_LINEAR, false) < 0 ||
		    create_fbo_target(&gp->main_hist_uv[1], MAIN_OUT_WIDTH / 2u, MAIN_OUT_HEIGHT / 2u,
				      GL_RG8, GL_RG, GL_UNSIGNED_BYTE, GL_LINEAR, false) < 0 ||
		    create_fbo_target(&gp->desk_hist_y[0], DESK_OUT_WIDTH, DESK_OUT_HEIGHT,
				      GL_R8, GL_RED, GL_UNSIGNED_BYTE, GL_LINEAR, false) < 0 ||
		    create_fbo_target(&gp->desk_hist_y[1], DESK_OUT_WIDTH, DESK_OUT_HEIGHT,
				      GL_R8, GL_RED, GL_UNSIGNED_BYTE, GL_LINEAR, false) < 0 ||
		    create_fbo_target(&gp->desk_hist_uv[0], DESK_OUT_WIDTH / 2u, DESK_OUT_HEIGHT / 2u,
				      GL_RG8, GL_RG, GL_UNSIGNED_BYTE, GL_LINEAR, false) < 0 ||
		    create_fbo_target(&gp->desk_hist_uv[1], DESK_OUT_WIDTH / 2u, DESK_OUT_HEIGHT / 2u,
				      GL_RG8, GL_RG, GL_UNSIGNED_BYTE, GL_LINEAR, false) < 0)
			return -1;
	}

	/* Packed RGBA8 readback targets for Main Camera and Desk View */
	if (create_fbo_target(&gp->main_pack_y, MAIN_OUT_WIDTH / 4u, MAIN_OUT_HEIGHT,
			      GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, GL_NEAREST, false) < 0 ||
	    create_fbo_target(&gp->main_pack_uv, MAIN_OUT_WIDTH / 4u, MAIN_OUT_HEIGHT / 2u,
			      GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, GL_NEAREST, false) < 0 ||
	    create_fbo_target(&gp->desk_pack_y, DESK_OUT_WIDTH / 4u, DESK_OUT_HEIGHT,
			      GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, GL_NEAREST, false) < 0 ||
	    create_fbo_target(&gp->desk_pack_uv, DESK_OUT_WIDTH / 4u, DESK_OUT_HEIGHT / 2u,
			      GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, GL_NEAREST, false) < 0)
		return -1;

	gp->main_idx = 0;
	gp->main_hist_valid = false;
	gp->desk_idx = 0;
	gp->desk_hist_valid = false;
	return 0;
}

struct gpu_pipe *gpu_pipe_create(const char *render_node)
{
	struct gpu_pipe *gp;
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
	PFNEGLGETPLATFORMDISPLAYEXTPROC get_platform_display;

	gp = calloc(1, sizeof(*gp));
	if (!gp)
		return NULL;
	gp->drm_fd = -1;
	gp->dpy = EGL_NO_DISPLAY;
	gp->ctx = EGL_NO_CONTEXT;

	gp->drm_fd = open(render_node, O_RDWR | O_CLOEXEC);
	if (gp->drm_fd < 0) {
		LOG_WARN("cannot open %s: %s", render_node, strerror(errno));
		goto fail;
	}

	gp->gbm = gbm_create_device(gp->drm_fd);
	if (!gp->gbm) {
		LOG_WARN("gbm_create_device(%s) failed", render_node);
		goto fail;
	}

	get_platform_display = (PFNEGLGETPLATFORMDISPLAYEXTPROC)
		eglGetProcAddress("eglGetPlatformDisplayEXT");
	if (get_platform_display) {
		gp->dpy = get_platform_display(EGL_PLATFORM_GBM_KHR,
					       gp->gbm, NULL);
	} else {
		gp->dpy = eglGetDisplay((EGLNativeDisplayType)gp->gbm);
	}
	if (gp->dpy == EGL_NO_DISPLAY) {
		LOG_WARN("EGL GBM display creation failed");
		goto fail;
	}

	if (!eglInitialize(gp->dpy, &major, &minor)) {
		LOG_WARN("eglInitialize failed: 0x%x", eglGetError());
		goto fail;
	}
	if (!eglBindAPI(EGL_OPENGL_ES_API)) {
		LOG_WARN("eglBindAPI(GLES) failed");
		goto fail;
	}

	if (!eglChooseConfig(gp->dpy, cfg_attribs, &cfg, 1, &ncfg) || ncfg < 1) {
		/* Allow configless context if EGL_KHR_no_config_context exists */
		cfg = NULL;
	}

	gp->ctx = eglCreateContext(gp->dpy, cfg, EGL_NO_CONTEXT, ctx_attribs);
	if (gp->ctx == EGL_NO_CONTEXT) {
		LOG_WARN("eglCreateContext(GLES3) failed: 0x%x", eglGetError());
		goto fail;
	}
	if (!eglMakeCurrent(gp->dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, gp->ctx)) {
		LOG_WARN("eglMakeCurrent(surfaceless) failed: 0x%x", eglGetError());
		goto fail;
	}

	if (gpu_pipe_init_gl(gp) < 0)
		goto fail;

	LOG_INFO("GPU pipeline ready on %s (EGL %d.%d, renderer='%s', hist=%s)",
		 render_node, major, minor,
		 (const char *)glGetString(GL_RENDERER),
		 gp->hist_fp16 ? "R16F/RG16F" : "R8/RG8");
	return gp;

fail:
	gpu_pipe_destroy(gp);
	return NULL;
}

void gpu_pipe_destroy(struct gpu_pipe *gp)
{
	if (!gp)
		return;
	if (gp->dpy != EGL_NO_DISPLAY && gp->ctx != EGL_NO_CONTEXT) {
		eglMakeCurrent(gp->dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, gp->ctx);
		destroy_fbo_target(&gp->main_dewarp_y);
		destroy_fbo_target(&gp->main_dewarp_uv);
		destroy_fbo_target(&gp->main_hist_y[0]);
		destroy_fbo_target(&gp->main_hist_y[1]);
		destroy_fbo_target(&gp->main_hist_uv[0]);
		destroy_fbo_target(&gp->main_hist_uv[1]);
		destroy_fbo_target(&gp->main_pack_y);
		destroy_fbo_target(&gp->main_pack_uv);
		destroy_fbo_target(&gp->desk_dewarp_y);
		destroy_fbo_target(&gp->desk_dewarp_uv);
		destroy_fbo_target(&gp->desk_hist_y[0]);
		destroy_fbo_target(&gp->desk_hist_y[1]);
		destroy_fbo_target(&gp->desk_hist_uv[0]);
		destroy_fbo_target(&gp->desk_hist_uv[1]);
		destroy_fbo_target(&gp->desk_pack_y);
		destroy_fbo_target(&gp->desk_pack_uv);
		if (gp->prog_main_dewarp_y.prog)
			glDeleteProgram(gp->prog_main_dewarp_y.prog);
		if (gp->prog_main_dewarp_uv.prog)
			glDeleteProgram(gp->prog_main_dewarp_uv.prog);
		if (gp->prog_main_mctf_y.prog)
			glDeleteProgram(gp->prog_main_mctf_y.prog);
		if (gp->prog_main_mctf_uv.prog)
			glDeleteProgram(gp->prog_main_mctf_uv.prog);
		if (gp->prog_pack_y.prog)
			glDeleteProgram(gp->prog_pack_y.prog);
		if (gp->prog_pack_uv.prog)
			glDeleteProgram(gp->prog_pack_uv.prog);
		if (gp->prog_desk_y.prog)
			glDeleteProgram(gp->prog_desk_y.prog);
		if (gp->prog_desk_uv.prog)
			glDeleteProgram(gp->prog_desk_uv.prog);
		if (gp->tex_src_y)
			glDeleteTextures(1, &gp->tex_src_y);
		if (gp->tex_src_uv)
			glDeleteTextures(1, &gp->tex_src_uv);
		if (gp->vao)
			glDeleteVertexArrays(1, &gp->vao);
		eglMakeCurrent(gp->dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
		eglDestroyContext(gp->dpy, gp->ctx);
	}
	if (gp->dpy != EGL_NO_DISPLAY)
		eglTerminate(gp->dpy);
	if (gp->gbm)
		gbm_device_destroy(gp->gbm);
	if (gp->drm_fd >= 0)
		close(gp->drm_fd);
	free(gp);
}

void gpu_pipe_reset_history(struct gpu_pipe *gp)
{
	if (!gp)
		return;
	gp->main_hist_valid = false;
	gp->main_idx = 0;
	gp->desk_hist_valid = false;
	gp->desk_idx = 0;
}

int gpu_pipe_upload_nv12(struct gpu_pipe *gp, const uint8_t *nv12,
			 uint32_t src_w, uint32_t src_h, uint32_t stride)
{
	const uint8_t *uv_ptr = nv12 + (size_t)stride * (size_t)src_h;

	if (!gp)
		return -EINVAL;

	if (gp->src_w != src_w || gp->src_h != src_h) {
		glBindTexture(GL_TEXTURE_2D, gp->tex_src_y);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, (GLsizei)src_w,
			     (GLsizei)src_h, 0, GL_RED, GL_UNSIGNED_BYTE, NULL);
		glBindTexture(GL_TEXTURE_2D, gp->tex_src_uv);
		glTexImage2D(GL_TEXTURE_2D, 0, GL_RG8, (GLsizei)(src_w / 2u),
			     (GLsizei)(src_h / 2u), 0, GL_RG, GL_UNSIGNED_BYTE, NULL);
		gp->src_w = src_w;
		gp->src_h = src_h;
		gp->main_hist_valid = false;
		gp->main_idx = 0;
		gp->desk_hist_valid = false;
		gp->desk_idx = 0;
	}

	glPixelStorei(GL_UNPACK_ALIGNMENT, 1);

	glPixelStorei(GL_UNPACK_ROW_LENGTH, (GLint)stride);
	glBindTexture(GL_TEXTURE_2D, gp->tex_src_y);
	glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, (GLsizei)src_w, (GLsizei)src_h,
			GL_RED, GL_UNSIGNED_BYTE, nv12);

	glPixelStorei(GL_UNPACK_ROW_LENGTH, (GLint)(stride / 2u));
	glBindTexture(GL_TEXTURE_2D, gp->tex_src_uv);
	glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, (GLsizei)(src_w / 2u),
			(GLsizei)(src_h / 2u), GL_RG, GL_UNSIGNED_BYTE, uv_ptr);

	glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
	glBindTexture(GL_TEXTURE_2D, 0);
	return 0;
}

static void draw_main_dewarp_pass(struct gpu_pipe *gp,
				  const struct dewarp_prog *dp,
				  const struct fbo_target *dst,
				  GLuint src_tex,
				  const struct camerad_geom *g)
{
	glBindFramebuffer(GL_FRAMEBUFFER, dst->fbo);
	glViewport(0, 0, (GLsizei)dst->w, (GLsizei)dst->h);
	glUseProgram(dp->prog);
	glActiveTexture(GL_TEXTURE0);
	glBindTexture(GL_TEXTURE_2D, src_tex);
	glUniform1i(dp->u_tex, 0);
	glUniform2f(dp->u_src_size, (float)g->src_w, (float)g->src_h);
	glUniform2f(dp->u_out_size, (float)MAIN_OUT_WIDTH, (float)MAIN_OUT_HEIGHT);
	glUniform4f(dp->u_crop, g->main_crop_x0, g->main_crop_y0,
		    g->main_crop_w, g->main_crop_h);
	glUniform1f(dp->u_main_k1, g->main_k1);
	glUniform4f(dp->u_intr, g->main_cx, g->main_cy,
		    g->main_f_px, g->main_f_rect);
	glUniform4f(dp->u_dist, g->k1, g->k2,
		    g->main_cos_p, g->main_sin_p);
	glUniform4f(dp->u_sensor_win, g->main_win_x0, g->main_win_y0,
		    g->main_win_w, g->main_win_h);
	glUniform4f(dp->u_factory, g->main_fx_mm, g->main_fy_mm,
		    g->main_pitch_mm > 0.0f ? (1.0f / g->main_pitch_mm) : 0.0f,
		    g->main_use_factory ? 1.0f : 0.0f);
	glUniform4f(dp->u_fwd0, g->main_fwd_poly[0], g->main_fwd_poly[1],
		    g->main_fwd_poly[2], g->main_fwd_poly[3]);
	glUniform4f(dp->u_fwd1, g->main_fwd_poly[4], g->main_fwd_poly[5],
		    g->main_fwd_poly[6], g->main_fwd_poly[7]);
	if (dp->u_main_gamma >= 0)
		glUniform1f(dp->u_main_gamma, g->main_gamma);
	if (dp->u_main_black_floor >= 0)
		glUniform1f(dp->u_main_black_floor, g->main_black_floor);

	glBindVertexArray(gp->vao);
	glDrawArrays(GL_TRIANGLES, 0, 3);
	glBindTexture(GL_TEXTURE_2D, 0);
}

static void draw_mctf_y_pass(struct gpu_pipe *gp,
			     const struct fbo_target *dst,
			     GLuint cur_tex, GLuint prev_tex,
			     float hist_valid, float denoise)
{
	const struct mctf_y_prog *mp = &gp->prog_main_mctf_y;

	glBindFramebuffer(GL_FRAMEBUFFER, dst->fbo);
	glViewport(0, 0, (GLsizei)dst->w, (GLsizei)dst->h);
	glUseProgram(mp->prog);
	glActiveTexture(GL_TEXTURE0);
	glBindTexture(GL_TEXTURE_2D, cur_tex);
	glUniform1i(mp->u_cur_tex, 0);
	glActiveTexture(GL_TEXTURE1);
	glBindTexture(GL_TEXTURE_2D, prev_tex);
	glUniform1i(mp->u_prev_tex, 1);
	glUniform2f(mp->u_out_size, (float)dst->w, (float)dst->h);
	glUniform1f(mp->u_main_denoise, denoise);
	glUniform1f(mp->u_main_hist_valid, hist_valid);
	glUniform1f(mp->u_hist_bias, gp->hist_fp16 ? 0.5f : 0.0f);

	glBindVertexArray(gp->vao);
	glDrawArrays(GL_TRIANGLES, 0, 3);

	glActiveTexture(GL_TEXTURE1);
	glBindTexture(GL_TEXTURE_2D, 0);
	glActiveTexture(GL_TEXTURE0);
	glBindTexture(GL_TEXTURE_2D, 0);
}

static void draw_mctf_uv_pass(struct gpu_pipe *gp,
			      const struct fbo_target *dst,
			      GLuint cur_uv, GLuint prev_uv,
			      GLuint cur_y, GLuint prev_y,
			      float hist_valid, float denoise)
{
	const struct mctf_uv_prog *mp = &gp->prog_main_mctf_uv;

	glBindFramebuffer(GL_FRAMEBUFFER, dst->fbo);
	glViewport(0, 0, (GLsizei)dst->w, (GLsizei)dst->h);
	glUseProgram(mp->prog);
	glActiveTexture(GL_TEXTURE0);
	glBindTexture(GL_TEXTURE_2D, cur_uv);
	glUniform1i(mp->u_cur_uv, 0);
	glActiveTexture(GL_TEXTURE1);
	glBindTexture(GL_TEXTURE_2D, prev_uv);
	glUniform1i(mp->u_prev_uv, 1);
	glActiveTexture(GL_TEXTURE2);
	glBindTexture(GL_TEXTURE_2D, cur_y);
	glUniform1i(mp->u_cur_y, 2);
	glActiveTexture(GL_TEXTURE3);
	glBindTexture(GL_TEXTURE_2D, prev_y);
	glUniform1i(mp->u_prev_y, 3);
	glUniform2f(mp->u_uv_size, (float)dst->w, (float)dst->h);
	glUniform1f(mp->u_main_denoise, denoise);
	glUniform1f(mp->u_main_hist_valid, hist_valid);
	glUniform1f(mp->u_hist_bias, gp->hist_fp16 ? 0.5f : 0.0f);

	glBindVertexArray(gp->vao);
	glDrawArrays(GL_TRIANGLES, 0, 3);

	glActiveTexture(GL_TEXTURE3);
	glBindTexture(GL_TEXTURE_2D, 0);
	glActiveTexture(GL_TEXTURE2);
	glBindTexture(GL_TEXTURE_2D, 0);
	glActiveTexture(GL_TEXTURE1);
	glBindTexture(GL_TEXTURE_2D, 0);
	glActiveTexture(GL_TEXTURE0);
	glBindTexture(GL_TEXTURE_2D, 0);
}

static void draw_pack_pass(struct gpu_pipe *gp, const struct pack_prog *pp,
			   const struct fbo_target *dst, GLuint src_tex,
			   float hist_bias)
{
	glBindFramebuffer(GL_FRAMEBUFFER, dst->fbo);
	glViewport(0, 0, (GLsizei)dst->w, (GLsizei)dst->h);
	glUseProgram(pp->prog);
	glActiveTexture(GL_TEXTURE0);
	glBindTexture(GL_TEXTURE_2D, src_tex);
	glUniform1i(pp->u_tex, 0);
	glUniform1f(pp->u_hist_bias, hist_bias);

	glBindVertexArray(gp->vao);
	glDrawArrays(GL_TRIANGLES, 0, 3);
	glBindTexture(GL_TEXTURE_2D, 0);
}

int gpu_pipe_render_main(struct gpu_pipe *gp, const struct camerad_geom *g,
			 uint8_t *out_nv12)
{
	if (!gp || !out_nv12)
		return -EINVAL;

	/* Pass 1: rectilinear dewarp with Catmull-Rom Y + Mitchell UV */
	draw_main_dewarp_pass(gp, &gp->prog_main_dewarp_y, &gp->main_dewarp_y,
			      gp->tex_src_y, g);
	draw_main_dewarp_pass(gp, &gp->prog_main_dewarp_uv, &gp->main_dewarp_uv,
			      gp->tex_src_uv, g);

	if (g->main_denoise <= 0.001f) {
		/*
		 * Skip Pass 2 GPU MCTF completely when hardware AVE MCTF is
		 * active or denoising is disabled: pack directly from Pass 1
		 * dewarp FBOs with zero fp16 bias round-trip.
		 */
		draw_pack_pass(gp, &gp->prog_pack_y, &gp->main_pack_y,
			       gp->main_dewarp_y.tex, 0.0f);
		draw_pack_pass(gp, &gp->prog_pack_uv, &gp->main_pack_uv,
			       gp->main_dewarp_uv.tex, 0.0f);
		gp->main_hist_valid = false;
	} else {
		int read_idx = gp->main_idx & 1;
		int write_idx = read_idx ^ 1;
		float hist_valid = gp->main_hist_valid ? 1.0f : 0.0f;
		float hist_bias = gp->hist_fp16 ? 0.5f : 0.0f;

		draw_mctf_y_pass(gp, &gp->main_hist_y[write_idx],
				 gp->main_dewarp_y.tex, gp->main_hist_y[read_idx].tex,
				 hist_valid, g->main_denoise);
		draw_mctf_uv_pass(gp, &gp->main_hist_uv[write_idx],
				  gp->main_dewarp_uv.tex, gp->main_hist_uv[read_idx].tex,
				  gp->main_dewarp_y.tex, gp->main_hist_y[read_idx].tex,
				  hist_valid, g->main_denoise);
		draw_pack_pass(gp, &gp->prog_pack_y, &gp->main_pack_y,
			       gp->main_hist_y[write_idx].tex, hist_bias);
		draw_pack_pass(gp, &gp->prog_pack_uv, &gp->main_pack_uv,
			       gp->main_hist_uv[write_idx].tex, hist_bias);
		gp->main_idx = write_idx;
		gp->main_hist_valid = true;
	}

	/* Batched sync readback of packed Y and UV planes */
	glPixelStorei(GL_PACK_ALIGNMENT, 1);
	glBindFramebuffer(GL_FRAMEBUFFER, gp->main_pack_y.fbo);
	glReadPixels(0, 0, (GLsizei)gp->main_pack_y.w, (GLsizei)gp->main_pack_y.h,
		     GL_RGBA, GL_UNSIGNED_BYTE, out_nv12);
	glBindFramebuffer(GL_FRAMEBUFFER, gp->main_pack_uv.fbo);
	glReadPixels(0, 0, (GLsizei)gp->main_pack_uv.w, (GLsizei)gp->main_pack_uv.h,
		     GL_RGBA, GL_UNSIGNED_BYTE,
		     out_nv12 + (size_t)MAIN_OUT_WIDTH * MAIN_OUT_HEIGHT);
	glBindFramebuffer(GL_FRAMEBUFFER, 0);

	return 0;
}

static void draw_desk_pass(struct gpu_pipe *gp, const struct desk_prog *dp,
			   const struct fbo_target *dst, GLuint src_tex,
			   const struct camerad_geom *g)
{
	glBindFramebuffer(GL_FRAMEBUFFER, dst->fbo);
	glViewport(0, 0, (GLsizei)dst->w, (GLsizei)dst->h);
	glUseProgram(dp->prog);
	glActiveTexture(GL_TEXTURE0);
	glBindTexture(GL_TEXTURE_2D, src_tex);
	glUniform1i(dp->u_tex, 0);
	glUniform2f(dp->u_src_size, (float)g->src_w, (float)g->src_h);
	glUniform2f(dp->u_out_size, (float)DESK_OUT_WIDTH, (float)DESK_OUT_HEIGHT);
	glUniform4f(dp->u_intr, g->cx, g->cy, g->f_px, 0.0f);
	glUniform4f(dp->u_dist, g->k1, g->k2, g->cos_a, g->sin_a);
	glUniform4f(dp->u_desk, g->desk_near, g->desk_far, g->desk_width, 0.0f);
	glUniform4f(dp->u_enhance, g->desk_sharpen, g->desk_lift,
		    g->desk_contrast, g->desk_chroma);

	glBindVertexArray(gp->vao);
	glDrawArrays(GL_TRIANGLES, 0, 3);
	glBindTexture(GL_TEXTURE_2D, 0);
}

int gpu_pipe_render_desk(struct gpu_pipe *gp, const struct camerad_geom *g,
			 uint8_t *out_nv12)
{
	int read_idx;
	int write_idx;
	float hist_valid;
	float desk_denoise;

	if (!gp || !out_nv12)
		return -EINVAL;

	read_idx = gp->desk_idx & 1;
	write_idx = read_idx ^ 1;
	hist_valid = gp->desk_hist_valid ? 1.0f : 0.0f;
	desk_denoise = g->main_denoise * 0.85f;

	/* Submit all 6 Desk View passes back-to-back before stalling for readback */
	draw_desk_pass(gp, &gp->prog_desk_y, &gp->desk_dewarp_y, gp->tex_src_y, g);
	draw_desk_pass(gp, &gp->prog_desk_uv, &gp->desk_dewarp_uv, gp->tex_src_uv, g);
	draw_mctf_y_pass(gp, &gp->desk_hist_y[write_idx],
			 gp->desk_dewarp_y.tex, gp->desk_hist_y[read_idx].tex,
			 hist_valid, desk_denoise);
	draw_mctf_uv_pass(gp, &gp->desk_hist_uv[write_idx],
			  gp->desk_dewarp_uv.tex, gp->desk_hist_uv[read_idx].tex,
			  gp->desk_dewarp_y.tex, gp->desk_hist_y[read_idx].tex,
			  hist_valid, desk_denoise);
	draw_pack_pass(gp, &gp->prog_pack_y, &gp->desk_pack_y,
		       gp->desk_hist_y[write_idx].tex,
		       gp->hist_fp16 ? 0.5f : 0.0f);
	draw_pack_pass(gp, &gp->prog_pack_uv, &gp->desk_pack_uv,
		       gp->desk_hist_uv[write_idx].tex,
		       gp->hist_fp16 ? 0.5f : 0.0f);

	/* Batched sync readback of packed Desk View Y and UV planes */
	glPixelStorei(GL_PACK_ALIGNMENT, 1);
	glBindFramebuffer(GL_FRAMEBUFFER, gp->desk_pack_y.fbo);
	glReadPixels(0, 0, (GLsizei)gp->desk_pack_y.w, (GLsizei)gp->desk_pack_y.h,
		     GL_RGBA, GL_UNSIGNED_BYTE, out_nv12);
	glBindFramebuffer(GL_FRAMEBUFFER, gp->desk_pack_uv.fbo);
	glReadPixels(0, 0, (GLsizei)gp->desk_pack_uv.w, (GLsizei)gp->desk_pack_uv.h,
		     GL_RGBA, GL_UNSIGNED_BYTE,
		     out_nv12 + (size_t)DESK_OUT_WIDTH * DESK_OUT_HEIGHT);
	glBindFramebuffer(GL_FRAMEBUFFER, 0);

	gp->desk_idx = write_idx;
	gp->desk_hist_valid = true;
	return 0;
}

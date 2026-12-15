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

struct main_prog {
	GLuint prog;
	GLint u_tex;
	GLint u_prev_tex;
	GLint u_src_size;
	GLint u_out_size;
	GLint u_crop;
	GLint u_main_k1;
	GLint u_intr;       /* main_cx, main_cy, main_f_px, main_f_rect */
	GLint u_dist;       /* k1, k2, main_cos_p, main_sin_p */
	GLint u_sensor_win; /* main_win_x0, main_win_y0, main_win_w, main_win_h */
	GLint u_main_denoise;
	GLint u_main_gamma;
	GLint u_main_black_floor;
	GLint u_main_hist_valid;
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

	struct fbo_target main_y[2];
	struct fbo_target main_uv[2];
	int main_idx;
	bool main_hist_valid;
	struct fbo_target desk_y;
	struct fbo_target desk_uv;

	struct main_prog prog_main_y;
	struct main_prog prog_main_uv;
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

static const char *k_fs_main_y =
	"#version 300 es\n"
	"precision highp float;\n"
	"uniform sampler2D u_tex;\n"
	"uniform sampler2D u_prev_tex;\n"
	"uniform vec2 u_src_size;\n"
	"uniform vec2 u_out_size;\n"
	"uniform vec4 u_crop;\n"
	"uniform float u_main_k1;\n"
	"uniform vec4 u_intr;\n"
	"uniform vec4 u_dist;\n"
	"uniform vec4 u_sensor_win;\n"
	"uniform float u_main_denoise;\n"
	"uniform float u_main_gamma;\n"
	"uniform float u_main_black_floor;\n"
	"uniform float u_main_hist_valid;\n"
	"out vec4 fragColor;\n"
	"\n"
	"float sample_mitchell(vec2 uv) {\n"
	"    if (uv.x < 0.0 || uv.x > 1.0 || uv.y < 0.0 || uv.y > 1.0)\n"
	"        return 16.0 / 255.0;\n"
	"    vec2 p = uv * u_src_size - vec2(0.5);\n"
	"    ivec2 i0 = ivec2(floor(p));\n"
	"    vec2 f = p - vec2(i0);\n"
	"    vec2 f2 = f * f;\n"
	"    vec2 f3 = f2 * f;\n"
	"    vec2 w0 = (1.0 - 9.0 * f + 15.0 * f2 - 7.0 * f3) * (1.0 / 18.0);\n"
	"    vec2 w1 = (16.0 - 36.0 * f2 + 21.0 * f3) * (1.0 / 18.0);\n"
	"    vec2 w2 = (1.0 + 9.0 * f + 27.0 * f2 - 21.0 * f3) * (1.0 / 18.0);\n"
	"    vec2 w3 = (-6.0 * f2 + 7.0 * f3) * (1.0 / 18.0);\n"
	"    ivec2 maxi = ivec2(u_src_size) - ivec2(1);\n"
	"    float wx[4] = float[4](w0.x, w1.x, w2.x, w3.x);\n"
	"    float wy[4] = float[4](w0.y, w1.y, w2.y, w3.y);\n"
	"    float acc = 0.0;\n"
	"    for (int dy = -1; dy <= 2; dy++) {\n"
	"        int sy = clamp(i0.y + dy, 0, maxi.y);\n"
	"        float row = 0.0;\n"
	"        for (int dx = -1; dx <= 2; dx++) {\n"
	"            int sx = clamp(i0.x + dx, 0, maxi.x);\n"
	"            row += wx[dx + 1] * texelFetch(u_tex, ivec2(sx, sy), 0).r;\n"
	"        }\n"
	"        acc += wy[dy + 1] * row;\n"
	"    }\n"
	"    return clamp(acc, 16.0 / 255.0, 235.0 / 255.0);\n"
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
	"    int fx = int(gl_FragCoord.x);\n"
	"    int fy = int(gl_FragCoord.y);\n"
	"    float v = (float(fy) + 0.5) / u_out_size.y;\n"
	"    float x0 = float(fx * 4);\n"
	"    float y0 = tone_main_y(sample_mitchell(map_main((x0 + 0.5) / u_out_size.x, v)));\n"
	"    float y1 = tone_main_y(sample_mitchell(map_main((x0 + 1.5) / u_out_size.x, v)));\n"
	"    float y2 = tone_main_y(sample_mitchell(map_main((x0 + 2.5) / u_out_size.x, v)));\n"
	"    float y3 = tone_main_y(sample_mitchell(map_main((x0 + 3.5) / u_out_size.x, v)));\n"
	"    vec4 cur = vec4(y0, y1, y2, y3);\n"
	"    if (u_main_hist_valid > 0.5 && u_main_denoise > 0.001) {\n"
	"        vec4 prev = texelFetch(u_prev_tex, ivec2(fx, fy), 0);\n"
	"        vec4 diff = abs(cur - prev);\n"
	"        float d_quad = max(max(diff.x, diff.y), max(diff.z, diff.w));\n"
	"        vec4 d = max(diff, vec4(d_quad * 0.75));\n"
	"        vec4 motion = smoothstep(vec4(4.0 / 255.0), vec4(14.0 / 255.0), d);\n"
	"        float min_alpha = 1.0 - clamp(u_main_denoise, 0.0, 0.85);\n"
	"        vec4 alpha = mix(vec4(min_alpha), vec4(1.0), motion);\n"
	"        cur = clamp(mix(prev, cur, alpha), 16.0 / 255.0, 235.0 / 255.0);\n"
	"    }\n"
	"    fragColor = cur;\n"
	"}\n";

static const char *k_fs_main_uv =
	"#version 300 es\n"
	"precision highp float;\n"
	"uniform sampler2D u_tex;\n"
	"uniform sampler2D u_prev_tex;\n"
	"uniform vec2 u_src_size;\n"
	"uniform vec2 u_out_size;\n"
	"uniform vec4 u_crop;\n"
	"uniform float u_main_k1;\n"
	"uniform vec4 u_intr;\n"
	"uniform vec4 u_dist;\n"
	"uniform vec4 u_sensor_win;\n"
	"uniform float u_main_denoise;\n"
	"uniform float u_main_hist_valid;\n"
	"out vec4 fragColor;\n"
	"\n"
	"vec2 sample_uv(vec2 uv) {\n"
	"    if (uv.x < 0.0 || uv.x > 1.0 || uv.y < 0.0 || uv.y > 1.0)\n"
	"        return vec2(128.0 / 255.0);\n"
	"    return clamp(texture(u_tex, uv).rg, 16.0 / 255.0, 240.0 / 255.0);\n"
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
	"    int fx = int(gl_FragCoord.x);\n"
	"    int fy = int(gl_FragCoord.y);\n"
	"    vec2 half_out = u_out_size * 0.5;\n"
	"    float v = (float(fy) + 0.5) / half_out.y;\n"
	"    float u0 = (float(fx * 2) + 0.5) / half_out.x;\n"
	"    float u1 = (float(fx * 2 + 1) + 0.5) / half_out.x;\n"
	"    vec2 c0 = sample_uv(map_main(u0, v));\n"
	"    vec2 c1 = sample_uv(map_main(u1, v));\n"
	"    vec4 cur = vec4(c0.x, c0.y, c1.x, c1.y);\n"
	"    if (u_main_hist_valid > 0.5 && u_main_denoise > 0.001) {\n"
	"        vec4 prev = texelFetch(u_prev_tex, ivec2(fx, fy), 0);\n"
	"        vec4 diff = abs(cur - prev);\n"
	"        float d_quad = max(max(diff.x, diff.y), max(diff.z, diff.w));\n"
	"        vec4 d = max(diff, vec4(d_quad * 0.75));\n"
	"        vec4 motion = smoothstep(vec4(3.0 / 255.0), vec4(10.0 / 255.0), d);\n"
	"        float min_alpha = 1.0 - clamp(u_main_denoise * 1.15, 0.0, 0.88);\n"
	"        vec4 alpha = mix(vec4(min_alpha), vec4(1.0), motion);\n"
	"        cur = clamp(mix(prev, cur, alpha), 16.0 / 255.0, 240.0 / 255.0);\n"
	"    }\n"
	"    fragColor = cur;\n"
	"}\n";

static const char *k_fs_desk_y =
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
	"float sample_catmull(vec2 uv) {\n"
	"    vec2 p = uv * u_src_size - vec2(0.5);\n"
	"    ivec2 i0 = ivec2(floor(p));\n"
	"    vec2 f = p - vec2(i0);\n"
	"    vec2 f2 = f * f;\n"
	"    vec2 f3 = f2 * f;\n"
	"    vec2 w0 = -0.5 * f + f2 - 0.5 * f3;\n"
	"    vec2 w1 = 1.0 - 2.5 * f2 + 1.5 * f3;\n"
	"    vec2 w2 = 0.5 * f + 2.0 * f2 - 1.5 * f3;\n"
	"    vec2 w3 = -0.5 * f2 + 0.5 * f3;\n"
	"    ivec2 maxi = ivec2(u_src_size) - ivec2(1);\n"
	"    float wx[4] = float[4](w0.x, w1.x, w2.x, w3.x);\n"
	"    float wy[4] = float[4](w0.y, w1.y, w2.y, w3.y);\n"
	"    float acc = 0.0;\n"
	"    for (int dy = -1; dy <= 2; dy++) {\n"
	"        int sy = clamp(i0.y + dy, 0, maxi.y);\n"
	"        float row = 0.0;\n"
	"        for (int dx = -1; dx <= 2; dx++) {\n"
	"            int sx = clamp(i0.x + dx, 0, maxi.x);\n"
	"            row += wx[dx + 1] * texelFetch(u_tex, ivec2(sx, sy), 0).r;\n"
	"        }\n"
	"        acc += wy[dy + 1] * row;\n"
	"    }\n"
	"    return acc;\n"
	"}\n"
	"\n"
	"float eval_desk_y(float u, float v) {\n"
	"    vec3 m = map_desk(u, v);\n"
	"    vec2 uv = m.xy;\n"
	"    float r_norm = m.z;\n"
	"    if (uv.x < 0.0 || uv.x > 1.0 || uv.y < 0.0 || uv.y > 1.0)\n"
	"        return 16.0 / 255.0;\n"
	"    float y = sample_catmull(uv);\n"
	"    if (u_enhance.x > 0.001) {\n"
	"        vec2 d = 1.0 / u_src_size;\n"
	"        float e = texture(u_tex, uv + vec2(d.x, 0.0)).r;\n"
	"        float w = texture(u_tex, uv - vec2(d.x, 0.0)).r;\n"
	"        float s = texture(u_tex, uv + vec2(0.0, d.y)).r;\n"
	"        float n = texture(u_tex, uv - vec2(0.0, d.y)).r;\n"
	"        float blur = 0.25 * (n + s + e + w);\n"
	"        float detail = y - blur;\n"
	"        float core = smoothstep(1.2 / 255.0, 4.0 / 255.0, abs(detail));\n"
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
	"    int fx = int(gl_FragCoord.x);\n"
	"    int fy = int(gl_FragCoord.y);\n"
	"    float v = (float(fy) + 0.5) / u_out_size.y;\n"
	"    float x0 = float(fx * 4);\n"
	"    float y0 = eval_desk_y((x0 + 0.5) / u_out_size.x, v);\n"
	"    float y1 = eval_desk_y((x0 + 1.5) / u_out_size.x, v);\n"
	"    float y2 = eval_desk_y((x0 + 2.5) / u_out_size.x, v);\n"
	"    float y3 = eval_desk_y((x0 + 3.5) / u_out_size.x, v);\n"
	"    fragColor = vec4(y0, y1, y2, y3);\n"
	"}\n";

static const char *k_fs_desk_uv =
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
	"vec2 eval_desk_uv(float u, float v) {\n"
	"    vec2 uv = map_desk(u, v).xy;\n"
	"    if (uv.x < 0.0 || uv.x > 1.0 || uv.y < 0.0 || uv.y > 1.0)\n"
	"        return vec2(128.0 / 255.0);\n"
	"    vec2 c = texture(u_tex, uv).rg;\n"
	"    c = vec2(128.0 / 255.0) + (c - vec2(128.0 / 255.0)) * u_enhance.w;\n"
	"    return clamp(c, 16.0 / 255.0, 240.0 / 255.0);\n"
	"}\n"
	"\n"
	"void main() {\n"
	"    int fx = int(gl_FragCoord.x);\n"
	"    int fy = int(gl_FragCoord.y);\n"
	"    vec2 half_out = u_out_size * 0.5;\n"
	"    float v = (float(fy) + 0.5) / half_out.y;\n"
	"    float u0 = (float(fx * 2) + 0.5) / half_out.x;\n"
	"    float u1 = (float(fx * 2 + 1) + 0.5) / half_out.x;\n"
	"    vec2 c0 = eval_desk_uv(u0, v);\n"
	"    vec2 c1 = eval_desk_uv(u1, v);\n"
	"    fragColor = vec4(c0.x, c0.y, c1.x, c1.y);\n"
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

static int init_main_prog(struct main_prog *mp, const char *fs_src)
{
	mp->prog = link_program(fs_src);
	if (!mp->prog)
		return -1;
	mp->u_tex = glGetUniformLocation(mp->prog, "u_tex");
	mp->u_prev_tex = glGetUniformLocation(mp->prog, "u_prev_tex");
	mp->u_src_size = glGetUniformLocation(mp->prog, "u_src_size");
	mp->u_out_size = glGetUniformLocation(mp->prog, "u_out_size");
	mp->u_crop = glGetUniformLocation(mp->prog, "u_crop");
	mp->u_main_k1 = glGetUniformLocation(mp->prog, "u_main_k1");
	mp->u_intr = glGetUniformLocation(mp->prog, "u_intr");
	mp->u_dist = glGetUniformLocation(mp->prog, "u_dist");
	mp->u_sensor_win = glGetUniformLocation(mp->prog, "u_sensor_win");
	mp->u_main_denoise = glGetUniformLocation(mp->prog, "u_main_denoise");
	mp->u_main_gamma = glGetUniformLocation(mp->prog, "u_main_gamma");
	mp->u_main_black_floor = glGetUniformLocation(mp->prog, "u_main_black_floor");
	mp->u_main_hist_valid = glGetUniformLocation(mp->prog, "u_main_hist_valid");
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

static int create_fbo_target(struct fbo_target *t, uint32_t w, uint32_t h)
{
	GLenum status;

	t->w = w;
	t->h = h;
	glGenTextures(1, &t->tex);
	glBindTexture(GL_TEXTURE_2D, t->tex);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, (GLsizei)w, (GLsizei)h, 0,
		     GL_RGBA, GL_UNSIGNED_BYTE, NULL);

	glGenFramebuffers(1, &t->fbo);
	glBindFramebuffer(GL_FRAMEBUFFER, t->fbo);
	glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
			       GL_TEXTURE_2D, t->tex, 0);
	status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
	glBindFramebuffer(GL_FRAMEBUFFER, 0);
	if (status != GL_FRAMEBUFFER_COMPLETE) {
		LOG_ERR("FBO %ux%u incomplete: 0x%x", w, h, status);
		return -1;
	}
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
		goto fail;

	if (create_fbo_target(&gp->main_y[0], MAIN_OUT_WIDTH / 4u, MAIN_OUT_HEIGHT) < 0 ||
	    create_fbo_target(&gp->main_y[1], MAIN_OUT_WIDTH / 4u, MAIN_OUT_HEIGHT) < 0 ||
	    create_fbo_target(&gp->main_uv[0], MAIN_OUT_WIDTH / 4u, MAIN_OUT_HEIGHT / 2u) < 0 ||
	    create_fbo_target(&gp->main_uv[1], MAIN_OUT_WIDTH / 4u, MAIN_OUT_HEIGHT / 2u) < 0 ||
	    create_fbo_target(&gp->desk_y, DESK_OUT_WIDTH / 4u, DESK_OUT_HEIGHT) < 0 ||
	    create_fbo_target(&gp->desk_uv, DESK_OUT_WIDTH / 4u, DESK_OUT_HEIGHT / 2u) < 0)
		goto fail;
	gp->main_idx = 0;
	gp->main_hist_valid = false;

	LOG_INFO("GPU pipeline ready on %s (EGL %d.%d, renderer='%s')",
		 render_node, major, minor,
		 (const char *)glGetString(GL_RENDERER));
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
		destroy_fbo_target(&gp->main_y[0]);
		destroy_fbo_target(&gp->main_y[1]);
		destroy_fbo_target(&gp->main_uv[0]);
		destroy_fbo_target(&gp->main_uv[1]);
		destroy_fbo_target(&gp->desk_y);
		destroy_fbo_target(&gp->desk_uv);
		if (gp->prog_main_y.prog)
			glDeleteProgram(gp->prog_main_y.prog);
		if (gp->prog_main_uv.prog)
			glDeleteProgram(gp->prog_main_uv.prog);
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
	return 0;
}

static void draw_main_pass(struct gpu_pipe *gp, const struct main_prog *mp,
			   const struct fbo_target *dst, GLuint src_tex,
			   GLuint prev_tex, float hist_valid,
			   const struct camerad_geom *g, uint8_t *out_bytes)
{
	glBindFramebuffer(GL_FRAMEBUFFER, dst->fbo);
	glViewport(0, 0, (GLsizei)dst->w, (GLsizei)dst->h);
	glUseProgram(mp->prog);
	glActiveTexture(GL_TEXTURE0);
	glBindTexture(GL_TEXTURE_2D, src_tex);
	glUniform1i(mp->u_tex, 0);
	if (mp->u_prev_tex >= 0) {
		glActiveTexture(GL_TEXTURE1);
		glBindTexture(GL_TEXTURE_2D, prev_tex);
		glUniform1i(mp->u_prev_tex, 1);
	}
	glUniform2f(mp->u_src_size, (float)g->src_w, (float)g->src_h);
	glUniform2f(mp->u_out_size, (float)MAIN_OUT_WIDTH, (float)MAIN_OUT_HEIGHT);
	glUniform4f(mp->u_crop, g->main_crop_x0, g->main_crop_y0,
		    g->main_crop_w, g->main_crop_h);
	glUniform1f(mp->u_main_k1, g->main_k1);
	glUniform4f(mp->u_intr, g->main_cx, g->main_cy,
		    g->main_f_px, g->main_f_rect);
	glUniform4f(mp->u_dist, g->k1, g->k2,
		    g->main_cos_p, g->main_sin_p);
	glUniform4f(mp->u_sensor_win, g->main_win_x0, g->main_win_y0,
		    g->main_win_w, g->main_win_h);
	if (mp->u_main_denoise >= 0)
		glUniform1f(mp->u_main_denoise, g->main_denoise);
	if (mp->u_main_gamma >= 0)
		glUniform1f(mp->u_main_gamma, g->main_gamma);
	if (mp->u_main_black_floor >= 0)
		glUniform1f(mp->u_main_black_floor, g->main_black_floor);
	if (mp->u_main_hist_valid >= 0)
		glUniform1f(mp->u_main_hist_valid, hist_valid);

	glBindVertexArray(gp->vao);
	glDrawArrays(GL_TRIANGLES, 0, 3);

	if (mp->u_prev_tex >= 0) {
		glActiveTexture(GL_TEXTURE1);
		glBindTexture(GL_TEXTURE_2D, 0);
		glActiveTexture(GL_TEXTURE0);
	}

	glPixelStorei(GL_PACK_ALIGNMENT, 1);
	glReadPixels(0, 0, (GLsizei)dst->w, (GLsizei)dst->h,
		     GL_RGBA, GL_UNSIGNED_BYTE, out_bytes);
}

int gpu_pipe_render_main(struct gpu_pipe *gp, const struct camerad_geom *g,
			 uint8_t *out_nv12)
{
	int read_idx;
	int write_idx;
	float hist_valid;

	if (!gp || !out_nv12)
		return -EINVAL;

	read_idx = gp->main_idx & 1;
	write_idx = read_idx ^ 1;
	hist_valid = gp->main_hist_valid ? 1.0f : 0.0f;

	draw_main_pass(gp, &gp->prog_main_y, &gp->main_y[write_idx],
		       gp->tex_src_y, gp->main_y[read_idx].tex,
		       hist_valid, g, out_nv12);
	draw_main_pass(gp, &gp->prog_main_uv, &gp->main_uv[write_idx],
		       gp->tex_src_uv, gp->main_uv[read_idx].tex,
		       hist_valid, g,
		       out_nv12 + (size_t)MAIN_OUT_WIDTH * MAIN_OUT_HEIGHT);
	glBindFramebuffer(GL_FRAMEBUFFER, 0);

	gp->main_idx = write_idx;
	gp->main_hist_valid = true;
	return 0;
}

static void draw_desk_pass(struct gpu_pipe *gp, const struct desk_prog *dp,
			   const struct fbo_target *dst, GLuint src_tex,
			   const struct camerad_geom *g, uint8_t *out_bytes)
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

	glPixelStorei(GL_PACK_ALIGNMENT, 1);
	glReadPixels(0, 0, (GLsizei)dst->w, (GLsizei)dst->h,
		     GL_RGBA, GL_UNSIGNED_BYTE, out_bytes);
}

int gpu_pipe_render_desk(struct gpu_pipe *gp, const struct camerad_geom *g,
			 uint8_t *out_nv12)
{
	if (!gp || !out_nv12)
		return -EINVAL;

	draw_desk_pass(gp, &gp->prog_desk_y, &gp->desk_y, gp->tex_src_y,
		       g, out_nv12);
	draw_desk_pass(gp, &gp->prog_desk_uv, &gp->desk_uv, gp->tex_src_uv,
		       g, out_nv12 + (size_t)DESK_OUT_WIDTH * DESK_OUT_HEIGHT);
	glBindFramebuffer(GL_FRAMEBUFFER, 0);
	return 0;
}

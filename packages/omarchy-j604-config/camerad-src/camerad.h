/* SPDX-License-Identifier: MIT */
#ifndef J604_CAMERAD_H
#define J604_CAMERAD_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#define CAMERAD_DEFAULT_CONF "/etc/j604-camerad.conf"
#define CAMERAD_DEFAULT_RENDER_NODE "/dev/dri/renderD128"

#define MAIN_OUT_WIDTH  1920u
#define MAIN_OUT_HEIGHT 1080u
#define DESK_OUT_WIDTH  1920u
#define DESK_OUT_HEIGHT 1440u
#define CAMERAD_FPS     30u

#define LOG_INFO(fmt, ...) \
	fprintf(stderr, "j604-camerad: " fmt "\n", ##__VA_ARGS__)
#define LOG_WARN(fmt, ...) \
	fprintf(stderr, "j604-camerad: warning: " fmt "\n", ##__VA_ARGS__)
#define LOG_ERR(fmt, ...) \
	fprintf(stderr, "j604-camerad: error: " fmt "\n", ##__VA_ARGS__)

struct isp_lens_calib {
	bool valid;
	uint32_t version;
	double fx_mm;
	double fy_mm;
	double pitch_mm;
	double ref_radius_mm;
	double fwd_poly[8];
	uint32_t active_w;
	uint32_t active_h;
	float cx_px;
	float cy_px;
};

struct camerad_config {
	char raw_dev[128];
	char main_dev[128];
	char desk_dev[128];
	char render_node[128];
	char lid_sensor_dev[128];
	char distortion_data[128];

	int auto_pitch;
	float pitch_deg;
	float pitch_offset_deg;
	float fov_deg;
	float k1;
	float k2;
	float desk_near;
	float desk_far;
	float desk_width;
	float desk_sharpen;
	float desk_lift;
	float desk_contrast;
	float desk_chroma;
	float main_fov_deg;
	float main_pitch_deg;
	float main_k1;
	float main_denoise;
	int main_mctf_hw;
	float main_gamma;
	float main_black_floor;
	int force_cpu;

	struct isp_lens_calib calib;
};

struct camerad_geom {
	uint32_t src_w;
	uint32_t src_h;

	/* Full-sensor lens intrinsics */
	float cx;
	float cy;
	float f_px;
	float k1;
	float k2;

	/* Camera lid pitch rotation (world -> camera) */
	float cos_a;
	float sin_a;

	/* Desk plane window in normalized camera-height units */
	float desk_near;
	float desk_far;
	float desk_width;
	float desk_sharpen;
	float desk_lift;
	float desk_contrast;
	float desk_chroma;

	/* Main camera rectilinear projection and legacy crop fallback */
	bool main_use_factory;
	float main_fx_mm;
	float main_fy_mm;
	float main_pitch_mm;
	float main_fwd_poly[8];
	float main_fov_deg;
	float main_f_rect;
	float main_cos_p;
	float main_sin_p;
	float main_cx;
	float main_cy;
	float main_f_px;
	float main_win_x0;
	float main_win_y0;
	float main_win_w;
	float main_win_h;
	float main_crop_x0;
	float main_crop_y0;
	float main_crop_w;
	float main_crop_h;
	float main_k1;
	float main_denoise;
	float main_gamma;
	float main_black_floor;
};

/* config.c */
void camerad_config_defaults(struct camerad_config *cfg);
int camerad_config_load(struct camerad_config *cfg, const char *path);
int camerad_parse_distortion_blob(struct isp_lens_calib *cal,
				  const uint8_t *raw, size_t len);
int camerad_load_lens_calib(struct isp_lens_calib *cal, const char *path_cfg);
float camerad_lid_angle_to_pitch(float lid_angle_deg, float pitch_offset_deg);
void camerad_compute_geom(const struct camerad_config *cfg,
			  uint32_t src_w, uint32_t src_h,
			  struct camerad_geom *g);
bool camerad_desk_map_uv_r(const struct camerad_geom *g, float u, float v,
			   float *src_u, float *src_v, float *r_norm_out);
bool camerad_desk_map_uv(const struct camerad_geom *g, float u, float v,
			 float *src_u, float *src_v);
bool camerad_main_map_uv(const struct camerad_geom *g, float u, float v,
			 float *src_u, float *src_v);

/* lid_sensor.c */
struct lid_sensor {
	char dev_path[256];
	char raw_path[300];
	double deg_per_raw;
	bool discovered;

	bool initialized;
	bool has_valid;
	float target_angle_deg;
	float smooth_pitch_deg;
	float pending_raw_deg;
	int pending_count;
	int64_t next_poll_ms;
};

int lid_sensor_init(struct lid_sensor *ls, const char *dev_cfg);
void lid_sensor_reset(struct lid_sensor *ls);
int lid_sensor_read_deg(const struct lid_sensor *ls, float *angle_deg_out);
float lid_sensor_start(struct lid_sensor *ls, const struct camerad_config *cfg);
float lid_sensor_step(struct lid_sensor *ls, const struct camerad_config *cfg);

/* v4l2_io.c */
struct loopback_out {
	int fd;
	char path[128];
	char label[64];
	uint32_t width;
	uint32_t height;
	uint32_t stride;
	uint32_t sizeimage;
	bool active;
};

struct isp_buf {
	void *start;
	size_t length;
};

enum isp_mode {
	ISP_MODE_CLOSED = 0,
	ISP_MODE_MAIN_1080P = 1,
	ISP_MODE_FULL_SENSOR = 2,
};

struct isp_cap {
	int fd;
	char path[128];
	enum isp_mode mode;
	uint32_t width;
	uint32_t height;
	uint32_t stride;
	uint32_t sizeimage;
	uint32_t n_bufs;
	struct isp_buf bufs[8];
};

int v4l2_discover_raw_isp(char *out, size_t out_len);
int v4l2_discover_loopback(const char *card_label, const char *fallback,
			   char *out, size_t out_len);

int loopback_open(struct loopback_out *out, const char *path,
		  const char *label, uint32_t width, uint32_t height,
		  uint32_t fps);
int loopback_poll_events(struct loopback_out *out);
int loopback_write_frame(struct loopback_out *out, const uint8_t *nv12,
			 size_t len);
void loopback_close(struct loopback_out *out);

int isp_start(struct isp_cap *cap, const char *path, enum isp_mode mode);
int isp_switch_mode(struct isp_cap *cap, enum isp_mode mode);
void isp_stop(struct isp_cap *cap);
int isp_dqbuf(struct isp_cap *cap, uint32_t *index_out, uint32_t *bytesused_out);
int isp_qbuf(struct isp_cap *cap, uint32_t index);

/* gpu_pipe.c */
struct gpu_pipe;

struct gpu_pipe *gpu_pipe_create(const char *render_node);
void gpu_pipe_destroy(struct gpu_pipe *gp);
void gpu_pipe_reset_history(struct gpu_pipe *gp);
int gpu_pipe_upload_nv12(struct gpu_pipe *gp, const uint8_t *nv12,
			 uint32_t src_w, uint32_t src_h, uint32_t stride);
int gpu_pipe_render_main(struct gpu_pipe *gp, const struct camerad_geom *g,
			 uint8_t *out_nv12);
int gpu_pipe_render_desk(struct gpu_pipe *gp, const struct camerad_geom *g,
			 uint8_t *out_nv12);

/* cpu_pipe.c */
struct cpu_pipe;

struct cpu_pipe *cpu_pipe_create(void);
void cpu_pipe_destroy(struct cpu_pipe *cp);
int cpu_pipe_render_main(struct cpu_pipe *cp, const struct camerad_geom *g,
			 const uint8_t *src_nv12, uint32_t src_stride,
			 uint8_t *out_nv12);
int cpu_pipe_render_desk(struct cpu_pipe *cp, const struct camerad_geom *g,
			 const uint8_t *src_nv12, uint32_t src_stride,
			 uint8_t *out_nv12);

/* ave_mctf.c */
struct ave_mctf;

struct ave_mctf *ave_mctf_create_with_strength(uint32_t width, uint32_t height,
					       int strength);
struct ave_mctf *ave_mctf_create(uint32_t width, uint32_t height);
int ave_mctf_strength_from_denoise(float main_denoise);
int ave_mctf_process(struct ave_mctf *m, uint8_t *nv12_inplace,
		     uint32_t stride, uint64_t pts_ns);
void ave_mctf_reset(struct ave_mctf *m);
void ave_mctf_destroy(struct ave_mctf *m);

#endif /* J604_CAMERAD_H */

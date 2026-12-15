/* SPDX-License-Identifier: MIT */
#define _GNU_SOURCE
#include "camerad.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static uint32_t xorshift32(uint32_t *state)
{
	uint32_t x = *state;

	x ^= x << 13;
	x ^= x >> 17;
	x ^= x << 5;
	*state = x;
	return x;
}

static double rand_gauss(uint32_t *rng, double sigma)
{
	double s = 0.0;

	for (int i = 0; i < 6; i++)
		s += (double)(xorshift32(rng) & 0xFFFFu) * (1.0 / 65536.0) - 0.5;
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

static double now_ms(void)
{
	struct timespec ts;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec * 1e-6;
}

static uint64_t now_ns(void)
{
	struct timespec ts;

	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (uint64_t)ts.tv_sec * 1000000000ULL + (uint64_t)ts.tv_nsec;
}

static int cmp_double(const void *a, const void *b)
{
	double da = *(const double *)a;
	double db = *(const double *)b;

	return (da > db) - (da < db);
}

/*
 * Fill 1920x1080 NV12 frame with flat grey (Y=120, UV=128) + Gaussian noise
 * and a moving 128x128 white square (Y=235) shifting +16 px/frame at y=600.
 */
static void fill_test_frame(uint8_t *buf, int frame_idx, uint32_t seed)
{
	const uint32_t w = MAIN_OUT_WIDTH;
	const uint32_t h = MAIN_OUT_HEIGHT;
	const uint32_t sq = 128u;
	const uint32_t sq_y = 600u;
	const uint32_t sq_x = ((uint32_t)frame_idx * 16u) % (w - sq);
	uint32_t rng = seed;
	uint8_t *uv = buf + (size_t)w * h;

	for (uint32_t y = 0; y < h; y++) {
		uint8_t *row = buf + (size_t)y * w;
		bool in_sq_y = (y >= sq_y && y < sq_y + sq);

		for (uint32_t x = 0; x < w; x++) {
			if (in_sq_y && x >= sq_x && x < sq_x + sq) {
				row[x] = 235u;
			} else {
				int n = (int)lround(rand_gauss(&rng, 8.0));
				row[x] = clamp_u8_i(120 + n, 16, 235);
			}
		}
	}
	for (size_t i = 0; i < (size_t)w * h / 2u; i++) {
		int n = (int)lround(rand_gauss(&rng, 4.0));
		uv[i] = clamp_u8_i(128 + n, 16, 240);
	}
}

static double static_region_dy(const uint8_t *a, const uint8_t *b)
{
	double sum = 0.0;
	size_t n = 0;

	for (uint32_t y = 64u; y < 320u; y++) {
		const uint8_t *ra = a + (size_t)y * MAIN_OUT_WIDTH;
		const uint8_t *rb = b + (size_t)y * MAIN_OUT_WIDTH;
		for (uint32_t x = 64u; x < 320u; x++) {
			sum += fabs((double)ra[x] - (double)rb[x]);
			n++;
		}
	}
	return sum / (double)n;
}

static double moving_square_mean(const uint8_t *buf, int frame_idx)
{
	const uint32_t w = MAIN_OUT_WIDTH;
	const uint32_t sq = 128u;
	const uint32_t sq_y = 600u;
	const uint32_t sq_x = ((uint32_t)frame_idx * 16u) % (w - sq);
	double sum = 0.0;
	size_t n = 0;

	for (uint32_t y = sq_y + 16u; y < sq_y + sq - 16u; y++) {
		const uint8_t *row = buf + (size_t)y * w;
		for (uint32_t x = sq_x + 16u; x < sq_x + sq - 16u; x++) {
			sum += (double)row[x];
			n++;
		}
	}
	return sum / (double)n;
}

int main(void)
{
	int fails = 0;

	/* 1. API contract checks (unsupported sizes and NULL safety) */
	if (ave_mctf_create(640, 480) != NULL) {
		fprintf(stderr, "FAIL: ave_mctf_create(640, 480) did not return NULL\n");
		fails++;
	}
	if (ave_mctf_create(1280, 720) != NULL) {
		fprintf(stderr, "FAIL: ave_mctf_create(1280, 720) did not return NULL\n");
		fails++;
	}
	if (ave_mctf_create(0, 0) != NULL) {
		fprintf(stderr, "FAIL: ave_mctf_create(0, 0) did not return NULL\n");
		fails++;
	}
	ave_mctf_reset(NULL);
	ave_mctf_destroy(NULL);
	if (ave_mctf_process(NULL, NULL, MAIN_OUT_WIDTH, 0) >= 0) {
		fprintf(stderr, "FAIL: ave_mctf_process(NULL, ...) did not fail\n");
		fails++;
	}
	if (ave_mctf_strength_from_denoise(0.0f) != 0 ||
	    ave_mctf_strength_from_denoise(-0.5f) != 0 ||
	    ave_mctf_strength_from_denoise(0.65f) != 18 ||
	    ave_mctf_strength_from_denoise(0.85f) != 24 ||
	    ave_mctf_strength_from_denoise(1.0f) != 24 ||
	    ave_mctf_create_with_strength(MAIN_OUT_WIDTH, MAIN_OUT_HEIGHT, 0) != NULL) {
		fprintf(stderr, "FAIL: ave_mctf_strength_from_denoise mapping unexpected (0.65->%d)\n",
			ave_mctf_strength_from_denoise(0.65f));
		fails++;
	}
	printf("API contract checks (640x480=NULL, 1280x720=NULL, strength map 0.65->18, NULL-safety): %s\n",
	       fails == 0 ? "PASS" : "FAIL");
	if (fails != 0)
		return 1;

	/* 2. Probe live hardware Apple AVE MCTF + lossless AL8V scaler */
	struct ave_mctf *m = ave_mctf_create(MAIN_OUT_WIDTH, MAIN_OUT_HEIGHT);
	if (!m) {
		printf("Hardware Apple AVE MCTF unavailable (skipping live stream test)\n");
		printf("AVE MCTF TEST PASSED (offline API checks)\n");
		return 0;
	}

	const size_t frame_sz = (size_t)MAIN_OUT_WIDTH * MAIN_OUT_HEIGHT * 3u / 2u;
	uint8_t *cur_in = malloc(frame_sz);
	uint8_t *prev_in = malloc(frame_sz);
	uint8_t *cur_out = malloc(frame_sz);
	uint8_t *prev_out = malloc(frame_sz);
	if (!cur_in || !prev_in || !cur_out || !prev_out) {
		fprintf(stderr, "OOM\n");
		ave_mctf_destroy(m);
		return 1;
	}

	/* 3. Session 1: 30 noisy 1080p frames + moving square */
	const int n_frames = 30;
	const int warmup = 6;
	double lats[30];
	double in_dy_sum = 0.0, out_dy_sum = 0.0;
	double min_sq_mean = 255.0;
	int dy_count = 0;
	int proc_errs = 0;

	for (int f = 0; f < n_frames; f++) {
		fill_test_frame(cur_in, f, 0x5A170001u + (uint32_t)f * 131071u);
		memcpy(cur_out, cur_in, frame_sz);

		double t0 = now_ms();
		int rc = ave_mctf_process(m, cur_out, MAIN_OUT_WIDTH, now_ns());
		lats[f] = now_ms() - t0;

		if (rc < 0) {
			fprintf(stderr, "FAIL: session 1 frame %d failed (rc=%d)\n", f, rc);
			proc_errs++;
			break;
		}
		if (f >= warmup) {
			in_dy_sum += static_region_dy(cur_in, prev_in);
			out_dy_sum += static_region_dy(cur_out, prev_out);
			dy_count++;
			double sq_m = moving_square_mean(cur_out, f);
			if (sq_m < min_sq_mean)
				min_sq_mean = sq_m;
		}
		memcpy(prev_in, cur_in, frame_sz);
		memcpy(prev_out, cur_out, frame_sz);
	}

	double in_dy = dy_count ? (in_dy_sum / (double)dy_count) : 0.0;
	double out_dy = dy_count ? (out_dy_sum / (double)dy_count) : 0.0;
	double dy_ratio = (out_dy > 1e-6) ? (in_dy / out_dy) : 0.0;
	qsort(lats, (size_t)n_frames, sizeof(lats[0]), cmp_double);
	double med_lat = lats[n_frames / 2];
	double max_lat = lats[n_frames - 1];

	printf("Session 1 (%d frames): dY %.3f->%.3f (%.2fx >= 2.0), moving_sq_min=%.1f (> 195), latency median=%.2f ms (< 20.0) max=%.2f ms, errs=%d\n",
	       n_frames, in_dy, out_dy, dy_ratio, min_sq_mean, med_lat, max_lat, proc_errs);
	if (proc_errs != 0 || dy_ratio < 2.0 || min_sq_mean <= 195.0 || med_lat >= 20.0)
		fails++;

	/* 4. Hardware reset (STREAMOFF -> auto-STREAMON) + 10 frames */
	ave_mctf_reset(m);
	int reset_errs = 0;
	double reset_lat_sum = 0.0;
	for (int f = 0; f < 10; f++) {
		fill_test_frame(cur_out, f, 0xBEEF0001u + (uint32_t)f * 9973u);
		double t0 = now_ms();
		int rc = ave_mctf_process(m, cur_out, MAIN_OUT_WIDTH, now_ns());
		reset_lat_sum += now_ms() - t0;
		if (rc < 0) {
			fprintf(stderr, "FAIL: post-reset frame %d failed (rc=%d)\n", f, rc);
			reset_errs++;
			break;
		}
	}
	printf("Post-reset (10 frames): avg_latency=%.2f ms, errs=%d\n",
	       reset_lat_sum / 10.0, reset_errs);
	if (reset_errs != 0)
		fails++;

	/* 5. Destroy & Session 2 reopen check at default main_denoise=0.65 -> strength 18 */
	ave_mctf_destroy(m);
	m = ave_mctf_create_with_strength(MAIN_OUT_WIDTH, MAIN_OUT_HEIGHT,
					  ave_mctf_strength_from_denoise(0.65f));
	if (!m) {
		fprintf(stderr, "FAIL: session 2 ave_mctf_create_with_strength(18) returned NULL\n");
		fails++;
	} else {
		int s2_errs = 0;
		double s2_lat_sum = 0.0;
		for (int f = 0; f < 10; f++) {
			fill_test_frame(cur_out, f, 0xCAFE0001u + (uint32_t)f * 7919u);
			double t0 = now_ms();
			int rc = ave_mctf_process(m, cur_out, MAIN_OUT_WIDTH, now_ns());
			s2_lat_sum += now_ms() - t0;
			if (rc < 0) {
				fprintf(stderr, "FAIL: session 2 frame %d failed (rc=%d)\n", f, rc);
				s2_errs++;
				break;
			}
		}
		printf("Session 2 reopen (10 frames): avg_latency=%.2f ms, errs=%d\n",
		       s2_lat_sum / 10.0, s2_errs);
		if (s2_errs != 0 || (s2_lat_sum / 10.0) >= 20.0)
			fails++;
		ave_mctf_destroy(m);
	}

	free(cur_in);
	free(prev_in);
	free(cur_out);
	free(prev_out);

	if (fails != 0) {
		fprintf(stderr, "AVE MCTF TEST FAILED (%d checks failed)\n", fails);
		return 1;
	}
	printf("AVE MCTF TEST PASSED (live hardware verified)\n");
	return 0;
}

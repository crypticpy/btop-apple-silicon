/* Copyright 2025 (this fork)
   Licensed under the Apache License, Version 2.0 (the "License");
   you may not use this file except in compliance with the License.
   You may obtain a copy of the License at

       http://www.apache.org/licenses/LICENSE-2.0

   Unless required by applicable law or agreed to in writing, software
   distributed under the License is distributed on an "AS IS" BASIS,
   WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
   See the License for the specific language governing permissions and
   limitations under the License.
*/

//? Loudness / VU / correlation DSP for the vu (audio meter) box.
//? Pure math, no CoreAudio includes - unit-tested in tests/audio_dsp.cpp.
//? K-weighting per ITU-R BS.1770-4 (coefficient recompute follows libebur128).

#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace AudioDsp {

	//? One biquad section, direct form II transposed
	struct Biquad {
		double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
		double z1 = 0, z2 = 0;
		inline float process(float x) {
			const double y = b0 * x + z1;
			z1 = b1 * x - a1 * y + z2;
			z2 = b2 * x - a2 * y;
			return (float)y;
		}
		void reset() { z1 = z2 = 0; }
	};

	//? K-weighting stage 1: high-shelf (~+4 dB above 1.5 kHz), recomputed for the device rate
	inline Biquad k_shelf(double fs) {
		const double db = 3.999843853973347;
		const double f0 = 1681.974450955533;
		const double Q = 0.7071752369554196;
		const double K = std::tan(M_PI * f0 / fs);
		const double Vh = std::pow(10.0, db / 20.0);
		const double Vb = std::pow(Vh, 0.4996667741545416);
		const double a0 = 1.0 + K / Q + K * K;
		Biquad b;
		b.b0 = (Vh + Vb * K / Q + K * K) / a0;
		b.b1 = 2.0 * (K * K - Vh) / a0;
		b.b2 = (Vh - Vb * K / Q + K * K) / a0;
		b.a1 = 2.0 * (K * K - 1.0) / a0;
		b.a2 = (1.0 - K / Q + K * K) / a0;
		return b;
	}

	//? K-weighting stage 2: high-pass rumble cut (~38 Hz); unity gain in the audio band
	inline Biquad k_highpass(double fs) {
		const double f0 = 38.13547087602444;
		const double Q = 0.5003270373238773;
		const double K = std::tan(M_PI * f0 / fs);
		const double a0 = 1.0 + K / Q + K * K;
		Biquad b;
		b.b0 = 1.0; b.b1 = -2.0; b.b2 = 1.0;
		b.a1 = 2.0 * (K * K - 1.0) / a0;
		b.a2 = (1.0 - K / Q + K * K) / a0;
		return b;
	}

	inline double to_db(double lin) { return lin > 1e-9 ? 20.0 * std::log10(lin) : -99.0; }

	//? Block-wise stereo meter engine. process() is RT-safe (no allocation, no locks);
	//? results update at 100 ms block boundaries and are read via the getters.
	struct StereoMeter {
		double fs = 48000;
		Biquad shelf_l, shelf_r, hp_l, hp_r;
		int block_len = 4800, block_pos = 0;
		double blk_zl = 0, blk_zr = 0;             // k-weighted energy accumulators
		double blk_ll = 0, blk_rr = 0, blk_lr = 0; // raw correlation accumulators
		float blk_peak_l = 0, blk_peak_r = 0;
		static constexpr int NBLK = 30;            // 3 s of 100 ms blocks (short-term window)
		std::array<double, NBLK> hist_z{}, hist_ll{}, hist_rr{}, hist_lr{};
		int hist_head = 0, hist_count = 0;
		double vu_l = 0, vu_r = 0, vu_alpha = 0;   // 300 ms rectified-average ballistics
		//? published at block boundaries
		double out_lufs_m = -70, out_lufs_s = -70, out_corr = 0;
		float out_peak_l = 0, out_peak_r = 0;
		uint64_t clip_count = 0;
		bool in_clip = false;
		uint64_t blocks_done = 0;

		void init(double sample_rate) {
			fs = sample_rate > 1000 ? sample_rate : 48000;
			shelf_l = k_shelf(fs); shelf_r = k_shelf(fs);
			hp_l = k_highpass(fs); hp_r = k_highpass(fs);
			block_len = std::max(1, (int)std::lround(fs / 10.0));
			block_pos = 0;
			blk_zl = blk_zr = blk_ll = blk_rr = blk_lr = 0;
			blk_peak_l = blk_peak_r = 0;
			hist_z.fill(0); hist_ll.fill(0); hist_rr.fill(0); hist_lr.fill(0);
			hist_head = hist_count = 0;
			vu_l = vu_r = 0;
			vu_alpha = 1.0 - std::exp(-1.0 / (0.300 * fs));
			out_lufs_m = out_lufs_s = -70; out_corr = 0;
			out_peak_l = out_peak_r = 0;
			clip_count = 0; in_clip = false; blocks_done = 0;
		}

		//? interleaved samples, ch >= 1 (mono duplicates into both sides)
		void process(const float* data, int frames, int ch) {
			if (data == nullptr or frames <= 0 or ch < 1) return;
			for (int i = 0; i < frames; i++) {
				const float l = data[i * ch], r = ch > 1 ? data[i * ch + 1] : l;
				const float al = std::fabs(l), ar = std::fabs(r);
				const bool clipped = al >= 0.999f or ar >= 0.999f;
				if (clipped and not in_clip) { clip_count++; in_clip = true; }
				else if (not clipped) in_clip = false;
				if (al > blk_peak_l) blk_peak_l = al;
				if (ar > blk_peak_r) blk_peak_r = ar;
				vu_l += (al - vu_l) * vu_alpha;
				vu_r += (ar - vu_r) * vu_alpha;
				blk_ll += (double)l * l; blk_rr += (double)r * r; blk_lr += (double)l * r;
				const float kl = hp_l.process(shelf_l.process(l));
				const float kr = hp_r.process(shelf_r.process(r));
				blk_zl += (double)kl * kl; blk_zr += (double)kr * kr;
				if (++block_pos >= block_len) finish_block();
			}
		}

		void finish_block() {
			hist_z[hist_head] = (blk_zl + blk_zr) / block_len;
			hist_ll[hist_head] = blk_ll; hist_rr[hist_head] = blk_rr; hist_lr[hist_head] = blk_lr;
			hist_head = (hist_head + 1) % NBLK;
			if (hist_count < NBLK) hist_count++;
			blocks_done++;
			out_lufs_m = lufs_over(4);   // 400 ms momentary
			out_lufs_s = lufs_over(NBLK);
			//? correlation over the last 300 ms (uncentered Pearson, the phase-meter standard)
			double sll = 0, srr = 0, slr = 0;
			for (int k = 1; k <= std::min(3, hist_count); k++) {
				const int idx = (hist_head - k + NBLK) % NBLK;
				sll += hist_ll[idx]; srr += hist_rr[idx]; slr += hist_lr[idx];
			}
			const double denom = std::sqrt(sll * srr);
			out_corr = denom > 1e-12 ? std::clamp(slr / denom, -1.0, 1.0) : 0.0;
			out_peak_l = blk_peak_l; out_peak_r = blk_peak_r;
			block_pos = 0;
			blk_zl = blk_zr = blk_ll = blk_rr = blk_lr = 0;
			blk_peak_l = blk_peak_r = 0;
		}

		//? mean K-weighted energy of the last n blocks -> LUFS (BS.1770 eq. 2)
		double lufs_over(int n) const {
			const int m = std::min(n, hist_count);
			if (m == 0) return -70.0;
			double z = 0;
			for (int k = 1; k <= m; k++) z += hist_z[(hist_head - k + NBLK) % NBLK];
			z /= m;
			return z > 1e-10 ? -0.691 + 10.0 * std::log10(z) : -70.0;
		}

		//? VU level in dBFS: rectified average scaled to read RMS for a steady sine (pi/2sqrt2)
		double vu_db_l() const { return to_db(vu_l * 1.11072); }
		double vu_db_r() const { return to_db(vu_r * 1.11072); }
	};
}

// SPDX-License-Identifier: Apache-2.0

#include "gtest/gtest.h"

#include <cmath>
#include <vector>

#include "osx/audio_dsp.hpp"

using AudioDsp::StereoMeter;

namespace {
	//? interleaved stereo sine generator; amp_r = 0 leaves the right channel silent
	std::vector<float> sine(double fs, double freq, double secs, double amp_l, double amp_r) {
		const int n = (int)(fs * secs);
		std::vector<float> v((size_t)n * 2);
		for (int i = 0; i < n; i++) {
			const double s = std::sin(2.0 * M_PI * freq * i / fs);
			v[(size_t)i * 2] = (float)(amp_l * s);
			v[(size_t)i * 2 + 1] = (float)(amp_r * s);
		}
		return v;
	}
}

//? ITU-R BS.1770-4 anchor: a 0 dBFS 997 Hz sine in one channel reads -3.01 LKFS
TEST(AudioDsp, Lufs997SineAnchor) {
	StereoMeter m;
	m.init(48000);
	auto buf = sine(48000, 997, 2.0, 1.0, 0.0);
	m.process(buf.data(), (int)buf.size() / 2, 2);
	EXPECT_NEAR(m.out_lufs_m, -3.01, 0.15);
	EXPECT_NEAR(m.out_lufs_s, -3.01, 0.15);
}

//? Same anchor must hold when coefficients are recomputed for 44.1 kHz
TEST(AudioDsp, LufsAnchorAt44k) {
	StereoMeter m;
	m.init(44100);
	auto buf = sine(44100, 997, 2.0, 1.0, 0.0);
	m.process(buf.data(), (int)buf.size() / 2, 2);
	EXPECT_NEAR(m.out_lufs_m, -3.01, 0.15);
}

//? Dual-mono -6 dBFS sine: channel energies sum -> -6.0 LUFS
TEST(AudioDsp, LufsDualMono) {
	StereoMeter m;
	m.init(48000);
	auto buf = sine(48000, 997, 2.0, 0.5, 0.5);
	m.process(buf.data(), (int)buf.size() / 2, 2);
	EXPECT_NEAR(m.out_lufs_m, -6.02, 0.15);
}

TEST(AudioDsp, CorrelationIdentical) {
	StereoMeter m;
	m.init(48000);
	auto buf = sine(48000, 440, 1.0, 0.5, 0.5);
	m.process(buf.data(), (int)buf.size() / 2, 2);
	EXPECT_NEAR(m.out_corr, 1.0, 0.001);
}

TEST(AudioDsp, CorrelationInverted) {
	StereoMeter m;
	m.init(48000);
	auto buf = sine(48000, 440, 1.0, 0.5, -0.5);
	m.process(buf.data(), (int)buf.size() / 2, 2);
	EXPECT_NEAR(m.out_corr, -1.0, 0.001);
}

TEST(AudioDsp, CorrelationSilentSideIsZero) {
	StereoMeter m;
	m.init(48000);
	auto buf = sine(48000, 440, 1.0, 0.5, 0.0);
	m.process(buf.data(), (int)buf.size() / 2, 2);
	EXPECT_NEAR(m.out_corr, 0.0, 0.001);
}

//? Steady 0 dBFS sine settles the VU needle at its RMS: -3.01 dBFS
TEST(AudioDsp, VuSettlesAtSineRms) {
	StereoMeter m;
	m.init(48000);
	auto buf = sine(48000, 440, 2.0, 1.0, 1.0);
	m.process(buf.data(), (int)buf.size() / 2, 2);
	EXPECT_NEAR(m.vu_db_l(), -3.01, 0.25);
	EXPECT_NEAR(m.vu_db_r(), -3.01, 0.25);
}

//? 300 ms RC ballistics: one time constant into a step, the needle sits ~4 dB shy
TEST(AudioDsp, VuBallisticsLag) {
	StereoMeter m;
	m.init(48000);
	auto buf = sine(48000, 440, 0.3, 1.0, 1.0);
	m.process(buf.data(), (int)buf.size() / 2, 2);
	EXPECT_NEAR(m.vu_db_l(), -3.01 + 20.0 * std::log10(1.0 - std::exp(-1.0)), 0.6);
}

//? Two separated full-scale bursts latch exactly two clip events
TEST(AudioDsp, ClipEventsCounted) {
	StereoMeter m;
	m.init(48000);
	std::vector<float> quiet(48000 * 2, 0.1f);
	std::vector<float> hot(4800 * 2, 1.0f);
	m.process(hot.data(), 4800, 2);
	m.process(quiet.data(), 48000, 2);
	m.process(hot.data(), 4800, 2);
	m.process(quiet.data(), 48000, 2);
	EXPECT_EQ(m.clip_count, 2u);
	EXPECT_NEAR(m.out_peak_l, 0.1f, 0.001f);
}

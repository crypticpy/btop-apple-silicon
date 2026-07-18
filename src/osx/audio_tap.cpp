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

//? System-audio capture for the vu box: CATapDescription (via the objc runtime - the
//? Makefile builds C++ only, same trick as apple_silicon_gpu.cpp's thermalState reader)
//? -> AudioHardwareCreateProcessTap -> tap-only private aggregate device -> IOProc.
//? Tap-only is deliberate: including the output device as a sub-device would expose its
//? hardware *input* streams (microphones, line inputs) in the IO callback - the probe
//? showed a 20-channel interface doing exactly that. The tap's stereo mixdown is the
//? only stream we ever touch. DSP runs block-wise in the IO callback (RT-safe, see
//? audio_dsp.hpp); results publish through atomics that collect() snapshots.

#include <CoreAudio/CoreAudio.h>
#include <CoreFoundation/CoreFoundation.h>
#include <objc/message.h>
#include <objc/runtime.h>

#include <atomic>
#include <chrono>
#include <cmath>
#include <string>

#include "../btop_shared.hpp"
#include "audio_dsp.hpp"

//? AudioHardwareTapping.h is ObjC-flavored; declare the C entry points directly (macOS 14.4+,
//? resolved from CoreAudio at link time - this fork targets current macOS only).
extern "C" {
	OSStatus AudioHardwareCreateProcessTap(void* inDescription, AudioObjectID* outTapID);
	OSStatus AudioHardwareDestroyProcessTap(AudioObjectID inTapID);
}

#ifndef kAudioTapPropertyUID
	#define kAudioTapPropertyUID 'tuid'
#endif

namespace Vu {

	namespace {
		using std::atomic;
		using std::string;

		constexpr size_t GONIO_RING = 2048;
		constexpr int GONIO_DECIM = 4;       // keep every 4th sample pair (~170 ms at 48k)
		constexpr size_t LUFS_HIST_MAX = 512;

		//? --- io-thread state (owned exclusively by the callback after start) ---
		AudioDsp::StereoMeter meter;
		int gonio_skip = 0;

		//? --- published results (io thread writes, collect() reads) ---
		atomic<double> pub_vu_l{-60}, pub_vu_r{-60}, pub_peak_l{-99}, pub_peak_r{-99};
		atomic<double> pub_lufs_m{-70}, pub_lufs_s{-70}, pub_corr{0};
		atomic<long long> pub_clips{0};
		atomic<uint64_t> pub_frames{0};
		atomic<int> pub_cb_frames{0};        // frames per IO callback actually observed
		float gonio_ring[GONIO_RING][2] = {};   // torn reads acceptable (scatter cloud)
		atomic<uint32_t> gonio_head{0};

		//? --- chain objects (main/Runner thread only) ---
		bool running = false;
		AudioObjectID tap_id = 0, agg_id = 0;
		AudioDeviceIOProcID proc_id = nullptr;
		AudioObjectID chain_device = 0;        // default output device the chain was built for
		double chain_rate = 0;
		uint64_t last_frames_seen = 0;
		int64_t last_progress_ms = 0, last_attempt_ms = 0;
		constexpr int64_t RETRY_MS = 5000, STALL_MS = 3000;

		vu_info current{};

		int64_t now_ms() {
			using namespace std::chrono;
			return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
		}

		OSStatus io_proc(AudioObjectID, const AudioTimeStamp*, const AudioBufferList* in,
				const AudioTimeStamp*, AudioBufferList*, const AudioTimeStamp*, void*) {
			if (in == nullptr or in->mNumberBuffers == 0) return noErr;
			const AudioBuffer& b = in->mBuffers[0];
			const uint32_t ch = b.mNumberChannels;
			if (ch < 1 or b.mData == nullptr) return noErr;
			const float* d = static_cast<const float*>(b.mData);
			const int frames = (int)(b.mDataByteSize / sizeof(float) / ch);
			meter.process(d, frames, (int)ch);
			for (int i = gonio_skip; i < frames; i += GONIO_DECIM) {
				const uint32_t idx = gonio_head.load(std::memory_order_relaxed) % GONIO_RING;
				gonio_ring[idx][0] = d[i * ch];
				gonio_ring[idx][1] = ch > 1 ? d[i * ch + 1] : d[i * ch];
				gonio_head.store(gonio_head.load(std::memory_order_relaxed) + 1, std::memory_order_relaxed);
			}
			gonio_skip = (gonio_skip + GONIO_DECIM - frames % GONIO_DECIM) % GONIO_DECIM;
			pub_vu_l.store(meter.vu_db_l(), std::memory_order_relaxed);
			pub_vu_r.store(meter.vu_db_r(), std::memory_order_relaxed);
			pub_peak_l.store(AudioDsp::to_db(meter.out_peak_l), std::memory_order_relaxed);
			pub_peak_r.store(AudioDsp::to_db(meter.out_peak_r), std::memory_order_relaxed);
			pub_lufs_m.store(meter.out_lufs_m, std::memory_order_relaxed);
			pub_lufs_s.store(meter.out_lufs_s, std::memory_order_relaxed);
			pub_corr.store(meter.out_corr, std::memory_order_relaxed);
			pub_clips.store((long long)meter.clip_count, std::memory_order_relaxed);
			pub_frames.fetch_add((uint64_t)frames, std::memory_order_relaxed);
			pub_cb_frames.store(frames, std::memory_order_relaxed);
			return noErr;
		}

		AudioObjectID default_output_device() {
			AudioObjectPropertyAddress a{kAudioHardwarePropertyDefaultOutputDevice,
				kAudioObjectPropertyScopeGlobal, kAudioObjectPropertyElementMain};
			AudioObjectID dev = 0; UInt32 sz = sizeof(dev);
			AudioObjectGetPropertyData(kAudioObjectSystemObject, &a, 0, nullptr, &sz, &dev);
			return dev;
		}

		string cfstring_prop(AudioObjectID obj, AudioObjectPropertySelector sel) {
			AudioObjectPropertyAddress a{sel, kAudioObjectPropertyScopeGlobal, kAudioObjectPropertyElementMain};
			CFStringRef s = nullptr; UInt32 sz = sizeof(s);
			if (AudioObjectGetPropertyData(obj, &a, 0, nullptr, &sz, &s) != noErr or s == nullptr)
				return "";
			char buf[256] = "";
			CFStringGetCString(s, buf, sizeof(buf), kCFStringEncodingUTF8);
			CFRelease(s);
			return string{buf};
		}

		double device_rate(AudioObjectID dev) {
			AudioObjectPropertyAddress a{kAudioDevicePropertyNominalSampleRate,
				kAudioObjectPropertyScopeGlobal, kAudioObjectPropertyElementMain};
			Float64 rate = 0; UInt32 sz = sizeof(rate);
			AudioObjectGetPropertyData(dev, &a, 0, nullptr, &sz, &rate);
			return rate;
		}

		int device_buffer_frames(AudioObjectID dev) {
			AudioObjectPropertyAddress a{kAudioDevicePropertyBufferFrameSize,
				kAudioObjectPropertyScopeOutput, kAudioObjectPropertyElementMain};
			UInt32 frames = 0, sz = sizeof(frames);
			AudioObjectGetPropertyData(dev, &a, 0, nullptr, &sz, &frames);
			return (int)frames;
		}

		void destroy_chain() {
			if (proc_id != nullptr and agg_id != 0) {
				AudioDeviceStop(agg_id, proc_id);
				AudioDeviceDestroyIOProcID(agg_id, proc_id);
			}
			proc_id = nullptr;
			if (agg_id != 0) { AudioHardwareDestroyAggregateDevice(agg_id); agg_id = 0; }
			if (tap_id != 0) { AudioHardwareDestroyProcessTap(tap_id); tap_id = 0; }
			running = false;
		}

		//? Build tap -> aggregate -> ioproc; returns false (with current.status_msg set) on any refusal
		bool build_chain(AudioObjectID dev, double rate) {
			using id_msg = id (*)(id, SEL);
			using id_msg_id = id (*)(id, SEL, id);
			using void_msg_bool = void (*)(id, SEL, signed char);

			Class ctd = objc_getClass("CATapDescription");
			if (ctd == nullptr) { current.status_msg = "Audio taps unavailable (needs macOS 14.4+)"; return false; }
			id empty = ((id_msg)objc_msgSend)((id)objc_getClass("NSArray"), sel_registerName("array"));
			id desc = ((id_msg)objc_msgSend)((id)ctd, sel_registerName("alloc"));
			desc = ((id_msg_id)objc_msgSend)(desc, sel_registerName("initStereoGlobalTapButExcludeProcesses:"), empty);
			if (desc == nullptr) { current.status_msg = "Audio tap description failed"; return false; }
			((void_msg_bool)objc_msgSend)(desc, sel_registerName("setPrivate:"), 1);

			OSStatus st = AudioHardwareCreateProcessTap(desc, &tap_id);
			((id_msg)objc_msgSend)(desc, sel_registerName("release"));
			if (st != noErr or tap_id == 0) {
				tap_id = 0;
				current.status_msg = "System-audio capture refused — grant this terminal System Audio Recording permission (Privacy & Security)";
				return false;
			}

			AudioObjectPropertyAddress ua{kAudioTapPropertyUID, kAudioObjectPropertyScopeGlobal, kAudioObjectPropertyElementMain};
			CFStringRef tap_uid = nullptr; UInt32 sz = sizeof(tap_uid);
			if (AudioObjectGetPropertyData(tap_id, &ua, 0, nullptr, &sz, &tap_uid) != noErr or tap_uid == nullptr) {
				current.status_msg = "Audio tap has no UID";
				destroy_chain();
				return false;
			}

			CFMutableDictionaryRef agg = CFDictionaryCreateMutable(nullptr, 0,
				&kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
			int one = 1;
			CFNumberRef cf_one = CFNumberCreate(nullptr, kCFNumberIntType, &one);
			CFDictionarySetValue(agg, CFSTR(kAudioAggregateDeviceNameKey), CFSTR("btop-vu-tap"));
			CFDictionarySetValue(agg, CFSTR(kAudioAggregateDeviceUIDKey), CFSTR("net.btop.vu.tap-aggregate"));
			CFDictionarySetValue(agg, CFSTR(kAudioAggregateDeviceIsPrivateKey), cf_one);
			CFDictionarySetValue(agg, CFSTR(kAudioAggregateDeviceTapAutoStartKey), cf_one);
			{
				CFMutableDictionaryRef tapd = CFDictionaryCreateMutable(nullptr, 0,
					&kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
				CFDictionarySetValue(tapd, CFSTR(kAudioSubTapUIDKey), tap_uid);
				CFDictionarySetValue(tapd, CFSTR(kAudioSubTapDriftCompensationKey), cf_one);
				const void* taps[1] = {tapd};
				CFArrayRef tap_list = CFArrayCreate(nullptr, taps, 1, &kCFTypeArrayCallBacks);
				CFDictionarySetValue(agg, CFSTR(kAudioAggregateDeviceTapListKey), tap_list);
				CFRelease(tap_list); CFRelease(tapd);
			}
			st = AudioHardwareCreateAggregateDevice(agg, &agg_id);
			CFRelease(agg); CFRelease(cf_one); CFRelease(tap_uid);
			if (st != noErr or agg_id == 0) {
				agg_id = 0;
				current.status_msg = "Audio aggregate device failed (" + std::to_string((int)st) + ")";
				destroy_chain();
				return false;
			}

			meter.init(rate);
			gonio_skip = 0;
			gonio_head.store(0);
			pub_frames.store(0);
			pub_clips.store(0);

			st = AudioDeviceCreateIOProcID(agg_id, io_proc, nullptr, &proc_id);
			if (st == noErr) st = AudioDeviceStart(agg_id, proc_id);
			if (st != noErr) {
				current.status_msg = "Audio IO start failed (" + std::to_string((int)st) + ")";
				destroy_chain();
				return false;
			}

			chain_device = dev;
			chain_rate = rate;
			last_frames_seen = 0;
			last_progress_ms = now_ms();
			running = true;
			current.status_msg.clear();
			return true;
		}

		//? Keep the chain matched to the current default output; rebuild on device/rate
		//? changes and on stalls (device unplugged, sleep/wake), retry refusals every 5s
		void ensure_chain() {
			const AudioObjectID dev = default_output_device();
			const double rate = device_rate(dev);
			const int64_t now = now_ms();

			if (running) {
				const uint64_t f = pub_frames.load(std::memory_order_relaxed);
				if (f != last_frames_seen) { last_frames_seen = f; last_progress_ms = now; }
				const bool stalled = now - last_progress_ms > STALL_MS;
				if (dev == chain_device and rate == chain_rate and not stalled) return;
				destroy_chain();
			}
			if (now - last_attempt_ms < RETRY_MS and not current.status_msg.empty()) return;
			last_attempt_ms = now;
			build_chain(dev, rate);
		}
	}

	auto collect(bool no_update) -> vu_info& {
		if (no_update) return current;

		ensure_chain();

		const AudioObjectID dev = chain_device != 0 ? chain_device : default_output_device();
		current.device_name = cfstring_prop(dev, kAudioObjectPropertyName);
		//? drop a trailing "(serial)" suffix (e.g. "Fireface UCX II (24217075)") - header space is tight
		if (const auto par = current.device_name.rfind(" ("); par != string::npos and current.device_name.back() == ')')
			current.device_name.resize(par);
		current.sample_rate = device_rate(dev);
		//? report the tap's observed callback size, not the device buffer property -
		//? the latter is our process's CoreAudio default, not the interface's panel setting
		const int cb = pub_cb_frames.load(std::memory_order_relaxed);
		current.buffer_frames = cb > 0 ? cb : device_buffer_frames(dev);
		current.available = running and pub_frames.load(std::memory_order_relaxed) > 0;

		current.vu_l_db = pub_vu_l.load(std::memory_order_relaxed);
		current.vu_r_db = pub_vu_r.load(std::memory_order_relaxed);
		current.peak_l_db = pub_peak_l.load(std::memory_order_relaxed);
		current.peak_r_db = pub_peak_r.load(std::memory_order_relaxed);
		current.lufs_m = pub_lufs_m.load(std::memory_order_relaxed);
		current.lufs_s = pub_lufs_s.load(std::memory_order_relaxed);
		current.corr = pub_corr.load(std::memory_order_relaxed);
		current.clip_count = pub_clips.load(std::memory_order_relaxed);

		//? short-term LUFS trend, mapped 0-100 over [-60..0] LUFS for Draw::Graph
		const long long pct = (long long)std::lround(std::clamp((current.lufs_s + 60.0) / 60.0 * 100.0, 0.0, 100.0));
		current.lufs_hist.push_back(current.available ? pct : 0);
		while (current.lufs_hist.size() > LUFS_HIST_MAX) current.lufs_hist.pop_front();

		//? goniometer snapshot: newest GONIO_RING pairs (torn reads harmless)
		current.gonio.clear();
		if (current.available) {
			current.gonio.reserve(GONIO_RING);
			for (size_t i = 0; i < GONIO_RING; i++)
				current.gonio.emplace_back(gonio_ring[i][0], gonio_ring[i][1]);
		}
		return current;
	}

	void teardown() {
		if (running or tap_id != 0 or agg_id != 0) {
			destroy_chain();
			current.available = false;
		}
	}
}

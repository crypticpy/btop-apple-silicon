/* Copyright 2021 Aristocratos (jakob@qvantnet.com)
   Copyright 2025 btop contributors

   Licensed under the Apache License, Version 2.0 (the "License");
   you may not use this file except in compliance with the License.
   You may obtain a copy of the License at

	   http://www.apache.org/licenses/LICENSE-2.0

   Unless required by applicable law or agreed to in writing, software
   distributed under the License is distributed on an "AS IS" BASIS,
   WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
   See the License for the specific language governing permissions and
   limitations under the License.

indent = tab
tab-size = 4
*/

#pragma once

#include <Availability.h>

// Only available on macOS 10.15.4+ (where Apple Silicon support exists)
#if __MAC_OS_X_VERSION_MIN_REQUIRED > 101504

#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOKitLib.h>
#include <cstdint>
#include <string>
#include <vector>

namespace Gpu {

	//? IOReport function pointer types
	using IOReportSubscriptionRef = CFTypeRef;

	//? IOReport function declarations (loaded dynamically from libIOReport.dylib)
	extern CFDictionaryRef (*IOReportCopyChannelsInGroup)(CFStringRef, CFStringRef, uint64_t, uint64_t, uint64_t);
	extern void (*IOReportMergeChannels)(CFDictionaryRef, CFDictionaryRef, CFTypeRef);
	extern IOReportSubscriptionRef (*IOReportCreateSubscription)(void*, CFMutableDictionaryRef, CFMutableDictionaryRef*, uint64_t, CFTypeRef);
	extern CFDictionaryRef (*IOReportCreateSamples)(IOReportSubscriptionRef, CFMutableDictionaryRef, CFTypeRef);
	extern CFDictionaryRef (*IOReportCreateSamplesDelta)(CFDictionaryRef, CFDictionaryRef, CFTypeRef);
	extern CFStringRef (*IOReportChannelGetGroup)(CFDictionaryRef);
	extern CFStringRef (*IOReportChannelGetSubGroup)(CFDictionaryRef);
	extern CFStringRef (*IOReportChannelGetChannelName)(CFDictionaryRef);
	extern CFStringRef (*IOReportChannelGetUnitLabel)(CFDictionaryRef);
	extern int32_t (*IOReportStateGetCount)(CFDictionaryRef);
	extern CFStringRef (*IOReportStateGetNameForIndex)(CFDictionaryRef, int32_t);
	extern int64_t (*IOReportStateGetResidency)(CFDictionaryRef, int32_t);
	extern int64_t (*IOReportSimpleGetIntegerValue)(CFDictionaryRef, int32_t);

	//? Apple Silicon GPU metrics container
	struct AppleSiliconGpuMetrics {
		double gpu_usage_percent = 0.0;      // GPU utilization 0-100
		double gpu_freq_mhz = 0.0;           // Current GPU frequency in MHz
		double gpu_freq_max_mhz = 0.0;       // Maximum GPU frequency in MHz
		double gpu_power_watts = 0.0;        // GPU power consumption in watts
		double gpu_temp_celsius = 0.0;       // GPU temperature in Celsius
		double cpu_power_watts = 0.0;        // CPU package power in watts (IOReport "CPU Energy")
		double ane_power_watts = 0.0;        // Neural Engine power in watts (IOReport "ANE")
		double dram_power_watts = 0.0;       // DRAM power in watts (IOReport "DRAM")
		double soc_power_watts = 0.0;        // Total SoC compute power: CPU + GPU + ANE
		int    thermal_pressure = -1;        // NSProcessInfo thermalState: 0 nominal,1 fair,2 serious,3 critical; -1 unknown
		long long gpu_mem_in_use_bytes = 0;  // GPU allocation from unified memory (IOAccelerator "In use system memory")
		double gpu_device_util_percent = 0.0;// IOAccelerator "Device Utilization %" (cross-check for util)
	};

	//? Apple Silicon GPU collector class
	class AppleSiliconGpu {
	public:
		AppleSiliconGpu();
		~AppleSiliconGpu();

		//? Initialize the GPU monitoring (load IOReport library, create subscriptions)
		bool init();

		//? Shutdown and cleanup
		void shutdown();

		//? Check if Apple Silicon GPU is available
		bool is_available() const { return initialized and is_apple_silicon; }

		//? Collect GPU metrics (call periodically)
		AppleSiliconGpuMetrics collect();

		//? Get GPU name
		std::string get_name() const { return gpu_name; }

		//? Get maximum GPU frequency from DVFS table
		double get_max_freq_mhz() const { return max_gpu_freq_mhz; }

	private:
		bool initialized = false;
		bool is_apple_silicon = false;
		std::string gpu_name;
		double max_gpu_freq_mhz = 0.0;
		std::vector<double> gpu_freq_table;  // Available GPU frequencies from DVFS

		void* ioreport_lib_handle = nullptr;
		IOReportSubscriptionRef subscription = nullptr;
		CFMutableDictionaryRef channels = nullptr;
		CFDictionaryRef prev_sample = nullptr;
		uint64_t prev_sample_time = 0;

		//? Load IOReport library and resolve function pointers
		bool load_ioreport_library();

		//? Setup IOReport subscriptions for GPU stats and energy model
		bool setup_subscriptions();

		//? Read GPU frequency table from IORegistry (voltage-states9)
		bool read_gpu_freq_table();

		//? Get GPU temperature via IOHIDSensors or SMC
		double get_gpu_temperature();

		//? Read macOS thermal-pressure level (NSProcessInfo.thermalState) via the objc runtime; -1 if unavailable
		int read_thermal_pressure();

		//? Read IOAccelerator PerformanceStatistics (no-sudo): GPU bytes in use from unified memory and device utilization
		void read_accelerator_stats(long long& out_mem_in_use_bytes, double& out_device_util_percent);

		//? Parse channel data from IOReport delta sample
		void parse_channels(CFDictionaryRef delta, double elapsed_seconds,
		                    double& out_freq_mhz, double& out_usage_percent,
		                    double& out_power_watts, double& out_temp_celsius,
		                    double& out_cpu_watts, double& out_ane_watts,
		                    double& out_dram_watts);
	};

	//? Global Apple Silicon GPU instance
	extern AppleSiliconGpu apple_silicon_gpu;

}  // namespace Gpu

#endif  // __MAC_OS_X_VERSION_MIN_REQUIRED > 101504

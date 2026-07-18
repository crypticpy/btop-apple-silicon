/* Copyright 2021 Aristocratos (jakob@qvantnet.com)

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

#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>
#include <ranges>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

#include <fmt/format.h>

#include "btop_config.hpp"
#include "btop_draw.hpp"
#include "btop_input.hpp"
#include "btop_log.hpp"
#include "btop_menu.hpp"
#include "btop_shared.hpp"
#include "btop_theme.hpp"
#include "btop_tools.hpp"

using std::array;
using std::clamp;
using std::cmp_equal;
using std::cmp_greater;
using std::cmp_less;
using std::cmp_less_equal;
using std::floor;
using std::max;
using std::min;
using std::round;
using std::to_string;
using std::views::iota;

using namespace Tools;
using namespace std::literals; // for operator""s
namespace rng = std::ranges;

namespace Symbols {
	const string meter = "■";

	const array<string, 10> superscript = { "⁰", "¹", "²", "³", "⁴", "⁵", "⁶", "⁷", "⁸", "⁹" };

	const std::unordered_map<string, vector<string>> graph_symbols = {
		{ "braille_up", {
			" ", "⢀", "⢠", "⢰", "⢸",
			"⡀", "⣀", "⣠", "⣰", "⣸",
			"⡄", "⣄", "⣤", "⣴", "⣼",
			"⡆", "⣆", "⣦", "⣶", "⣾",
			"⡇", "⣇", "⣧", "⣷", "⣿"
		}},
		{"braille_down", {
			" ", "⠈", "⠘", "⠸", "⢸",
			"⠁", "⠉", "⠙", "⠹", "⢹",
			"⠃", "⠋", "⠛", "⠻", "⢻",
			"⠇", "⠏", "⠟", "⠿", "⢿",
			"⡇", "⡏", "⡟", "⡿", "⣿"
		}},
		{"block_up", {
			" ", "▗", "▗", "▐", "▐",
			"▖", "▄", "▄", "▟", "▟",
			"▖", "▄", "▄", "▟", "▟",
			"▌", "▙", "▙", "█", "█",
			"▌", "▙", "▙", "█", "█"
		}},
		{"block_down", {
			" ", "▝", "▝", "▐", "▐",
			"▘", "▀", "▀", "▜", "▜",
			"▘", "▀", "▀", "▜", "▜",
			"▌", "▛", "▛", "█", "█",
			"▌", "▛", "▛", "█", "█"
		}},
		{"tty_up", {
			" ", "░", "░", "▒", "▒",
			"░", "░", "▒", "▒", "█",
			"░", "▒", "▒", "▒", "█",
			"▒", "▒", "▒", "█", "█",
			"▒", "█", "█", "█", "█"
		}},
		{"tty_down", {
			" ", "░", "░", "▒", "▒",
			"░", "░", "▒", "▒", "█",
			"░", "▒", "▒", "▒", "█",
			"▒", "▒", "▒", "█", "█",
			"▒", "█", "█", "█", "█"
		}}
	};

}

namespace Draw {

	string banner_gen(int y, int x, bool centered, bool redraw) {
		static string banner;
		static size_t width = 0;
		if (redraw) banner.clear();
		if (banner.empty()) {
			string b_color, bg, fg, oc, letter;
			auto lowcolor = Config::getB("lowcolor");
			auto tty_mode = Config::getB("tty_mode");
			for (size_t z = 0; const auto& line : Global::Banner_src) {
				if (const auto w = ulen(line[1]); w > width) width = w;
				if (tty_mode) {
					fg = (z > 2) ? "\x1b[31m" : "\x1b[91m";
					bg = (z > 2) ? "\x1b[90m" : "\x1b[37m";
				}
				else {
					fg = Theme::hex_to_color(line[0], lowcolor);
					int bg_i = 120 - z * 12;
					bg = Theme::dec_to_color(bg_i, bg_i, bg_i, lowcolor);
				}
				for (size_t i = 0; i < line[1].size(); i += 3) {
					if (line[1][i] == ' ') {
						letter = Mv::r(1);
						i -= 2;
					}
					else
						letter = line[1].substr(i, 3);

					b_color = (letter == "█") ? fg : bg;
					if (b_color != oc) banner += b_color;
					banner += letter;
					oc = b_color;
				}
				if (++z < Global::Banner_src.size()) banner += Mv::l(ulen(line[1])) + Mv::d(1);
			}
			banner += Mv::r(18 - Global::Version.size())
					+ Theme::c("main_fg") + Fx::b + Fx::i + "v" + Global::Version + Fx::reset;
		}
		if (redraw) return "";
		return (centered ? Mv::to(y, Term::width / 2 - width / 2) : Mv::to(y, x)) + banner;
	}

	TextEdit::TextEdit() {}
	TextEdit::TextEdit(string text, bool numeric) : numeric(numeric), text(std::move(text)) {
		pos = this->text.size();
		upos = ulen(this->text);
	}

	bool TextEdit::command(const std::string_view key) {
		if (key == "left" and upos > 0) {
			upos--;
			pos = uresize(text, upos).size();
		}
		else if (key == "right" and pos < text.size()) {
			upos++;
			pos = uresize(text, upos).size();
		}
		else if (key == "home" and not text.empty() and pos > 0) {
			pos = upos = 0;
		}
		else if (key == "end" and not text.empty() and pos < text.size()) {
			pos = text.size();
			upos = ulen(text);
		}
		else if (key == "backspace" and pos > 0) {
			if (pos == text.size()) {
				text = uresize(text, --upos);
				pos = text.size();
			}
			else {
				const string first = uresize(text, --upos);
				pos = first.size();
				text = first + luresize(text.substr(pos), ulen(text) - upos - 1);
			}
		}
		else if (key == "delete" and pos < text.size()) {
			const string first = uresize(text, upos + 1);
			text = uresize(first, ulen(first) - 1) + text.substr(first.size());
		}
		else if (key == "space" and not numeric) {
			text.insert(pos++, 1, ' ');
			upos++;
		}
		else if (ulen(key) == 1 and text.size() < text.max_size() - 20) {
			if (numeric and not isint(key)) return false;
			if (key.size() == 1) {
				text.insert(pos++, 1, key.at(0));
				upos++;
			}
			else {
				const auto first = fmt::format("{}{}", uresize(text, upos), key);
				text = first + text.substr(pos);
				upos++;
				pos = first.size();
			}
		}
		else
			return false;

		return true;
	}

	string TextEdit::operator()(const size_t limit) {
		string out;
		size_t c_upos = upos;
		if (text.empty())
			return Fx::ul + " " + Fx::uul;
		if (limit > 0 and ulen(text) + 1 > limit) {
			try {
				const size_t half = (size_t)round((double)limit / 2);
				string first;

				if (upos + half > ulen(text))
					first = luresize(text.substr(0, pos), limit - (ulen(text) - upos));
				else if (upos - half < 1)
					first = text.substr(0, pos);
				else
					first = luresize(text.substr(0, pos), half);

				out = first + uresize(text.substr(pos), limit - ulen(first));
				c_upos = ulen(first);
			}
			catch (const std::exception& e) {
				Logger::error("In TextEdit::operator() : {}", e.what());
				return "";
			}
		}
		else
			out = text;

		if (c_upos == 0)
			return Fx::ul + uresize(out, 1) + Fx::uul + luresize(out, ulen(out) - 1);
		else if (c_upos == ulen(out))
			return out + Fx::ul + " " + Fx::uul;
		else
			return uresize(out, c_upos) + Fx::ul + luresize(uresize(out, c_upos + 1), 1) + Fx::uul + luresize(out, ulen(out) - c_upos - 1);
	}

	void TextEdit::clear() {
		this->text.clear();
	}

	string createBox(
			const int x, const int y, const int width, const int height, string line_color, bool fill, const std::string_view title,
			const std::string_view title2, const int num, bool dim_title
	) {
		string out;

		if (line_color.empty())
			line_color = Theme::c("div_line");

		auto tty_mode = Config::getB("tty_mode");
		auto rounded = Config::getB("rounded_corners");
		const string numbering = (num == 0) ? "" : Theme::c("hi_fg") + (tty_mode ? std::to_string(num) : Symbols::superscript.at(clamp(num, 0, 9)));
		//? Inner sub-frames (cpu/gpu device names, upload/download) pass dim_title=true so they read as quiet
		//? labels in main_fg, leaving the bold colored title styling to the real navigable box titles.
		const string tcol  = dim_title ? Theme::c("main_fg") : Theme::c("title");
		const string tbold = dim_title ? "" : Fx::b;
		const string tnum  = dim_title ? "" : numbering;
		const auto& right_up = (tty_mode or not rounded ? Symbols::right_up : Symbols::round_right_up);
		const auto& left_up = (tty_mode or not rounded ? Symbols::left_up : Symbols::round_left_up);
		const auto& right_down = (tty_mode or not rounded ? Symbols::right_down : Symbols::round_right_down);
		const auto& left_down = (tty_mode or not rounded ? Symbols::left_down : Symbols::round_left_down);

		out = Fx::reset + line_color;

		//? Draw horizontal lines
		for (const int& hpos : {y, y + height - 1}) {
			out += Mv::to(hpos, x) + Symbols::h_line * (width - 1);
		}

		//? Draw vertical lines and fill if enabled
		for (const int& hpos : iota(y + 1, y + height - 1)) {
			out += Mv::to(hpos, x) + Symbols::v_line
				+  ((fill) ? string(width - 2, ' ') : Mv::r(width - 2))
				+  Symbols::v_line;
		}

		//? Draw corners
		out += 	Mv::to(y, x) + left_up
			+	Mv::to(y, x + width - 1) + right_up
			+	Mv::to(y + height - 1, x) +left_down
			+	Mv::to(y + height - 1, x + width - 1) + right_down;

		//? Draw titles if defined
		if (not title.empty()) {
			out += fmt::format(
				"{}{}{}{}{}{}{}{}{}", Mv::to(y, x + 2), Symbols::title_left, tbold, tnum, tcol, title, Fx::ub,
				line_color, Symbols::title_right
			);
		}
		if (not title2.empty()) {
			out += fmt::format(
				"{}{}{}{}{}{}{}{}{}", Mv::to(y + height - 1, x + 2), Symbols::title_left_down, tbold, tnum, tcol, title2, Fx::ub,
				line_color, Symbols::title_right_down
			);
		}

		return out + Fx::reset + Mv::to(y + 1, x + 1);
	}

	bool update_clock(bool force) {
		const auto& clock_format = Config::getS("clock_format");
		if (not Cpu::shown or clock_format.empty()) {
			if (clock_format.empty() and not Global::clock.empty()) Global::clock.clear();
			return false;
		}

		static const std::unordered_map<string, string> clock_custom_format = {
			{"/user", Tools::username()},
			{"/host", Tools::hostname()},
			{"/uptime", ""}
		};

		static time_t c_time{};
		static size_t clock_len{};
		static string clock_str;

		if (auto n_time = time(nullptr); not force and n_time == c_time)
			return false;
		else {
			c_time = n_time;
			const auto new_clock = Tools::strf_time(clock_format);
			if (not force and new_clock == clock_str) return false;
			clock_str = new_clock;
		}

		auto& out = Global::clock;
		auto cpu_bottom = Config::getB("cpu_bottom");
		const auto& x = Cpu::x;
		const auto y = (cpu_bottom ? Cpu::y + Cpu::height - 1 : Cpu::y);
		const auto& width = Cpu::width;
		const auto& title_left = (cpu_bottom ? Symbols::title_left_down : Symbols::title_left);
		const auto& title_right = (cpu_bottom ? Symbols::title_right_down : Symbols::title_right);


		for (const auto& [c_format, replacement] : clock_custom_format) {
			if (clock_str.contains(c_format)) {
				if (c_format == "/uptime") {
					string upstr = sec_to_dhms(system_uptime());
					if (upstr.size() > 8) upstr.resize(upstr.size() - 3);
					clock_str = s_replace(clock_str, c_format, upstr);
				}
				else {
					clock_str = s_replace(clock_str, c_format, replacement);
				}
			}

		}

		clock_str = uresize(clock_str, std::max(10, width - 66 - (Term::width >= 100 and Config::getB("show_battery") and Cpu::has_battery ? 22 : 0)));
		out.clear();

		if (clock_str.size() != clock_len) {
			if (not Global::resized and clock_len > 0)
				out = Mv::to(y, x+(width / 2)-(clock_len / 2)) + Fx::ub + Theme::c("cpu_box") + Symbols::h_line * clock_len;
			clock_len = clock_str.size();
		}

		out += Mv::to(y, x+(width / 2)-(clock_len / 2)) + Fx::ub + Theme::c("cpu_box") + title_left
			+ Theme::c("title") + Fx::b + clock_str + Theme::c("cpu_box") + Fx::ub + title_right;

		return true;
	}

	//* Meter class ------------------------------------------------------------------------------------------------------------>
	Meter::Meter() {}

	Meter::Meter(const int width, string color_gradient, bool invert)
		: width(width), color_gradient(std::move(color_gradient)), invert(invert) {}

	string Meter::operator()(int value) {
		if (width < 1) return "";
		value = clamp(value, 0, 100);
		if (not cache.at(value).empty()) return cache.at(value);
		auto& out = cache.at(value);
		for (const int& i : iota(1, width + 1)) {
			int y = round((double)i * 100.0 / width);
			if (value >= y)
				out += Theme::g(color_gradient).at(invert ? 100 - y : y) + Symbols::meter;
			else {
				out += Theme::c("meter_bg") + Symbols::meter * (width + 1 - i);
				break;
			}
		}
		out += Fx::reset;
		return out;
	}

	//* Graph class ------------------------------------------------------------------------------------------------------------>
	void Graph::_create(const deque<long long>& data, int data_offset) {
		bool mult = (data.size() - data_offset > 1);
		const auto& graph_symbol = Symbols::graph_symbols.at(symbol + '_' + (invert ? "down" : "up"));
		array<int, 2> result;
		const float mod = (height == 1) ? 0.3 : 0.1;
		long long data_value = 0;
		if (mult and data_offset > 0) {
			last = data.at(data_offset - 1);
			if (max_value > 0) last = clamp((last + offset) * 100 / max_value, 0ll, 100ll);
		}

		//? Horizontal iteration over values in <data>
		for (const int& i : iota(data_offset, (int)data.size())) {
			// if (tty_mode and mult and i % 2 != 0) continue;
			if (not tty_mode and mult) current = not current;
			if (i < 0) {
				data_value = 0;
				last = 0;
			}
			else {
				data_value = data.at(i);
				if (max_value > 0) data_value = clamp((data_value + offset) * 100 / max_value, 0ll, 100ll);
			}

			//? Vertical iteration over height of graph
			for (const int& horizon : iota(0, height)) {
				const int cur_high = (height > 1) ? round(100.0 * (height - horizon) / height) : 100;
				const int cur_low = (height > 1) ? round(100.0 * (height - (horizon + 1)) / height) : 0;
				//? Calculate previous + current value to fit two values in 1 braille character
				for (int ai = 0; const auto& value : {last, data_value}) {
					const int clamp_min = (no_zero and horizon == height - 1 and not (mult and i == data_offset and ai == 0)) ? 1 : 0;
					if (value >= cur_high)
						result[ai++] = 4;
					else if (value <= cur_low)
						result[ai++] = clamp_min;
					else {
						result[ai++] = clamp((int)round((float)(value - cur_low) * 4 / (cur_high - cur_low) + mod), clamp_min, 4);
					}
				}
				//? Generate graph symbol from 5x5 2D vector
				if (height == 1) {
					if (result.at(0) + result.at(1) == 0) graphs.at(current).at(horizon) += Mv::r(1);
					else {
						if (not color_gradient.empty()) graphs.at(current).at(horizon) += Theme::g(color_gradient).at(clamp(max(last, data_value), 0ll, 100ll));
						graphs.at(current).at(horizon) += graph_symbol.at((result.at(0) * 5 + result.at(1)));
					}
				}
				else graphs.at(current).at(horizon) += graph_symbol.at((result.at(0) * 5 + result.at(1)));
			}
			if (mult and i >= 0) last = data_value;
		}
		last = data_value;
		out.clear();
		if (height == 1) {
			//if (not color_gradient.empty())
			//	out += (last < 1 ? Theme::c("inactive_fg") : Theme::g(color_gradient).at(clamp(last, 0ll, 100ll)));
			out += graphs.at(current).at(0);
		}
		else {
			for (const int& i : iota(1, height + 1)) {
				if (i > 1) out += Mv::d(1) + Mv::l(width);
				if (not color_gradient.empty())
					out += (invert) ? Theme::g(color_gradient).at(i * 100 / height) : Theme::g(color_gradient).at(100 - ((i - 1) * 100 / height));
				out += (invert) ? graphs.at(current).at(height - i) : graphs.at(current).at(i-1);
			}
		}
		if (not color_gradient.empty()) out += Fx::reset;
	}

	Graph::Graph() {}

	Graph::Graph(int width, int height, const string& color_gradient,
				 const deque<long long>& data, const string& symbol,
				 bool invert, bool no_zero, long long max_value, long long offset)
	: width(width), height(height), color_gradient(color_gradient),
	  invert(invert), no_zero(no_zero), offset(offset) {
		if (Config::getB("tty_mode") or symbol == "tty") this->symbol = "tty";
		else if (symbol != "default") this->symbol = symbol;
		else this->symbol = Config::getS("graph_symbol");
		if (this->symbol == "tty") tty_mode = true;

		if (max_value == 0 and offset > 0) max_value = 100;
		this->max_value = max_value;
		const int value_width = (tty_mode ? data.size() : ceil((double)data.size() / 2));
		int data_offset = (value_width > width) ? data.size() - width * (tty_mode ? 1 : 2) : 0;

		if (not tty_mode and (data.size() - data_offset) % 2 != 0) {
			data_offset--;
		}

		//? Populate the two switching graph vectors and fill empty space if data size < width
		for (const int& i : iota(0, height * 2)) {
			if (tty_mode and i % 2 != current) continue;
			graphs[(i % 2 != 0)].push_back((value_width < width) ? ((height == 1) ? Mv::r(1) : " "s) * (width - value_width) : "");
		}
		if (data.size() == 0) return;
		this->_create(data, data_offset);
	}

	string& Graph::operator()(const deque<long long>& data, bool data_same) {
		if (data_same) return out;

		//? Make room for new characters on graph
		if (not tty_mode) current = not current;
		for (const int& i : iota(0, height)) {
			if (height == 1 and graphs.at(current).at(i).at(1) == '[') {
				if (graphs.at(current).at(i).at(3) == 'C') graphs.at(current).at(i).erase(0, 4);
				else graphs.at(current).at(i).erase(0, graphs.at(current).at(i).find_first_of('m') + 4);
			}
			else if (graphs.at(current).at(i).at(0) == ' ') graphs.at(current).at(i).erase(0, 1);
			else graphs.at(current).at(i).erase(0, 3);
		}
		this->_create(data, (int)data.size() - 1);
		return out;
	}

	string& Graph::operator()() {
		return out;
	}
	//*------------------------------------------------------------------------------------------------------------------------->

}

namespace Cpu {
	int width_p = 100, height_p = 32;
	int min_width = 60, min_height = 8;
	int x = 1, y = 1, width = 20, height;
	int b_columns, b_column_size;
	int b_x, b_y, b_width, b_height;
	float max_observed_pwr = 1.0f;

	int graph_up_height, graph_low_height;
	int graph_up_width, graph_low_width;
	int gpu_meter_width;
	bool shown = true, redraw = true, mid_line = false;
	string box;
	vector<Draw::Graph> graphs_upper;
	vector<Draw::Graph> graphs_lower;
	Draw::Meter cpu_meter;
	vector<Draw::Meter> gpu_meters;
	vector<Draw::Graph> core_graphs;
	vector<Draw::Graph> cluster_graphs;  // Apple: per-cluster (P/E) load-history graphs for the heatmap
	vector<Draw::Graph> temp_graphs;
	vector<Draw::Graph> gpu_temp_graphs;
	vector<Draw::Graph> gpu_mem_graphs;

    string draw(const cpu_info& cpu, const vector<Gpu::gpu_info>& gpus, bool force_redraw, bool data_same) {
		if (Runner::stopping) return "";
		if (force_redraw) redraw = true;
		bool show_temps = (Config::getB("check_temp") and got_sensors);
		bool show_watts = (Config::getB("show_cpu_watts") and supports_watts);
		auto single_graph = Config::getB("cpu_single_graph");
		bool hide_cores = show_temps and (cpu_temp_only or not Config::getB("show_coretemp"));
		const int extra_width = (hide_cores ? max(6, 6 * b_column_size) : (b_columns == 1 && !show_temps) ? 8 : 0);
	#ifdef GPU_SUPPORT
		const auto& show_gpu_info = Config::getS("show_gpu_info");
		const bool gpu_always = show_gpu_info == "On";
		const bool gpu_auto = show_gpu_info == "Auto";
		const bool show_gpu = (gpus.size() > 0 and (gpu_always or (gpu_auto and Gpu::shown < Gpu::count)));
	#else
		(void)gpus;
	#endif
		auto graph_up_field = Config::getS("cpu_graph_upper");
		if (graph_up_field == "Auto" or not v_contains(Cpu::available_fields, graph_up_field))
			graph_up_field = "total";
		auto graph_lo_field = Config::getS("cpu_graph_lower");
		if (graph_lo_field == "Auto" or not v_contains(Cpu::available_fields, graph_lo_field)) {
		#ifdef GPU_SUPPORT
			graph_lo_field = show_gpu ? "gpu-totals" : graph_up_field;
		#else
			graph_lo_field = graph_up_field;
		#endif
		}
		auto tty_mode = Config::getB("tty_mode");
		auto& graph_symbol = (tty_mode ? "tty" : Config::getS("graph_symbol_cpu"));
		auto& graph_bg = Symbols::graph_symbols.at((graph_symbol == "default" ? Config::getS("graph_symbol") + "_up" : graph_symbol + "_up")).at(6);
		auto& temp_scale = Config::getS("temp_scale");
		auto cpu_bottom = Config::getB("cpu_bottom");

		const string& title_left = Theme::c("cpu_box") + (cpu_bottom ? Symbols::title_left_down : Symbols::title_left);
		const string& title_right = Theme::c("cpu_box") + (cpu_bottom ? Symbols::title_right_down : Symbols::title_right);
		static int bat_pos = 0, bat_len = 0;
		if (safeVal(cpu.cpu_percent, "total"s).empty()
			or safeVal(cpu.core_percent, 0).empty()
			or (show_temps and safeVal(cpu.temp, 0).empty())) return "";
		if (safeVal(cpu.cpu_percent, "total"s).empty()
			or safeVal(cpu.core_percent, 0).empty()
			or (show_temps and safeVal(cpu.temp, 0).empty())) return "";
		string out;
		out.reserve(width * height);

		//* Redraw elements not needed to be updated every cycle
		if (redraw) {
			mid_line = (not single_graph and graph_up_field != graph_lo_field);
			graph_up_height = (single_graph ? height - 2 : ceil((double)(height - 2) / 2) - (mid_line and height % 2 != 0));
			graph_low_height = height - 2 - graph_up_height - mid_line;
			const int button_y = cpu_bottom ? y + height - 1 : y;
			out += box;

			//? Buttons on title
			out += Mv::to(button_y, x + 10) + title_left + Theme::c("hi_fg") + Fx::b + 'm' + Theme::c("title") + "enu" + Fx::ub + title_right;
			Input::mouse_mappings["m"] = {button_y, x + 11, 1, 4};
			string preset_ind;
			if (Config::current_preset < 0) preset_ind = "*";
			else {
				const string nm = Config::preset_name(Config::current_preset);
				preset_ind = nm.empty() ? to_string(Config::current_preset) : uresize(nm, 12);
			}
			out += Mv::to(button_y, x + 16) + title_left + Theme::c("hi_fg") + Fx::b + 'p' + Theme::c("title") + "reset "
				+ Theme::c("title") + preset_ind + Fx::ub + title_right;
			Input::mouse_mappings["p"] = {button_y, x + 17, 1, 7 + (int)preset_ind.size()};
			const string update = to_string(Config::getI("update_ms")) + "ms";
			out += Mv::to(button_y, x + width - update.size() - 8) + title_left + Fx::b + Theme::c("hi_fg") + "- " + Theme::c("title") + update
				+ Theme::c("hi_fg") + " +" + Fx::ub + title_right;
			Input::mouse_mappings["-"] = {button_y, x + width - (int)update.size() - 7, 1, 2};
			Input::mouse_mappings["+"] = {button_y, x + width - 5, 1, 2};

			// Draw container engine name
			if (Cpu::container_engine.has_value()) {
				fmt::format_to(std::back_inserter(out), "{}{}{}{}{}", Mv::to(button_y, x + 28), title_left, Theme::c("title"), Cpu::container_engine.value(), title_right);
			}

			//? Graphs & meters
			const int graph_default_width = x + width - b_width - 3;

			auto init_graphs = [&](vector<Draw::Graph>& graphs, const int graph_height, int& graph_width, const string& graph_field, bool invert) {
			#ifdef GPU_SUPPORT
				if (graph_field.starts_with("gpu")) {
					if (graph_field.find("totals") != string::npos) {
						graphs.resize(gpus.size());
						gpu_temp_graphs.resize(gpus.size());
						gpu_mem_graphs.resize(gpus.size());
						gpu_meters.resize(gpus.size());
						const int gpu_draw_count = gpu_always ? Gpu::count : Gpu::count - Gpu::shown;
						graph_width = gpu_draw_count <= 0 ? graph_default_width : graph_default_width/gpu_draw_count - gpu_draw_count + 1 + graph_default_width%gpu_draw_count;
						for (size_t i = 0; i < gpus.size(); i++) {
							if (gpu_auto and v_contains(Gpu::shown_panels, i))
								continue;
							auto& gpu = gpus[i]; auto& graph = graphs[i];

							//? GPU graphs
							if (gpu.supported_functions.gpu_utilization) {
								if (i + 1 < gpus.size()) {
									graph = Draw::Graph{graph_width, graph_height, "cpu", safeVal(gpu.gpu_percent, graph_field), graph_symbol, invert, true};
								}
								else {
									graph = Draw::Graph{
										graph_width + graph_default_width%graph_width - (int)gpus.size() + 1,
										graph_height, "cpu", safeVal(gpu.gpu_percent, graph_field), graph_symbol, invert, true
									};
								}
							}
						}
					} else {
						graphs.resize(1);
						graph_width = graph_default_width;
						graphs[0] = Draw::Graph{ graph_width, graph_height, "cpu", safeVal(Gpu::shared_gpu_percent, graph_field), graph_symbol, invert, true };
					}
				}
				else {
			#endif
					graphs.resize(1);
					graph_width = graph_default_width;
					graphs[0] = Draw::Graph{ graph_width, graph_height, "cpu", safeVal(cpu.cpu_percent, graph_field), graph_symbol, invert, true };
			#ifdef GPU_SUPPORT
				}
			#endif
			};

            init_graphs(graphs_upper, graph_up_height, graph_up_width, graph_up_field, false);
            if (not single_graph)
            	init_graphs(graphs_lower, graph_low_height, graph_low_width, graph_lo_field, Config::getB("cpu_invert_lower"));

			#ifdef GPU_SUPPORT
			if (show_gpu and b_columns > 1) {
				gpu_temp_graphs.resize(gpus.size());
				gpu_mem_graphs.resize(gpus.size());
				gpu_meters.resize(gpus.size());
	
				// Shrink gpu graph width in small boxes to prevent line width extending past box border
				auto gpu_graph_width = b_width < 42 ? 4 : 5;

				for (size_t i = 0; i < gpus.size(); i++) {
					if (gpu_auto and v_contains(Gpu::shown_panels, i))
						continue;
					auto& gpu = gpus[i];

					//? GPU graphs/meters
					auto width_left = b_width - 10 - (gpus.size() > 9 ? 2 : gpus.size() > 1 ? 1 : 0);
					if (gpu.supported_functions.temp_info and show_temps) {
						gpu_temp_graphs[i] = Draw::Graph{ gpu_graph_width, 1, "temp", gpu.temp, graph_symbol, false, false, gpu.temp_max, -23 };
						width_left -= 11;
					}
					if (gpu.supported_functions.mem_used and gpu.supported_functions.mem_total and b_columns > 1) {
						gpu_mem_graphs[i] = Draw::Graph{ gpu_graph_width, 1, "used", safeVal(gpu.gpu_percent, "gpu-vram-totals"s), graph_symbol };
						width_left -= 5;
					}
					width_left -= (gpu.supported_functions.mem_used ? 5 : 0);
					width_left -= (gpu.supported_functions.mem_total ? 6 : 0);
					width_left -= (gpu.supported_functions.pwr_usage ? 6 : 0);
					if (gpu.supported_functions.gpu_utilization) {
						gpu_meters[i] = Draw::Meter{width_left, "cpu" };
					}
				}
			}
			#endif

			int cpu_meter_width = b_width - (show_temps ? 23 - (b_column_size <= 1 and b_columns == 1 ? 6 : 0) : 11);
			if (show_watts) {
				cpu_meter_width -= 6;
			}

			cpu_meter = Draw::Meter{cpu_meter_width, "cpu"};

			if (mid_line) {
				out += Mv::to(y + graph_up_height + 1, x) + Fx::ub + Theme::c("cpu_box") + Symbols::div_left + Theme::c("div_line")
					+ Symbols::h_line * (width - b_width - 2) + Symbols::div_right
					+ Mv::to(y + graph_up_height + 1, x + ((width - b_width) / 2) - ((graph_up_field.size() + graph_lo_field.size()) / 2) - 4)
					+ Theme::c("main_fg") + graph_up_field + Mv::r(1) + "▲▼" + Mv::r(1) + graph_lo_field;
			}

			if (b_column_size > 0 or extra_width > 0) {
				core_graphs.clear();
				for (const auto& core_data : cpu.core_percent) {
					core_graphs.emplace_back(5 * b_column_size + extra_width, 1, "cpu", core_data, graph_symbol);
				}
			}

			if (show_temps) {
				temp_graphs.clear();
				temp_graphs.emplace_back(5, 1, "temp", safeVal(cpu.temp, 0), graph_symbol, false, false, cpu.temp_max, -23);
				if (not hide_cores and b_column_size > 1) {
					for (const auto& i : iota((size_t)1, cpu.temp.size())) {
						temp_graphs.emplace_back(5, 1, "temp", safeVal(cpu.temp, i), graph_symbol, false, false, cpu.temp_max, -23);
					}
				}
			}
		}

		//? Draw battery if enabled and present
		if (Config::getB("show_battery") and has_battery) {
			static int old_percent{};   // defaults to = 0
			static long old_seconds{};  // defaults to = 0
			static float old_watts{};	// defaults to = 0
			static string old_status;
		#ifdef __APPLE__
			static double old_bat_flow{};  // signed AppleSmartBattery flow, watts (current_bat carries none)
		#endif
			static Draw::Meter bat_meter {10, "cpu", true};
			static const std::unordered_map<string, string> bat_symbols = {
				{"charging", "▲"},
				{"discharging", "▼"},
				{"full", "■"},
				{"unknown", "○"}
			};

			const auto& [percent, watts, seconds, status] = current_bat;

			if (redraw or percent != old_percent or (watts != old_watts and Config::getB("show_battery_watts")) or seconds != old_seconds or status != old_status
			#ifdef __APPLE__
				or (Config::getB("show_battery_watts") and std::abs(Cpu::battery_power_watts - old_bat_flow) >= 0.1)
			#endif
				) {
				old_percent = percent;
				old_watts = watts;
			#ifdef __APPLE__
				old_bat_flow = Cpu::battery_power_watts;
			#endif
				old_seconds = seconds;
				old_status = status;
				const string str_time = (seconds > 0 ? sec_to_dhms(seconds, false, true) : "");
				const string str_percent = to_string(percent) + '%';
			#ifdef __APPLE__
				//? current_bat has no watts on Apple; show the real signed battery flow (+charging / -discharging)
				const double bat_flow = Cpu::battery_power_watts;
				const string str_watts = (Config::getB("show_battery_watts") and std::abs(bat_flow) >= 0.1)
					? (bat_flow > 0.0 ? "+"s : "-"s) + fmt::format("{:.1f}", std::abs(bat_flow)) + "W" : ""s;
			#else
				const string str_watts = (watts != -1 and Config::getB("show_battery_watts") ? fmt::format("{:.2f}", watts) + 'W' : "");
			#endif
				const auto& bat_symbol = bat_symbols.at((bat_symbols.contains(status) ? status : "unknown"));
				const int current_len = (Term::width >= 100 ? 11 : 0) + str_time.size() + str_percent.size() + str_watts.size() + to_string(Config::getI("update_ms")).size();
				const int current_pos = Term::width - current_len - 17;

				if ((bat_pos != current_pos or bat_len != current_len) and bat_pos > 0 and not redraw)
					out += Mv::to(y, bat_pos) + Fx::ub + Theme::c("cpu_box") + Symbols::h_line * (bat_len + 4);
				bat_pos = current_pos;
				bat_len = current_len;

				out += Mv::to(y, bat_pos) + title_left + Theme::c("title") + Fx::b + "BAT" + bat_symbol + ' ' + str_percent
					+ (Term::width >= 100 ? Fx::ub + ' ' + bat_meter(percent) + Fx::b : "")
					+ (not str_time.empty() ? ' ' + Theme::c("title") + str_time : "") + (not str_watts.empty() ? " " + Theme::c("title") + Fx::b + str_watts : "") + Fx::ub + title_right;
			}
		}
		else if (bat_pos > 0) {
			out += Mv::to(y, bat_pos) + Fx::ub + Theme::c("cpu_box") + Symbols::h_line * (bat_len + 4);
			bat_pos = bat_len = 0;
		}

		try {
			//? Cpu/Gpu graphs
			out += Fx::ub + Mv::to(y + 1, x + 1);
			auto draw_graphs = [&](vector<Draw::Graph>& graphs, const int graph_height, const int graph_width, const string& graph_field) {
			#ifdef GPU_SUPPORT
				if (graph_field.starts_with("gpu"))
					if (graph_field.ends_with("totals")) {
						int gpu_drawn = 0;
						for (size_t i = 0; i < gpus.size(); i++) {
							if (gpu_auto and v_contains(Gpu::shown_panels, i)) {
								continue;
							}
							try {
								const auto& gpu_percent = gpus[i].gpu_percent;
								out += graphs[i](safeVal(gpu_percent, graph_field), (data_same or redraw));
							} catch (std::out_of_range& /* unused */) {
								continue;
							}
							if (Gpu::count - (gpu_auto ? Gpu::shown : 0) > 1) {
								auto i_str = to_string(i);
								out += Mv::l(graph_width-1) + Mv::u(graph_height/2) + (graph_width > 5 ? "GPU" : "") + i_str
									+ Mv::d(graph_height/2) + Mv::r(graph_width - 1 - (graph_width > 5)*3 - i_str.size());
							}

							if (++gpu_drawn < Gpu::count - (gpu_auto ? Gpu::shown : 0))
								out += Theme::c("div_line") + (Symbols::v_line + Mv::l(1) + Mv::u(1))*graph_height + Mv::r(1) + Mv::d(1);
						}
					}
					else
						out += graphs[0](safeVal(Gpu::shared_gpu_percent, graph_field), (data_same or redraw));
				else
			#else
				(void)graph_height;
				(void)graph_width;
			#endif
					out += graphs[0](safeVal(cpu.cpu_percent, graph_field), (data_same or redraw));
			};

			draw_graphs(graphs_upper, graph_up_height, graph_up_width, graph_up_field);
			if (not single_graph) {
				out += Mv::to(y + graph_up_height + 1 + mid_line, x + 1);
				draw_graphs(graphs_lower, graph_low_height, graph_low_width, graph_lo_field);
			}

			//? Uptime
			if (Config::getB("show_uptime")) {
				string upstr = sec_to_dhms(system_uptime());
				if (upstr.size() > 8) {
					upstr.resize(upstr.size() - 3);
					upstr = trans(upstr);
				}
				out += Mv::to(y + (single_graph or not Config::getB("cpu_invert_lower") ? 1 : height - 2), x + 2)
					+ Theme::c("graph_text") + "up" + Mv::r(1) + upstr;
			}

		#ifdef __linux__
			const bool freq_range = Config::getS("freq_mode") == "range";
		#else
			const bool freq_range = false;
		#endif

			//? Cpu clock and cpu meter
			if (Config::getB("show_cpu_freq") and not cpuHz.empty())
				out += Mv::to(b_y, b_x + b_width - (freq_range ? 20 : 10)) + Fx::ub + Theme::c("div_line")
					+ Symbols::h_line * ((freq_range ? 17 : 7) - cpuHz.size())
					+ Symbols::title_left + Fx::b + Theme::c("title") + cpuHz + Fx::ub + Theme::c("div_line") + Symbols::title_right;

		out += Mv::to(b_y + 1, b_x + 1) + Theme::c("main_fg") + Fx::b + "CPU " + cpu_meter(safeVal(cpu.cpu_percent, "total"s).back())
			+ Theme::g("cpu").at(clamp(safeVal(cpu.cpu_percent, "total"s).back(), 0ll, 100ll)) + rjust(to_string(safeVal(cpu.cpu_percent, "total"s).back()), 4) + Theme::c("main_fg") + '%';
		if (show_temps) {
			const auto [temp, unit] = celsius_to(safeVal(cpu.temp, 0).back(), temp_scale);
			const auto temp_color = Theme::g("temp").at(clamp(safeVal(cpu.temp, 0).back() * 100 / cpu.temp_max, 0ll, 100ll));
			if ((b_column_size > 1 or b_columns > 1) and temp_graphs.size() >= 1ll)
				out += ' ' + Theme::c("inactive_fg") + graph_bg * 5 + Mv::l(5) + temp_color
					+ temp_graphs.at(0)(safeVal(cpu.temp, 0), data_same or redraw);
			out += rjust(to_string(temp), 4) + Theme::c("main_fg") + unit;
		}

		if (show_watts) {
			string cwatts = fmt::format(" {:>4.{}f}", cpu.usage_watts, cpu.usage_watts < 10.0f ? 2 : cpu.usage_watts < 100.0f ? 1 : 0);
			string cwatts_post = "W";

			max_observed_pwr = max(max_observed_pwr, cpu.usage_watts);
			out += Theme::g("cached").at(clamp(cpu.usage_watts / max_observed_pwr * 100.0f, 0.0f, 100.0f)) + cwatts + Theme::c("main_fg") + cwatts_post; 
		}

			out += Theme::c("div_line") + Symbols::v_line;
		} catch (const std::exception& e) {
			throw std::runtime_error("graphs, clock, meter : " + string{e.what()});
		}

		int max_row = b_height - 3; // Subtracting one extra row for the load average (and power if enabled)
		int n_gpus_to_show = 0;
	#ifdef GPU_SUPPORT
		n_gpus_to_show = show_gpu ? (gpus.size() - (gpu_always ? 0 : Gpu::shown)) : 0;
	#endif
		max_row -= n_gpus_to_show;

		auto is_cpu_enabled = [&cpu](const std::int32_t num) -> bool {
			return !cpu.active_cpus.has_value() || std::ranges::find(cpu.active_cpus.value(), num) != cpu.active_cpus.value().end();
		};

		//? Core text and graphs
		int cx = 0, cy = 1, cc = 0, core_width = (b_column_size == 0 ? 2 : 3);
		if (Shared::coreCount >= 100) core_width++;
	#ifdef __APPLE__
		//? Apple Silicon: compact P/E-clustered heatmap (one colored block per core) + per-cluster load graph,
		//? instead of a per-core braille trace for every core. Falls through to the stock loop when disabled.
		const bool core_heatmap = Config::getB("cpu_core_heatmap") and not Cpu::core_clusters.empty() and max_row >= 2;
	#else
		const bool core_heatmap = false;
	#endif
		if (core_heatmap) {
			static const char* const ramp[8] = {"▁","▂","▃","▄","▅","▆","▇","█"};
			static const std::deque<long long> empty_dq{0};
			const int ncl = (int)Cpu::core_clusters.size();
			const int top = b_y + 2;
			const int bottom_row = b_y + max_row;  // last usable core row; the load-average sits one row below
			const int band_h = max(1, (max_row - 1) / ncl);
			const int gw = clamp(b_width - 2, 24, 400);
			int lblw = 4;
			for (const auto& cl : Cpu::core_clusters) lblw = max(lblw, (int)cl.name.size());
			lblw = clamp(lblw, 4, 11);
			//? Pad every cluster's per-core glyph run to the widest cluster's core count so the %/temp
			//? value columns line up across the P and E rows instead of stair-stepping by core-count delta.
			int max_count = 0;
			for (const auto& mc_cl : Cpu::core_clusters) max_count = max(max_count, (int)mc_cl.count);
			//? Each core gets a 1-3 char cell (2 glyphs + gap when room allows) so individual cores are
			//? countable at a glance; with a 3-wide cell a per-core %% row fits under the strip, paid for
			//? by shaving one row off the cluster history graph.
			const int val_w_est = 6 + (show_temps ? 7 : 0);
			const int cellw = clamp((b_width - 2 - val_w_est - lblw - 1) / max(1, max_count), 1, 3);
			const bool core_pct_row = cellw >= 3 and band_h >= 3;
			if (redraw or (int)cluster_graphs.size() != ncl) {
				cluster_graphs.clear();
				for (int c = 0; c < ncl; c++)
					cluster_graphs.emplace_back(gw, max(1, band_h - 1 - (int)core_pct_row), "cpu",
						cmp_less(c, cpu.cluster_percent.size()) ? cpu.cluster_percent.at(c) : empty_dq,
						graph_symbol, false, true);
			}
			for (int c = 0; c < ncl; c++) {
				const auto& cl = Cpu::core_clusters[c];
				const int by0 = top + c * band_h;
				if (by0 > bottom_row) break;
				const long long avg = (cmp_less(c, cpu.cluster_percent.size()) and not cpu.cluster_percent.at(c).empty())
					? clamp(cpu.cluster_percent.at(c).back(), 0ll, 100ll) : 0ll;
				out += Mv::to(by0, b_x + 1) + Theme::c("main_fg") + ljust(uresize(cl.name, lblw), lblw) + " ";
				int col = lblw + 1;
				long long maxtemp = 0;
				for (long k = cl.first; k < cl.first + cl.count and k < Shared::coreCount; k++) {
					const auto& cdq = safeVal(cpu.core_percent, k);
					const long long ld = cdq.empty() ? 0ll : clamp(cdq.back(), 0ll, 100ll);
					if (col + cellw <= b_width - 1) {
						const string gly = (tty_mode ? string(1, "0123456789"[min(9ll, ld / 10)]) : string(ramp[(int)clamp(ld * 7 / 100, 0ll, 7ll)]));
						const int reps = (tty_mode or cellw == 1) ? 1 : 2;
						out += Theme::g("cpu").at(ld) + gly * reps + string(cellw - reps, ' ');
						col += cellw;
					}
					if (show_temps) {
						const auto& tdq = safeVal(cpu.temp, k + 1);
						if (not tdq.empty()) maxtemp = max(maxtemp, tdq.back());
					}
				}
				out += Theme::c("main_fg");
				//? Right-align the load% / band-max-temp to the inner edge so they line up with the CPU/GPU rows'
				//? values (and, when band_h >= 2, the right edge of the full-width load graph below) instead of
				//? floating just after the per-core blocks with dead space to the right of the band.
				const int val_w = 6 + (show_temps and maxtemp > 0 ? 7 : 0);
				if (b_width - 2 - val_w > col) { col = b_width - 2 - val_w; out += Mv::to(by0, b_x + 1 + col); }
				else while (col < lblw + 1 + max_count * cellw and col < b_width - 1) { out += " "; col++; }
				if (col + 6 <= b_width) {
					out += "  " + Fx::b + Theme::g("cpu").at(avg) + rjust(to_string(avg), 3) + Theme::c("main_fg") + "%" + Fx::ub;
					col += 6;
				}
				if (show_temps and maxtemp > 0 and col + 7 <= b_width) {
					const auto [temp, unit] = celsius_to(maxtemp, temp_scale);
					out += "  " + Theme::g("temp").at(clamp(maxtemp * 100 / max(1ll, (long long)cpu.temp_max), 0ll, 100ll))
						+ rjust(to_string(temp), 3) + Theme::c("main_fg") + unit;
				}
				//? Per-core current-load %% row, aligned cell-under-cell with the strip above
				if (core_pct_row and by0 + 1 <= bottom_row) {
					int ncol = lblw + 1;
					out += Mv::to(by0 + 1, b_x + 1 + ncol);
					for (long k = cl.first; k < cl.first + cl.count and k < Shared::coreCount; k++) {
						if (ncol + cellw > b_width - 1) break;
						const auto& cdq = safeVal(cpu.core_percent, k);
						const long long ld = cdq.empty() ? 0ll : clamp(cdq.back(), 0ll, 99ll);
						out += Theme::g("cpu").at(ld) + rjust(to_string(ld), 2) + string(cellw - 2, ' ');
						ncol += cellw;
					}
					out += Theme::c("main_fg");
				}
				if (band_h >= 2 + (int)core_pct_row and by0 + band_h - 1 <= bottom_row and cmp_less(c, (int)cluster_graphs.size())) {
					out += Mv::to(by0 + 1 + (int)core_pct_row, b_x + 1) + Theme::c("inactive_fg") + graph_bg * gw + Mv::l(gw)
						+ cluster_graphs.at(c)(cmp_less(c, cpu.cluster_percent.size()) ? cpu.cluster_percent.at(c) : empty_dq, data_same or redraw);
				}
			}
		}
		else for (const auto& n : iota(0, Shared::coreCount)) {
			auto enabled = is_cpu_enabled(n);
			out += Mv::to(b_y + cy + 1, b_x + cx + 1) + Theme::c(enabled ? "main_fg" : "inactive_fg") + (Shared::coreCount < 100 ? Fx::b + 'C' + Fx::ub : "")
				+ ljust(to_string(n), core_width);
			if ((b_column_size > 0 or extra_width > 0) and cmp_less(n, core_graphs.size()))
				out += Theme::c("inactive_fg") + graph_bg * (5 * b_column_size + extra_width) + Mv::l(5 * b_column_size + extra_width)
					+ core_graphs.at(n)(safeVal(cpu.core_percent, n), data_same or redraw);

			out += enabled ? Theme::g("cpu").at(clamp(safeVal(cpu.core_percent, n).back(), 0ll, 100ll)) : Theme::c("inactive_fg");
			out += rjust(to_string(safeVal(cpu.core_percent, n).back()), (b_column_size < 2 ? 3 : 4)) + Theme::c(enabled ? "main_fg" : "inactive_fg") + '%';

			if (show_temps and not hide_cores) {
				const auto [temp, unit] = celsius_to(safeVal(cpu.temp, n+1).back(), temp_scale);
				const auto temp_color = enabled ? Theme::g("temp").at(clamp(safeVal(cpu.temp, n+1).back() * 100 / cpu.temp_max, 0ll, 100ll)) : Theme::c("inactive_fg");
				if (b_column_size > 1 and std::cmp_greater_equal(temp_graphs.size(), n))
					out += ' ' + Theme::c("inactive_fg") + graph_bg * 5 + Mv::l(5)
						+ temp_graphs.at(n+1)(safeVal(cpu.temp, n+1), data_same or redraw);
				out += temp_color + rjust(to_string(temp), 4) + Theme::c(enabled ? "main_fg" : "inactive_fg") + unit;
			}

			out += Theme::c("div_line") + Symbols::v_line;

			if ((++cy > ceil((double)Shared::coreCount / b_columns) or cy == max_row) and n != Shared::coreCount - 1) {
				if (++cc >= b_columns) break;
				cy = 1; cx = (b_width / b_columns) * cc;
			}
		}

		//? Load average (with per-cluster perflevel load summary on the left)
		if (cy < b_height - 1 and cc <= b_columns) {
			cy = b_height - 2 - n_gpus_to_show;

			string load_avg_pre = "Load avg:";
			string load_avg;
			for (const auto& val : cpu.load_avg) {
				load_avg += fmt::format(" {:.2f}", val);
			}

			int len = load_avg_pre.size() + load_avg.size();
			out += Mv::to(b_y + cy, b_x + 1) + string(max(b_width - len - 2, 0), ' ') + Theme::c("main_fg") + Fx::b + load_avg_pre + Fx::ub + load_avg;

			//? Left strip on the load-average row: perflevel cluster loads, then SoC power / ANE /
			//? thermal-throttle. Each segment is appended only while it still clears the load average.
			{
				const int avail = b_width - len - 2;   // free columns on the left
				string strip; int used = 0;
				auto fits = [&](int extra) { return used + extra + 1 < avail; };
			#ifdef GPU_SUPPORT
				const bool soc_box_shown = Soc::shown;  // when the SoC box owns power, don't duplicate it in the cpu row
			#else
				const bool soc_box_shown = false;
			#endif

				//? Per-cluster (perflevel) load percentages
				for (size_t c = 0; c < Cpu::core_clusters.size(); c++) {
					const auto& cl = Cpu::core_clusters[c];
					long long val = (cmp_less(c, cpu.cluster_percent.size()) and not cpu.cluster_percent.at(c).empty())
						? cpu.cluster_percent.at(c).back() : 0;
					const string nm = uresize(cl.name, 12);
					const int seg = (c > 0 ? 2 : 0) + (int)nm.size() + 2 + (int)to_string(val).size();
					if (not fits(seg)) break;
					if (c > 0) strip += "  ";
					strip += Theme::c("main_fg") + Fx::b + nm + Fx::ub + " "
						+ Theme::g("cpu").at(clamp(val, 0ll, 100ll)) + to_string(val) + Theme::c("main_fg") + "%";
					used += seg;
				}

				//? Total SoC compute power (CPU+GPU+ANE) and Neural Engine power (Apple Silicon)
				if (Cpu::soc_power_watts > 0.0 and not soc_box_shown) {
					auto wfmt = [](double w) { return fmt::format("{:.{}f}", w, w < 10.0 ? 1 : 0); };
					const string soc_w = wfmt(Cpu::soc_power_watts);
					const string ane_w = wfmt(Cpu::ane_power_watts);
					const string sep = (used > 0 ? "  "s : ""s);
					const int seg = (int)sep.size() + 12 + (int)soc_w.size() + (int)ane_w.size();  // "SoC <w>W  ANE <w>W"
					if (fits(seg)) {
						const bool ane_active = Cpu::ane_power_watts >= 0.1;
						strip += sep
							+ Theme::c("main_fg") + Fx::b + "SoC " + Fx::ub
							+ Theme::g("cached").at(clamp((long long)round(Cpu::soc_power_watts), 0ll, 100ll)) + soc_w + Theme::c("main_fg") + "W"
							+ "  " + Theme::c("main_fg") + Fx::b + "ANE " + Fx::ub
							+ (ane_active ? Theme::g("cached").at(100) : Theme::c("graph_text")) + ane_w + Theme::c("main_fg") + "W";
						used += seg;
					}
				}

				//? Thermal-throttle indicator: only shown when the OS reports serious/critical pressure.
				//? Kept ahead of the wall/DRAM segments so the alert is never crowded out on narrow rows.
				if (Cpu::thermal_pressure >= 2) {
					const bool tty = Config::getB("tty_mode");
					//? Severity also encoded as glyph weight so it reads without color (CVD-safe)
					const string gly = Cpu::thermal_pressure >= 3 ? (tty ? "!!" : "⚠") : (tty ? "!" : "▲");
					const int gw = tty ? (int)gly.size() : 1;  // unicode glyphs render single-width
					const string thr = Cpu::thermal_pressure >= 3 ? "THROTTLING!" : "THROTTLING";
					const string sep = (used > 0 ? "  "s : ""s);
					const int seg = (int)sep.size() + gw + 1 + (int)thr.size();
					if (fits(seg)) {
						strip += sep + Fx::b + Theme::g("temp").at(Cpu::thermal_pressure >= 3 ? 100 : 80) + gly + " " + thr + Fx::ub + Theme::c("main_fg");
						used += seg;
					}
				}

				//? Whole-machine wall power (vs. adapter cap) and DRAM power (Apple Silicon)
				{
					auto wfmt = [](double w) { return fmt::format("{:.{}f}", w, w < 10.0 ? 1 : 0); };
					if (Cpu::wall_power_watts > 0.0 and not soc_box_shown) {
						const string wall_w = wfmt(Cpu::wall_power_watts);
						const string cap = (Cpu::adapter_max_watts > 0) ? "/" + to_string(Cpu::adapter_max_watts) + "W" : "";
						const string sep = (used > 0 ? "  "s : ""s);
						const int seg = (int)sep.size() + 5 + (int)wall_w.size() + 1 + (int)cap.size();  // "Wall <w>W[/<max>W]"
						if (fits(seg)) {
							const long long wall_pct = (Cpu::adapter_max_watts > 0)
								? clamp((long long)round(Cpu::wall_power_watts * 100.0 / Cpu::adapter_max_watts), 0ll, 100ll)
								: clamp((long long)round(Cpu::wall_power_watts), 0ll, 100ll);
							strip += sep + Theme::c("main_fg") + Fx::b + "Wall " + Fx::ub
								+ Theme::g("temp").at(wall_pct) + wall_w + Theme::c("main_fg") + "W"
								+ (cap.empty() ? ""s : Theme::c("graph_text") + cap + Theme::c("main_fg"));
							used += seg;
						}
					}
					if (Cpu::dram_power_watts > 0.0 and not soc_box_shown) {
						const string dram_w = wfmt(Cpu::dram_power_watts);
						const string sep = (used > 0 ? "  "s : ""s);
						const int seg = (int)sep.size() + 5 + (int)dram_w.size() + 1;  // "DRAM <w>W"
						if (fits(seg)) {
							strip += sep + Theme::c("main_fg") + Fx::b + "DRAM " + Fx::ub
								+ Theme::g("cached").at(clamp((long long)round(Cpu::dram_power_watts * 10.0), 0ll, 100ll))
								+ dram_w + Theme::c("main_fg") + "W";
							used += seg;
						}
					}
				}

				if (not strip.empty())
					out += Mv::to(b_y + cy, b_x + 1) + strip;
			}
		}

	#ifdef GPU_SUPPORT
		//? Gpu brief info
		if (show_gpu) {
			for (unsigned long i = 0; i < gpus.size(); ++i) {
				if (gpu_auto and v_contains(Gpu::shown_panels, i))
					continue;
				out += Mv::to(b_y + ++cy, b_x + 1) + Theme::c("main_fg") + Fx::b + "GPU";
				if (gpus.size() > 1) out += rjust(to_string(i), 1 + (gpus.size() > 9));
				if (gpus[i].supported_functions.gpu_utilization) {
					out += ' ';
					if (b_columns > 1) {
					out += gpu_meters[i](safeVal(gpus[i].gpu_percent, "gpu-totals"s).back())
						+ Theme::g("cpu").at(clamp(safeVal(gpus[i].gpu_percent, "gpu-totals"s).back(), 0ll, 100ll));
					}
					out += rjust(to_string(safeVal(gpus[i].gpu_percent, "gpu-totals"s).back()), 3) + Theme::c("main_fg") + '%';
					if (b_columns == 1)
						out += ' ';
				}
				if (gpus[i].supported_functions.mem_used and gpus[i].supported_functions.mem_total and b_columns > 1) {
					out += ' ' + Theme::c("inactive_fg") + graph_bg * 5 + Mv::l(5) + Theme::g("used").at(safeVal(gpus[i].gpu_percent, "gpu-vram-totals"s).back())
						+ gpu_mem_graphs[i](safeVal(gpus[i].gpu_percent, "gpu-vram-totals"s), data_same or redraw);
				}
				if (gpus[i].supported_functions.mem_used) {
						out += Theme::c("main_fg")
						+ rjust(floating_humanizer(gpus[i].mem_used, true), 5);
				}
				if (gpus[i].supported_functions.mem_total) {
						out += Theme::c("inactive_fg") + '/' + Theme::c("main_fg") + ljust(floating_humanizer(gpus[i].mem_total, true), 4);
				}
				if (show_temps and gpus[i].supported_functions.temp_info) {
					const auto [temp, unit] = celsius_to(gpus[i].temp.back(), temp_scale);
					out += ' ';
					if (b_columns > 1)
						out += Theme::c("inactive_fg") + graph_bg * 5 + Mv::l(5) + Theme::g("temp").at(clamp(gpus[i].temp.back() * 100 / gpus[i].temp_max, 0ll, 100ll))
							+ gpu_temp_graphs[i](gpus[i].temp, data_same or redraw);
					else out += Theme::g("temp").at(clamp(gpus[i].temp.back() * 100 / gpus[i].temp_max, 0ll, 100ll));
					out += rjust(to_string(temp), 3) + Theme::c("main_fg") + unit;
				}
				if (gpus[i].supported_functions.pwr_usage) {
					out += ' ' + Theme::g("cached").at(clamp(safeVal(gpus[i].gpu_percent, "gpu-pwr-totals"s).back(), 0ll, 100ll))
						+ fmt::format("{:>4.{}f}", gpus[i].pwr_usage / 1000.0, gpus[i].pwr_usage < 10'000 ? 2 : gpus[i].pwr_usage < 100'000 ? 1 : 0) + Theme::c("main_fg") + 'W';
				}

				if (cy > b_height - 1) break;
			}
		}
	#endif

		redraw = false;
		return out + Fx::reset;
	}

}

#ifdef GPU_SUPPORT
namespace Gpu {
	int width_p = 100, height_p = 32;
	int min_width = 41, min_height = 8;
	int width = 41, total_height;
	vector<int> x_vec = {}, y_vec = {}, b_height_vec = {};
	int b_width;
	vector<int> b_x_vec = {}, b_y_vec = {};
	vector<bool> redraw = {};
	int shown = 0;
	int count = 0;
	vector<int> shown_panels = {};
	int graph_up_height;
	vector<Draw::Graph> graph_upper_vec = {}, graph_lower_vec = {};
	vector<Draw::Graph> temp_graph_vec = {};
	vector<Draw::Graph> mem_used_graph_vec = {}, mem_util_graph_vec = {};
	vector<Draw::Meter> gpu_meter_vec = {};
	vector<Draw::Meter> pwr_meter_vec = {};
	vector<Draw::Meter> enc_meter_vec = {};
	vector<string> box = {};
#ifdef __APPLE__
	//? Apple Silicon dashboard (interior-only redesign) elements, sized lazily per gpu
	vector<Draw::Graph> apple_spark_vec = {}, apple_trend_vec = {}, apple_pwr_graph_vec = {};
	vector<Draw::Meter> apple_util_meter_vec = {}, apple_pwr_meter_vec = {}, apple_vram_meter_vec = {}, apple_temp_meter_vec = {};
#endif

#ifdef __APPLE__
	//? Apple Silicon GPU dashboard. The generic layout (nested stats sub-frame + vram sub-box)
	//? wastes most of the band on Apple, where vram has a single usable row and there is no
	//? enc/dec or PCIe. Draw straight into the band interior with the SoC box's design language:
	//? left instrument cluster (capped meters, fixed value column), right utilization trend panel.
	string draw_apple(const gpu_info& gpu, unsigned long index, bool force_redraw, bool data_same) {
		auto& x = x_vec[index];
		auto& y = y_vec[index];
		if (force_redraw) redraw[index] = true;

		auto tty_mode = Config::getB("tty_mode");
		auto& temp_scale = Config::getS("temp_scale");
		const bool show_temps = gpu.supported_functions.temp_info and Config::getB("check_temp") and not gpu.temp.empty();
		const string graph_symbol = (tty_mode ? "tty"s : Config::getS("graph_symbol_gpu"));
		const auto& graph_bg = Symbols::graph_symbols.at((graph_symbol == "default" ? Config::getS("graph_symbol") + "_up" : graph_symbol + "_up")).at(6);
		string out;
		out.reserve(width * b_height_vec[index]);

		const int height = b_height_vec[index] + 2;  //? calcSizes leaves the band's interior height here
		const int inner_w = max(1, width - 2);
		const int bottom = y + height - 2;           //? last interior row we may draw on
		auto wfmt = [](double w) { return fmt::format("{:.{}f}", w, (w < 100.0 ? 1 : 0)); };

		const auto& util_hist = safeVal(gpu.gpu_percent, "gpu-totals"s);
		const auto& pwr_hist = safeVal(gpu.gpu_percent, "gpu-pwr-totals"s);
		const long long util = util_hist.empty() ? 0 : util_hist.back();

		//? Same bar-cap idiom as the SoC box: meters stop growing so the value column stays
		//? close to its bar, and the leftover right half becomes a history panel instead.
		const int comp_meter_w = clamp(inner_w - 24, 10, max(46, inner_w * 9 / 20 - 36));
		const int val_col_end = comp_meter_w + 12;   //? offset from x+1 to the end of the "  NNN" value column
		const int hdr_w = 8;                         //? fixed visible width of "GPU 100%"
		const int spark_w = clamp(val_col_end - hdr_w - 12, 8, 46);
		const int left_panel_w = min(inner_w, max(val_col_end + 24, 68));
		const bool show_trend_panel = inner_w - left_panel_w >= 34 and height >= 8;
		const int trend_panel_x = x + 1 + left_panel_w + 2;
		const int trend_panel_w = show_trend_panel ? inner_w - left_panel_w - 2 : 0;
		const int trend_panel_h = show_trend_panel ? clamp(height - 3, 2, 8) : 0;
		const int pwr_graph_w = val_col_end;  //? power-history strip under the instruments
		const int pwr_graph_h = clamp(bottom - y - 6, 0, 2);  //? 0 = no room below the four instruments

		if (apple_util_meter_vec.size() <= index) {
			apple_spark_vec.resize(index + 1); apple_trend_vec.resize(index + 1); apple_pwr_graph_vec.resize(index + 1);
			apple_util_meter_vec.resize(index + 1); apple_pwr_meter_vec.resize(index + 1);
			apple_vram_meter_vec.resize(index + 1); apple_temp_meter_vec.resize(index + 1);
		}

		if (redraw[index]) {
			out += box[index];
			apple_spark_vec[index] = Draw::Graph{spark_w, 1, "cpu", util_hist, graph_symbol, false, true};
			if (show_trend_panel)
				apple_trend_vec[index] = Draw::Graph{trend_panel_w, trend_panel_h, "cpu", util_hist, graph_symbol, false, true};
			apple_util_meter_vec[index] = Draw::Meter{comp_meter_w, "cpu"};
			apple_pwr_meter_vec[index]  = Draw::Meter{comp_meter_w, "cached"};
			apple_vram_meter_vec[index] = Draw::Meter{comp_meter_w, "used"};
			apple_temp_meter_vec[index] = Draw::Meter{comp_meter_w, "temp"};
			if (gpu.supported_functions.pwr_usage and pwr_graph_h > 0)
				apple_pwr_graph_vec[index] = Draw::Graph{pwr_graph_w, pwr_graph_h, "cached", pwr_hist, graph_symbol, false, false, 100};
		}

		int ry = y + 1;

		//? Header: bold hero utilization, compact sparkline, right-aligned clock speed.
		if (ry <= bottom) {
			const string hero = "GPU " + to_string(util);
			out += Mv::to(ry, x + 1) + Fx::ub + Fx::b + Theme::c("title") + hero + Fx::ub + Theme::c("main_fg") + "%"
				+ string(max(0, hdr_w + 2 - (int)hero.size() - 1), ' ');
			out += Mv::to(ry, x + 1 + hdr_w + 2) + apple_spark_vec[index](util_hist, data_same or redraw[index]);
			if (gpu.supported_functions.gpu_clock)
				out += Mv::to(ry, x + 1 + val_col_end - 8) + Theme::c("graph_text")
					+ rjust(to_string(gpu.gpu_clock_speed) + " MHz", 8) + Theme::c("main_fg");
			ry++;
		}

		//? Instrument rows: bar + value column, dim context after the column where useful.
		auto comp_row = [&](const string& label, int pct, const string& val, const string& unit, Draw::Meter& m, const string& suffix = "") {
			if (ry > bottom) return;
			out += Mv::to(ry, x + 1) + Theme::c("main_fg") + Fx::b + label + Fx::ub + " "
				+ m(pct) + " " + Theme::c("title") + rjust(val, 5) + Theme::c("main_fg") + unit;
			if (not suffix.empty()) out += Theme::c("graph_text") + suffix + Theme::c("main_fg");
			ry++;
		};

		comp_row("Util ", (int)clamp(util, 0ll, 100ll), to_string(util), "%", apple_util_meter_vec[index]);
		if (gpu.supported_functions.pwr_usage) {
			const int ppct = pwr_hist.empty() ? 0 : (int)clamp(pwr_hist.back(), 0ll, 100ll);
			const string cap = gpu.pwr_max_usage > 0 ? " / " + to_string((int)round(gpu.pwr_max_usage / 1000.0)) + "W" : "";
			comp_row("Power", ppct, wfmt(gpu.pwr_usage / 1000.0), "W", apple_pwr_meter_vec[index], ljust(cap, 8));
		}
		if (gpu.supported_functions.mem_used and gpu.supported_functions.mem_total and gpu.mem_total > 0) {
			const auto& vram_hist = safeVal(gpu.gpu_percent, "gpu-vram-totals"s);
			const int vpct = vram_hist.empty() ? 0 : (int)clamp(vram_hist.back(), 0ll, 100ll);
			comp_row("VRAM ", vpct, to_string(vpct), "%", apple_vram_meter_vec[index],
				ljust("  " + floating_humanizer(gpu.mem_used) + " / " + floating_humanizer(gpu.mem_total), 24));
		}
		if (show_temps) {
			const auto [temp, unit] = celsius_to(gpu.temp.back(), temp_scale);
			const int tpct = (int)clamp(gpu.temp.back() * 100 / max(1ll, gpu.temp_max), 0ll, 100ll);
			comp_row("Temp ", tpct, to_string(temp), unit, apple_temp_meter_vec[index]);
		}

		//? Power-history strip: the band inherits the cpu box height, so tall layouts leave dead
		//? rows under the four instruments - spend them on pwr% history (thermal/battery context).
		if (gpu.supported_functions.pwr_usage and pwr_graph_h > 0 and ry <= bottom - pwr_graph_h) {
			const int gy = bottom - pwr_graph_h + 1;
			out += Mv::to(gy - 1, x + 1) + Theme::c("graph_text") + "Power history" + Theme::c("main_fg");
			for (int gr = 0; gr < pwr_graph_h; ++gr)
				out += Mv::to(gy + gr, x + 1) + Theme::c("inactive_fg") + graph_bg * pwr_graph_w;
			bool has_pwr = false;
			for (const auto v : pwr_hist) {
				if (v > 0) {
					has_pwr = true;
					break;
				}
			}
			if (has_pwr)
				out += Mv::to(gy, x + 1) + apple_pwr_graph_vec[index](pwr_hist, data_same or redraw[index]);
		}

		//? Right half: utilization history on the fixed 0-100 scale, titled with the chip name.
		if (show_trend_panel) {
			for (int rr = 0; rr <= bottom - y - 1; ++rr)
				out += Mv::to(y + 1 + rr, trend_panel_x) + string((size_t)trend_panel_w, ' ');

			string name = Config::getS(std::string("custom_gpu_name") + (char)(shown_panels[index] + '0'));
			if (name.empty()) name = gpu_names[shown_panels[index]];
			long long window_peak = 0;
			for (const auto v : util_hist) window_peak = max(window_peak, v);
			const string peak = "peak " + to_string(window_peak) + "%";
			out += Mv::to(y + 1, trend_panel_x) + Theme::c("title") + Fx::b
				+ uresize(name, (size_t)max(1, trend_panel_w - (int)peak.size() - 2)) + Fx::ub
				+ Theme::c("graph_text") + "  " + peak;
			for (int gr = 0; gr < trend_panel_h; ++gr)
				out += Mv::to(y + 2 + gr, trend_panel_x) + Theme::c("inactive_fg") + graph_bg * trend_panel_w;
			bool has_util = false;
			for (const auto v : util_hist) {
				if (v > 0) {
					has_util = true;
					break;
				}
			}
			if (has_util)
				out += Mv::to(y + 2, trend_panel_x) + apple_trend_vec[index](util_hist, data_same or redraw[index]);
		}

		redraw[index] = false;
		return out + Fx::reset;
	}
#endif

    string draw(const gpu_info& gpu, unsigned long index, bool force_redraw, bool data_same) {
		if (Runner::stopping) return "";
#ifdef __APPLE__
		//? Apple Silicon gets a purpose-built dashboard; the nested-sub-frame layout below is
		//? shaped around NVIDIA/Intel feature sets (enc/dec, PCIe, multi-row vram).
		return draw_apple(gpu, index, force_redraw, data_same);
#endif

		auto& b_x = b_x_vec[index];
		auto& b_y = b_y_vec[index];
		auto& x = x_vec[index];
		auto& y = y_vec[index];

		auto& graph_upper = graph_upper_vec[index];
		auto& graph_lower = graph_lower_vec[index];
		auto& temp_graph = temp_graph_vec[index];
		auto& mem_used_graph = mem_used_graph_vec[index];
		auto& mem_util_graph = mem_util_graph_vec[index];
		auto& gpu_meter = gpu_meter_vec[index];
		auto& pwr_meter = pwr_meter_vec[index];
		auto& enc_meter = enc_meter_vec[index];

		if (force_redraw) redraw[index] = true;
        bool show_temps = gpu.supported_functions.temp_info and (Config::getB("check_temp"));
        auto tty_mode = Config::getB("tty_mode");
		auto& temp_scale = Config::getS("temp_scale");
		auto& graph_symbol = (tty_mode ? "tty" : Config::getS("graph_symbol_gpu"));
		auto& graph_bg = Symbols::graph_symbols.at((graph_symbol == "default" ? Config::getS("graph_symbol") + "_up" : graph_symbol + "_up")).at(6);
        auto single_graph = !Config::getB("gpu_mirror_graph");
		string out;
		int height = gpu_b_height_offsets[index] + 4;
		out.reserve(width * height);

		//* Redraw elements not needed to be updated every cycle
		if (redraw[index]) {
			out += box[index];

			graph_up_height = single_graph ? b_height_vec[index] : (b_height_vec[index] + 1) / 2;
			int graph_low_height = single_graph ? 0 : b_height_vec[index] - graph_up_height;

			if (gpu.supported_functions.gpu_utilization) {
				graph_upper = Draw::Graph{x + width - b_width - 3, graph_up_height, "cpu", safeVal(gpu.gpu_percent, "gpu-totals"s), graph_symbol, false, true}; // TODO cpu -> gpu
            	if (not single_graph) {
                	graph_lower = Draw::Graph{
                    	x + width - b_width - 3,
                    	graph_low_height, "cpu",
                    	safeVal(gpu.gpu_percent, "gpu-totals"s),
                    	graph_symbol,
                    	Config::getB("cpu_invert_lower"), true
                	};
            	}
				gpu_meter = Draw::Meter{b_width - (show_temps ? 25 : 12), "cpu"};
			}
			if (gpu.supported_functions.temp_info)
				temp_graph = Draw::Graph{6, 1, "temp", gpu.temp, graph_symbol, false, false, gpu.temp_max, -23};
			if (gpu.supported_functions.pwr_usage)
				pwr_meter = Draw::Meter{b_width - (gpu.supported_functions.pwr_state and gpu.pwr_state != 32 ? 25 : 12), "cached"};
			if (gpu.supported_functions.mem_utilization)
				mem_util_graph = Draw::Graph{b_width/2 - 1, 2, "free", gpu.mem_utilization_percent, graph_symbol, 0, 0, 100, 4}; // offset so the graph isn't empty at 0-5% utilization
			if (gpu.supported_functions.mem_used and gpu.supported_functions.mem_total)
				mem_used_graph = Draw::Graph{b_width/2 - 2, 2 + 2*(gpu.supported_functions.mem_utilization), "used", safeVal(gpu.gpu_percent, "gpu-vram-totals"s), graph_symbol};
			if (gpu.supported_functions.encoder_utilization)
				enc_meter = Draw::Meter{b_width/2 - 10, "cpu"};
		}


		//* General GPU info
		int rows_used = 1;
		//? Gpu graph, meter & clock speed
		if (gpu.supported_functions.gpu_utilization) {
			out += Fx::ub + Mv::to(y + rows_used, x + 1) + graph_upper(safeVal(gpu.gpu_percent, "gpu-totals"s), (data_same or redraw[index]));
			if (not single_graph)
				out += Mv::to(y + rows_used + graph_up_height, x + 1) + graph_lower(safeVal(gpu.gpu_percent, "gpu-totals"s), (data_same or redraw[index]));

			out += Mv::to(b_y + rows_used, b_x + 1) + Theme::c("main_fg") + Fx::b + "GPU " + gpu_meter(safeVal(gpu.gpu_percent, "gpu-totals"s).back())
				+ Theme::g("cpu").at(clamp(safeVal(gpu.gpu_percent, "gpu-totals"s).back(), 0ll, 100ll)) + rjust(to_string(safeVal(gpu.gpu_percent, "gpu-totals"s).back()), 5) + Theme::c("main_fg") + '%';

			//? Temperature graph, I assume the device supports utilization if it supports temperature
			if (show_temps) {
				const auto [temp, unit] = celsius_to(gpu.temp.back(), temp_scale);
				out += ' ' + Theme::c("inactive_fg") + graph_bg * 6 + Mv::l(6) + Theme::g("temp").at(clamp(gpu.temp.back() * 100 / gpu.temp_max, 0ll, 100ll))
					+ temp_graph(gpu.temp, data_same or redraw[index]);
				out += rjust(to_string(temp), 4) + Theme::c("main_fg") + unit;
			}
			out += Theme::c("div_line") + Symbols::v_line;
			rows_used++;
		}

		if (gpu.supported_functions.gpu_clock) {
			string clock_speed_string = to_string(gpu.gpu_clock_speed);
			out += Mv::to(b_y, b_x + b_width - 12) + Theme::c("div_line") + Symbols::h_line*(5-clock_speed_string.size())
				+ Symbols::title_left + Fx::b + Theme::c("title") + clock_speed_string + " MHz" + Fx::ub + Theme::c("div_line") + Symbols::title_right;
		}

		//? Power usage meter, power state
		if (gpu.supported_functions.pwr_usage) {
			out += Mv::to(b_y + rows_used, b_x + 1) + Theme::c("main_fg") + Fx::b + "PWR " + pwr_meter(safeVal(gpu.gpu_percent, "gpu-pwr-totals"s).back())
				+ Theme::g("cached").at(clamp(safeVal(gpu.gpu_percent, "gpu-pwr-totals"s).back(), 0ll, 100ll))
				+ fmt::format("{:>5.{}f}", gpu.pwr_usage / 1000.0, gpu.pwr_usage < 10'000 ? 2 : gpu.pwr_usage < 100'000 ? 1 : 0) + Theme::c("main_fg") + 'W';
			if (gpu.supported_functions.pwr_state and gpu.pwr_state != 32) // NVML_PSTATE_UNKNOWN; unsupported or non-nvidia card
				out += std::string(" P-state: ") + (gpu.pwr_state > 9 ? "" : " ") + 'P' + Theme::g("cached").at(clamp(gpu.pwr_state, 0ll, 100ll)) + to_string(gpu.pwr_state);
			rows_used++;
		}

		//? Encode and Decode meters
		bool drawnEncDec = gpu.supported_functions.encoder_utilization and gpu.supported_functions.decoder_utilization;
		if (drawnEncDec) {
			out += Mv::to(b_y + rows_used, b_x +1) + Theme::c("main_fg") + Fx::b + "ENC " + enc_meter(gpu.encoder_utilization)
				+ Theme::g("cpu").at(clamp(gpu.encoder_utilization, 0ll, 100ll)) + rjust(to_string(gpu.encoder_utilization), 4) + Theme::c("main_fg") + '%'
				+ Theme::c("div_line") + Symbols::v_line + Theme::c("main_fg") + Fx::b + "DEC " + enc_meter(gpu.decoder_utilization)
				+ Theme::g("cpu").at(clamp(gpu.decoder_utilization, 0ll, 100ll)) + rjust(to_string(gpu.decoder_utilization), 4) + Theme::c("main_fg") + '%';
			rows_used++;
		}

		if (gpu.supported_functions.mem_total or gpu.supported_functions.mem_used) {
			out += Mv::to(b_y + rows_used, b_x);
			if (gpu.supported_functions.mem_total and gpu.supported_functions.mem_used) {
				string used_memory_string = floating_humanizer(gpu.mem_used);

				auto offset = (gpu.supported_functions.mem_total or gpu.supported_functions.mem_used)
					* (1 + 2*(gpu.supported_functions.mem_total and gpu.supported_functions.mem_used) + 2*gpu.supported_functions.mem_utilization);

				//? Used graph, memory section header, total vram
				out += Theme::c("div_line") + Symbols::div_left + Symbols::h_line + Symbols::title_left + Fx::b + Theme::c("title") + "vram" + Theme::c("div_line") + Fx::ub + Symbols::title_right
					+  Symbols::h_line*(b_width/2-8) + Symbols::div_up + Mv::d(offset)+Mv::l(1) + Symbols::div_down + Mv::l(1)+Mv::u(1) + (Symbols::v_line + Mv::l(1)+Mv::u(1))*(offset-1) + Symbols::div_up
					+  Symbols::h_line + Theme::c("title") + "Used:" + Theme::c("div_line")
					+  Symbols::h_line*(b_width/2+b_width%2-9-used_memory_string.size()) + Theme::c("title") + used_memory_string + Theme::c("div_line") + Symbols::h_line + Symbols::div_right
					+  Mv::d(1) + Mv::l(b_width/2-1) + mem_used_graph(safeVal(gpu.gpu_percent, "gpu-vram-totals"s), (data_same or redraw[index]))
					+  Mv::l(b_width-3) + Mv::u(1+2*gpu.supported_functions.mem_utilization) + Theme::c("main_fg") + Fx::b + "Total:" + rjust(floating_humanizer(gpu.mem_total), b_width/2-9) + Fx::ub
					+  Mv::r(3) + rjust(to_string(safeVal(gpu.gpu_percent, "gpu-vram-totals"s).back()), 3) + '%';

				//? Memory utilization
				if (gpu.supported_functions.mem_utilization)
					out += Mv::l(b_width/2+6) + Mv::d(1) + Theme::c("div_line") + Symbols::div_left+Symbols::h_line + Theme::c("title") + "Utilization:" + Theme::c("div_line") + Symbols::h_line*(b_width/2-14) + Symbols::div_right
						+  Mv::l(b_width/2)   + Mv::d(1) + mem_util_graph(gpu.mem_utilization_percent, (data_same or redraw[index]))
						+  Mv::l(b_width/2-1) + Mv::u(1) + rjust(to_string(gpu.mem_utilization_percent.back()), 3) + '%';

				//? Memory clock speed
				if (gpu.supported_functions.mem_clock) {
					string clock_speed_string = to_string(gpu.mem_clock_speed);
					out += Mv::to(b_y + rows_used, b_x + b_width/2 - 11) + Theme::c("div_line") + Symbols::h_line*(5-clock_speed_string.size())
						+ Symbols::title_left + Fx::b + Theme::c("title") + clock_speed_string + " MHz" + Fx::ub + Theme::c("div_line") + Symbols::title_right;
				}
			} else {
				out += Theme::c("main_fg") + Mv::r(1);
				if (gpu.supported_functions.mem_total)
					out += "VRAM total:" + rjust(floating_humanizer(gpu.mem_total), b_width/(1 + gpu.supported_functions.mem_clock)-14);
				else out += "VRAM usage:" + rjust(floating_humanizer(gpu.mem_used), b_width/(1 + gpu.supported_functions.mem_clock)-14);

				if (gpu.supported_functions.mem_clock)
					out += "   VRAM clock:" + rjust(to_string(gpu.mem_clock_speed) + " MHz", b_width/2-13);
			}
		}

		//? Processes section header
		//out += Mv::to(b_y+8, b_x) + Theme::c("div_line") + Symbols::div_left + Symbols::h_line + Symbols::title_left + Theme::c("main_fg") + Fx::b + "gpu-proc" + Fx::ub + Theme::c("div_line")
		//	+ Symbols::title_right + Symbols::h_line*(b_width/2-12) + Symbols::div_down + Symbols::h_line*(b_width/2-2) + Symbols::div_right;

		//? PCIe link throughput
		if (gpu.supported_functions.pcie_txrx and Config::getB("nvml_measure_pcie_speeds")) {
			string tx_string = floating_humanizer(gpu.pcie_tx, 0, 1, 0, 1);
			string rx_string = floating_humanizer(gpu.pcie_rx, 0, 1, 0, 1);
			out += Mv::to(b_y + b_height_vec[index] - 1, b_x+2) + Theme::c("div_line")
				+ Symbols::title_left_down + Theme::c("title") + Fx::b + "TX:" + Fx::ub + Theme::c("div_line") + Symbols::title_right_down + Symbols::h_line*(b_width/2-9-tx_string.size())
				+ Symbols::title_left_down + Theme::c("title") + Fx::b + tx_string + Fx::ub + Theme::c("div_line") + Symbols::title_right_down + (gpu.supported_functions.mem_total and gpu.supported_functions.mem_used ? Symbols::div_down : Symbols::h_line)
				+ Symbols::title_left_down + Theme::c("title") + Fx::b + "RX:" + Fx::ub + Theme::c("div_line") + Symbols::title_right_down + Symbols::h_line*(b_width/2+b_width%2-9-rx_string.size())
				+ Symbols::title_left_down + Theme::c("title") + Fx::b + rx_string + Fx::ub + Theme::c("div_line") + Symbols::title_right_down + Symbols::round_right_down;
		}

		redraw[index] = false;
		return out + Fx::reset;
	}

}
#endif

#ifdef GPU_SUPPORT
namespace Soc {
	int width_p = 100, height_p = 16;
	int min_width = 40, min_height = 8;
	int width = 0, height = 0, total_height = 0;
	int x = 1, y = 1, b_x = 1, b_y = 1, b_width = 0, b_height = 0;
	bool shown = false, redraw = true;
	string box;

	Draw::Graph trend_graph;
	Draw::Graph trend_panel_graph;
	Draw::Meter wall_meter;
	Draw::Meter cpu_meter, gpu_meter, ane_meter, dram_meter;  //? component bars, each auto-ranged to its own peak
	Draw::Meter panel_mem_meter, panel_press_meter;  //? trend-panel memory cluster (soc shown without the mem box)
	soc_info current_soc;
	long long graph_max = 0;  //? Running full-scale for the trend sparkline, in deciwatts (auto-scaled like the Net box)
	double peak_shared = 10.0;  //? single shared full-scale (watts) for all component bars: grow fast, decay slow

	//* Maintain the SoC power trend-graph history from the shared Cpu:: telemetry globals
	auto collect(bool no_update) -> soc_info& {
		if (Runner::stopping or no_update) return current_soc;
		const double w = Cpu::soc_power_watts;
		current_soc.available = (w > 0.0 or Cpu::cpu_power_watts > 0.0);
		current_soc.soc_power.push_back((long long)round(max(0.0, w) * 10.0));  // deciwatts
		const size_t cap = (size_t)max(2 * width, 2 * min_width);
		while (current_soc.soc_power.size() > cap) current_soc.soc_power.pop_front();
		return current_soc;
	}

	string draw(const soc_info& soc, bool force_redraw, bool data_same) {
		if (Runner::stopping) return "";
		if (force_redraw) redraw = true;

		auto tty_mode = Config::getB("tty_mode");
		const string graph_symbol = (tty_mode ? "tty"s : Config::getS("graph_symbol_cpu"));
		const auto& graph_bg = Symbols::graph_symbols.at((graph_symbol == "default" ? Config::getS("graph_symbol") + "_up" : graph_symbol + "_up")).at(6);
		string out;
		out.reserve(width * height);

		const int inner_w = max(1, width - 2);
		const int bottom = y + height - 2;   // last interior row we may draw on
		const bool tty = Config::getB("tty_mode");
		const string up = tty ? "^" : "↑";
		auto wfmt = [](double w) { return fmt::format("{:.{}f}", w, (w < 100.0 ? 1 : 0)); };

		//? All four component bars share ONE fixed full-scale so bar *length* means real headroom: the
		//? old observed-peak scale pegged whichever component was at its own recent max (a 25W CPU read
		//? as 100% while the package can pull far more). 60W matches the Max-die per-component budget
		//? used for the GPU box's power cap; bars still compare across components at a glance.
		peak_shared = 60.0;
		auto comp_pct = [&](double w) { return (int)clamp((long long)llround(w * 100.0 / peak_shared), 0ll, 100ll); };

		//? Auto-scale the total-power sparkline to the observed peak (floor 10W) with hysteresis, a la the Net box.
		{
			const long long floor_dw = 100;  // 10 W minimum full-scale so idle power isn't a full sparkline
			long long window_max = floor_dw;
			for (const auto v : soc.soc_power) window_max = max(window_max, v);
			if (window_max > graph_max or (graph_max > floor_dw and window_max < graph_max / 2)) {
				graph_max = max(floor_dw, window_max);
				redraw = true;
			}
		}

		const string soc_val = wfmt(Cpu::soc_power_watts);
		const string soc_lbl = "SoC " + soc_val + "W";
		//? Fixed visible width of "SoC NN.NW" (max 9). Pinning it keeps the watt value, the gap, and the
		//? trend graph from jittering or leaving a stale trailing glyph when the value narrows between frames.
		const int hdr_w = 9;
		//? Cap the bars so the watt value stays close to its label (no 150-col eye-travel) and so bar length,
		//? on the shared scale, actually ranks the components. Wall shares the component width + value column.
		//? Past ~160 cols the cap grows with the terminal so cluster and trend panel keep a fixed
		//? split instead of dumping every extra column into a dead middle.
		const int comp_meter_w = clamp(inner_w - 22, 10, max(46, inner_w * 9 / 20 - 23));
		const int wall_meter_w = comp_meter_w;
		const int val_col_end  = comp_meter_w + 12;  //? offset from x+1 to the right edge of the "NN.NW" value column
		const string peak_lbl  = up + wfmt(graph_max / 10.0) + "W";   //? trend full-scale readout
		const int spark_w = clamp(val_col_end - hdr_w - 12, 8, 46);
		const int left_panel_w = min(inner_w, max(val_col_end + 11, 68));
		const bool show_trend_panel = inner_w - left_panel_w >= 34 and height >= 10;
		//? Without the mem box on screen (Research) the panel carries a two-row memory cluster below the
		//? graph; with it (Media) those rows would be redundant, so the graph takes the space instead.
		const bool panel_mem = show_trend_panel and not Mem::shown;
		const int panel_ctx_rows = panel_mem ? 3 : 1;  //? rows under the graph: [Mem, Press,] budget
		const int trend_panel_x = x + 1 + left_panel_w + 2;
		const int trend_panel_w = show_trend_panel ? inner_w - left_panel_w - 2 : 0;
		const int trend_panel_h = show_trend_panel ? clamp(height - 3 - panel_ctx_rows, 2, 7) : 0;
		const int panel_meter_w = clamp(trend_panel_w - 30, 8, comp_meter_w);

		if (redraw) {
			out += box;
			trend_graph = Draw::Graph{spark_w, 1, "cpu", soc.soc_power, graph_symbol, false, true, graph_max};
			if (show_trend_panel)
				trend_panel_graph = Draw::Graph{trend_panel_w, trend_panel_h, "cpu", soc.soc_power, graph_symbol, false, true, graph_max};
			cpu_meter  = Draw::Meter{comp_meter_w, "cpu"};
			gpu_meter  = Draw::Meter{comp_meter_w, "cpu"};
			ane_meter  = Draw::Meter{comp_meter_w, "cached"};
			dram_meter = Draw::Meter{comp_meter_w, "cached"};
			wall_meter = Draw::Meter{wall_meter_w, "temp"};
			if (panel_mem) {
				panel_mem_meter   = Draw::Meter{panel_meter_w, "used"};
				panel_press_meter = Draw::Meter{panel_meter_w, "temp"};
			}
		}

		int ry = y + 1;

		//? Header: bold hero total, a compact trend sparkline, and a right-aligned full-scale readout
		//? whose "W" lines up with the component value column below.
		if (ry <= bottom) {
			out += Mv::to(ry, x + 1) + Fx::ub + Fx::b + Theme::c("title") + "SoC " + soc_val + Fx::ub + Theme::c("main_fg") + "W"
				+ string(max(0, hdr_w + 2 - (int)soc_lbl.size()), ' ');
			out += Mv::to(ry, x + 1 + hdr_w + 2) + trend_graph(soc.soc_power, data_same or redraw);
			const int peak_vis = (int)peak_lbl.size() - (tty ? 0 : 2);  // "↑" is 3 bytes / 1 column
			out += Mv::to(ry, x + 1 + val_col_end - peak_vis) + Theme::c("graph_text") + peak_lbl + Theme::c("main_fg");
			ry++;
		}

		//? Wide Research/Media layouts leave the right half of the SoC band empty once meters are capped.
		//? Spend that space on history and budget context instead of stretching the bars back into dead canvas.
		if (show_trend_panel) {
			for (int rr = 0; rr <= bottom - y - 1; ++rr)
				out += Mv::to(y + 1 + rr, trend_panel_x) + string((size_t)trend_panel_w, ' ');

			const string peak = "peak " + wfmt(graph_max / 10.0) + "W";
			out += Mv::to(y + 1, trend_panel_x) + Theme::c("title") + Fx::b + "SoC trend" + Fx::ub;
			if ((int)ulen(peak) + 11 < trend_panel_w)
				out += Theme::c("graph_text") + "  " + peak;
			for (int gr = 0; gr < trend_panel_h; ++gr)
				out += Mv::to(y + 2 + gr, trend_panel_x) + Theme::c("inactive_fg") + graph_bg * trend_panel_w;
			bool has_trend = false;
			for (const auto v : soc.soc_power) {
				if (v > 0) {
					has_trend = true;
					break;
				}
			}
			if (has_trend)
				out += Mv::to(y + 2, trend_panel_x) + trend_panel_graph(soc.soc_power, data_same or redraw);

			int sr = y + 2 + trend_panel_h;
			//? Memory cluster: unified memory matters to layouts that run without the mem box (Research).
			//? Used = active+wired; Press = wired+compressed share of RAM (the macOS memory-pressure signal).
			if (panel_mem and sr + 1 <= bottom) {
				if (Cpu::mem_pressure_pct >= 0 and Cpu::mem_used_bytes >= 0) {
					const uint64_t total = max((uint64_t)1, Mem::get_totalMem());
					const int used_pct = (int)clamp((long long)llround((double)Cpu::mem_used_bytes * 100.0 / (double)total), 0ll, 100ll);
					string used_str = floating_humanizer((uint64_t)Cpu::mem_used_bytes);
					if (trend_panel_w >= 56) used_str += " / " + floating_humanizer(total);
					out += Mv::to(sr++, trend_panel_x) + Theme::c("main_fg") + Fx::b + "Mem  " + Fx::ub + " "
						+ panel_mem_meter(used_pct) + " " + Theme::c("title") + rjust(to_string(used_pct), 3) + Theme::c("main_fg") + "%  "
						+ Theme::c("graph_text") + used_str + Theme::c("main_fg");
					out += Mv::to(sr++, trend_panel_x) + Theme::c("main_fg") + Fx::b + "Press" + Fx::ub + " "
						+ panel_press_meter(Cpu::mem_pressure_pct) + " " + Theme::c("title") + rjust(to_string(Cpu::mem_pressure_pct), 3) + Theme::c("main_fg") + "%";
				} else {
					out += Mv::to(sr++, trend_panel_x) + Theme::c("graph_text") + uresize("Mem sampling…", (size_t)trend_panel_w) + Theme::c("main_fg");
					sr++;
				}
			}
			if (sr <= bottom) {
				string budget;
				if (Cpu::adapter_max_watts > 0 and Cpu::wall_power_watts > 0.0)
					budget = "Headroom " + wfmt(max(0.0, (double)Cpu::adapter_max_watts - Cpu::wall_power_watts)) + "W";
				if (std::abs(Cpu::battery_power_watts) >= 0.1) {
					const bool chg = Cpu::battery_power_watts > 0.0;
					if (not budget.empty()) budget += "  ";
					budget += "Batt " + string(chg ? "+" : "-") + wfmt(std::abs(Cpu::battery_power_watts)) + "W";
				}
				if (budget.empty()) budget = "Adapter telemetry idle";
				out += Mv::to(sr, trend_panel_x) + Theme::c("graph_text") + uresize(budget, (size_t)trend_panel_w);
			}
		}

		//? Component power bars on one shared scale; the watt value sits in a fixed column right of each bar.
		auto comp_row = [&](const string& name, double w, Draw::Meter& m) {
			if (ry > bottom) return;
			out += Mv::to(ry, x + 1) + Theme::c("main_fg") + Fx::b + name + Fx::ub + " "
				+ m(comp_pct(w)) + " " + Theme::c("title") + rjust(wfmt(w), 5) + Theme::c("main_fg") + "W";
			ry++;
		};
		comp_row("CPU ", Cpu::cpu_power_watts,  cpu_meter);
		comp_row("GPU ", Cpu::gpu_power_watts,  gpu_meter);
		comp_row("ANE ", Cpu::ane_power_watts,  ane_meter);
		comp_row("DRAM", Cpu::dram_power_watts, dram_meter);

		//? Blank separator before the system-power line, when there is room to spare.
		if (ry < bottom) ry++;

		//? Whole-machine wall power vs the connected adapter's rating.
		if (ry <= bottom and Cpu::wall_power_watts > 0.0) {
			const int cap = Cpu::adapter_max_watts > 0 ? Cpu::adapter_max_watts : 100;
			const int pct = (int)clamp((long long)round(Cpu::wall_power_watts * 100.0 / cap), 0ll, 100ll);
			out += Mv::to(ry, x + 1) + Theme::c("main_fg") + Fx::b + "Wall " + Fx::ub + wall_meter(pct) + " "
				+ Theme::c("title") + rjust(wfmt(Cpu::wall_power_watts), 5) + Theme::c("main_fg") + "W";
			if (Cpu::adapter_max_watts > 0)
				out += Theme::c("graph_text") + " / " + to_string(Cpu::adapter_max_watts) + "W" + Theme::c("main_fg");
			ry++;
		}

		//? Battery flow (+charging / -discharging) and thermal pressure state.
		if (ry <= bottom) {
			string row;
			if (std::abs(Cpu::battery_power_watts) >= 0.1) {
				const bool chg = Cpu::battery_power_watts > 0.0;
				row += Theme::c("main_fg") + Fx::b + "Batt " + Fx::ub
					+ Theme::g(chg ? "free" : "available").at(60)  //? charging reads green, draining reads amber
					+ (chg ? "+" : "-") + wfmt(std::abs(Cpu::battery_power_watts)) + Theme::c("main_fg") + "W    ";
			}
			//? Thermal pressure - severity as glyph weight and color (CVD-safe).
			{
				string tname, tcol, tgly;
				switch (Cpu::thermal_pressure) {
					case 0: tname = "Nominal";  tcol = Theme::c("main_fg");       tgly = tty ? "v" : "▿"; break;
					case 1: tname = "Fair";     tcol = Theme::g("cached").at(55); tgly = tty ? "^" : "▴"; break;
					case 2: tname = "Serious";  tcol = Theme::g("temp").at(80);   tgly = tty ? "!" : "▲"; break;
					case 3: tname = "Critical"; tcol = Theme::g("temp").at(100);  tgly = tty ? "!!" : "⚠"; break;
					default: tname = "Unknown"; tcol = Theme::c("inactive_fg");   tgly = "?"; break;
				}
				row += Theme::c("main_fg") + Fx::b + "Thermal " + Fx::ub + tcol + Fx::b + tgly + " " + tname + Fx::ub + Theme::c("main_fg");
			}
			out += Mv::to(ry, x + 1) + Fx::ub + " " + row;
			ry++;
		}

		redraw = false;
		return out + Fx::reset;
	}
}
#endif

namespace Docker {
#ifdef __APPLE__
	int width_p = 100, height_p = 16;
	int min_width = 40, min_height = 8;
	int width = 0, height = 0, total_height = 0;
	int x = 1, y = 1, b_x = 1, b_y = 1, b_width = 0, b_height = 0;
	bool shown = false, redraw = true;
	string box;

	string draw(const docker_info& dock, bool force_redraw, [[maybe_unused]] bool data_same) {
		if (Runner::stopping) return "";
		if (force_redraw) redraw = true;
		string out;
		out.reserve(width * height);

		const int inner_w = max(1, width - 2);
		const int inner_h = max(1, height - 2);

		if (redraw) out += box;

		//? Blank the interior (rows scroll/shrink as the container set changes)
		for (int r = 0; r < inner_h; ++r)
			out += Mv::to(y + 1 + r, x + 1) + Fx::ub + string((size_t)inner_w, ' ');

		//? Non-table states: still warming up, daemon unreachable, or nothing running
		if (not dock.available or dock.containers.empty()) {
			string msg;
			if (not dock.available and dock.error.empty()) msg = "Querying Docker…";
			else if (not dock.available) msg = dock.error;
			else msg = "No running containers";
			const int row = y + 1 + inner_h / 2;
			const int col = x + 1 + max(0, (inner_w - (int)Tools::ulen(msg)) / 2);
			out += Mv::to(row, col) + Theme::c("graph_text") + msg + Theme::c("main_fg");
			//? Daemon-down: say what to do about it, not just that it happened
			if (not dock.available and not dock.error.empty() and row + 1 <= y + inner_h) {
				const string hint = "start Docker Desktop or check DOCKER_HOST — the panel populates on its own";
				const int hcol = x + 1 + max(0, (inner_w - (int)Tools::ulen(hint)) / 2);
				out += Mv::to(row + 1, hcol) + Theme::c("graph_text") + Tools::uresize(hint, (size_t)inner_w) + Theme::c("main_fg");
			}
			redraw = false;
			return out + Fx::reset;
		}

		const bool tty = Config::getB("tty_mode");

		//? Truncate to width with a trailing ellipsis (… / ~ in TTY) only when the text is actually
		//? clipped; otherwise left-justify so every column keeps a hard right edge.
		auto clip = [&](const string& s, int w) -> string {
			if (w <= 0) return "";
			if ((int)Tools::ulen(s) <= w) return Tools::ljust(s, w);
			return Tools::uresize(s, (size_t)(w - 1)) + (tty ? "~" : "…");
		};

		//? Compress the raw docker status into one tight token: running -> uptime ("29h", "2d", "<1s");
		//? stopped -> the lowercased state word ("exited", "created", "paused").
		auto status_short = [&](const auto& c) -> string {
			string s = c.status;
			if (s.empty()) return c.running ? "up" : "down";
			if (auto p = s.find(" ("); p != string::npos) s.erase(p);   //? drop " (healthy)" etc.
			if (not c.running) {
				string w = s.substr(0, s.find(' '));
				for (auto& ch : w) if (ch >= 'A' and ch <= 'Z') ch += 32;
				return w;
			}
			if (s.rfind("Up ", 0) == 0) s.erase(0, 3);
			string u;
			if      (s.find("month") != string::npos) u = "mo";
			else if (s.find("week")  != string::npos) u = "w";
			else if (s.find("day")   != string::npos) u = "d";
			else if (s.find("hour")  != string::npos) u = "h";
			else if (s.find("min")   != string::npos) u = "m";
			else if (s.find("sec")   != string::npos) u = "s";
			if (u.empty()) return "up";
			string num;
			for (char ch : s) { if (ch >= '0' and ch <= '9') num += ch; else if (not num.empty()) break; }
			if (num.empty()) num = (s.find("ess than") != string::npos) ? "<1" : "1";
			return num + u;
		};

		//? Column widths. Names/images get generous caps so they stop truncating; MEM stays a tight grid;
		//? STATUS (uptime/state) is right-anchored to the border on wide boxes so the table has a real right edge.
		const bool show_img = inner_w >= 80;
		const int name_w = clamp(inner_w * 3 / 10, 14, 48);
		const int img_w  = show_img ? clamp(inner_w / 3, 16, 56) : 0;
		const int cpu_w  = 8;
		int mem_w = max(10, inner_w - 2 - name_w - img_w - (cpu_w + 1));   //? MEM takes the rest by default
		//? Carve a right-anchored STATUS column only when there's slack to spare *and* MEM keeps its 3-field
		//? grid (>=24), so narrow boxes never mangle the MEM token just to make room for uptime.
		const int want_status  = clamp(inner_w / 9, 10, 18);
		const bool show_status = (mem_w - (want_status + 1)) >= 24;
		const int status_w     = show_status ? want_status : 0;
		if (show_status) mem_w = min(mem_w - (status_w + 1), 34);   //? cap so MEM doesn't sprawl; slack becomes the STATUS gutter
		mem_w = max(10, mem_w);

		//? Header
		{
			string h = Theme::c("title") + Fx::b + "  " + Tools::ljust("NAME", name_w);
			if (show_img) h += Tools::ljust("IMAGE", img_w);
			h += Tools::rjust("CPU%", cpu_w) + " " + Tools::ljust("MEM", mem_w);
			out += Mv::to(y + 1, x + 1) + h + Fx::ub + Theme::c("main_fg");
			if (show_status)
				out += Mv::to(y + 1, x + 1 + inner_w - status_w) + Theme::c("title") + Fx::b + Tools::rjust("STATUS", status_w) + Fx::ub + Theme::c("main_fg");
		}

		//? One row per container, clipped to the band height with a "+N more" tail
		const int rows_avail = inner_h - 1;  // header consumes one
		const int n = (int)dock.containers.size();
		const bool clipped = n > rows_avail;
		const int show_n = clipped ? max(0, rows_avail - 1) : n;

		for (int i = 0; i < show_n; ++i) {
			const auto& c = dock.containers[i];
			//? Discrete state glyph + distinct gradient base color (so state survives a mono glance and
			//? 16-color TTY, where two points on one gradient would collide): ● healthy, ◐ starting, ! unhealthy, ○ stopped.
			string gly, gcol;
			if (not c.running)                { gly = tty ? "o" : "○"; gcol = Theme::c("inactive_fg"); }
			else if (c.health == "unhealthy") { gly = "!";            gcol = Theme::g("used").at(95); }
			else if (c.health == "starting")  { gly = tty ? "+" : "◐"; gcol = Theme::g("available").at(55); }
			else                              { gly = tty ? "*" : "●"; gcol = Theme::g("free").at(95); }

			//? Justify only plain text (ulen counts no ANSI escapes); colors are wrapped around it.
			string row = gcol + gly + " " + Theme::c("main_fg") + clip(c.name, name_w - 1) + " ";
			if (show_img)
				row += Theme::c("graph_text") + clip(c.image, img_w - 1) + " ";

			if (c.has_stats) {
				const long long cg = clamp((long long)llround(c.cpu_percent), 0ll, 100ll);
				row += Theme::g("cpu").at(cg) + Tools::rjust(fmt::format("{:.1f}", c.cpu_percent) + "%", cpu_w) + " ";
				//? MEM as a 3-field grid (used / limit  (pct%)) sharing fixed sub-columns when there's room,
				//? falling back to a compact blob in narrow boxes; built as plain text, clamped, colored once.
				string mem;
				if (mem_w >= 24) {
					const string used = Tools::floating_humanizer((uint64_t)c.mem_used);
					const string lim  = c.mem_limit > 0 ? Tools::floating_humanizer((uint64_t)c.mem_limit) : (tty ? "-" : "—");
					mem = Tools::rjust(used, 8) + "/" + Tools::ljust(lim, 8) + " "
						+ Tools::rjust(fmt::format("({:.0f}%)", c.mem_percent), 6);
				}
				else {
					mem = Tools::floating_humanizer((uint64_t)c.mem_used);
					if (c.mem_limit > 0) mem += "/" + Tools::floating_humanizer((uint64_t)c.mem_limit);
					mem += fmt::format(" ({:.0f}%)", c.mem_percent);
				}
				row += Theme::c("main_fg") + Tools::uresize(mem, (size_t)mem_w) + Theme::c("main_fg");
			}
			else {
				row += Theme::c("inactive_fg") + Tools::rjust("-", cpu_w) + " -" + Theme::c("main_fg");
			}
			out += Mv::to(y + 2 + i, x + 1) + Fx::ub + row;
			if (show_status) {
				string st = status_short(c);
				if ((int)Tools::ulen(st) > status_w) st = Tools::uresize(st, (size_t)status_w);
				out += Mv::to(y + 2 + i, x + 1 + inner_w - status_w) + Theme::c("graph_text") + Tools::rjust(st, status_w) + Theme::c("main_fg");
			}
		}
		if (clipped) {
			const int more = n - show_n;
			out += Mv::to(y + 2 + show_n, x + 1) + Theme::c("graph_text") + Fx::b
				+ "  +" + to_string(more) + " more container" + (more == 1 ? "" : "s") + Fx::ub + Theme::c("main_fg");
		}

		redraw = false;
		return out + Fx::reset;
	}
#endif
}

namespace Vu {
#ifdef __APPLE__
	int width_p = 100, height_p = 14;
	int min_width = 70, min_height = 11;
	int width = 0, height = 0, total_height = 0;
	int x = 1, y = 1, b_x = 1, b_y = 1, b_width = 0, b_height = 0;
	bool shown = false, redraw = true;
	string box;

	Draw::Graph lufs_graph;
	Draw::Meter bar_meter;
	//? draw-side realtime state: dBFS peak-hold ticks and the clip LED latch
	double hold_l = -99.0, hold_r = -99.0;
	uint64_t hold_ms_l = 0, hold_ms_r = 0, led_ms = 0, prev_ms = 0;
	long long led_clips = 0;
	bool was_available = false;
	//? goniometer phosphor trail (last 3 collect snapshots; older ones render dim) + autogain
	std::deque<vector<std::pair<float, float>>> gonio_trail;
	double gonio_pk = 0.0;

	string draw(const vu_info& vu, bool force_redraw, bool data_same) {
		if (Runner::stopping) return "";
		if (force_redraw) redraw = true;
		//? The tap needs a few frames to start delivering - graphs/meters are only built on
		//? redraw frames, so an availability flip must force one or they stay uninitialized
		if (vu.available != was_available) { was_available = vu.available; redraw = true; }
		const bool tty = Config::getB("tty_mode");
		const string graph_symbol = (tty ? "tty"s : Config::getS("graph_symbol_cpu"));
		string out;
		out.reserve(width * height);

		const int inner_w = max(1, width - 2);
		const int inner_h = max(1, height - 2);
		const uint64_t now = time_ms();
		const double dt = prev_ms == 0 ? 0.0 : min(1000ull, now - prev_ms) / 1000.0;
		prev_ms = now;

		if (redraw) out += box;

		//? Interior blanks every frame - the cadence is fast and everything moves, so no dirty tracking
		for (int r = 0; r < inner_h; ++r)
			out += Mv::to(y + 1 + r, x + 1) + Fx::ub + string((size_t)inner_w, ' ');

		if (not vu.available) {
			const string msg = not vu.status_msg.empty() ? vu.status_msg : "Listening for system audio…";
			const int row = y + 1 + inner_h / 2;
			out += Mv::to(row, x + 1 + max(0, (inner_w - (int)ulen(msg)) / 2))
				+ Theme::c("graph_text") + uresize(msg, (size_t)inner_w) + Theme::c("main_fg");
			redraw = false;
			return out + Fx::reset;
		}

		//? ---- layout: instrument cluster left, LUFS trend panel middle, goniometer right ----
		const int MW = clamp(inner_w * 2 / 5, 34, 52);
		const int MN = MW - 4;                            //? needle track span
		const int CLW = MW + 10;
		const int GR = inner_h - 1;                       //? gonio rows (y+2 .. y+inner_h)
		const int GC = min({2 * GR, 56, inner_w - CLW - 2 - 20});
		const bool show_gonio = not tty and GC >= 20;
		const int px0 = x + 1 + CLW + 2;
		const int pw = inner_w - CLW - 2 - (show_gonio ? GC + 2 : 0);
		const int gx0 = x + 1 + inner_w - GC;
		const int gw = max(8, pw - 6);
		const int gh = inner_h - 2;

		//? cluster rows spread into the extra height when the band grows past its 12-row minimum
		const int spare = max(0, inner_h - 12);
		const int gap_hdr = spare / 3;
		const int rem = spare - gap_hdr;
		const int row_scale = y + 2 + gap_hdr;
		const int row_bars = row_scale + 5 + 1 + (rem - rem / 2);
		const int row_corr = row_bars + 2 + 1 + rem / 2;
		const int row_lufs = row_corr + 1;

		if (redraw) {
			lufs_graph = Draw::Graph{gw, gh, "cpu", vu.lufs_hist, graph_symbol};
			bar_meter = Draw::Meter{MN - 8, "cpu"};
		}

		//? VU faceplate mapping: needle deflection is linear in voltage (10^(db/20)),
		//? exactly like the real meter face; 0 VU sits at -14 dBFS (streaming alignment)
		auto vu_pos = [](double dbfs) -> double {
			const double v = std::pow(10.0, clamp(dbfs + 14.0, -20.0, 3.0) / 20.0);
			return (v - 0.1) / (std::pow(10.0, 3.0 / 20.0) - 0.1);
		};
		const int red0 = (int)lround(vu_pos(-14.0) * (MN - 1));   //? 0 VU column

		//? header: output device + rate and the tap's real callback size, clips at the right edge
		{
			string hdr = vu.device_name;
			if (vu.sample_rate > 0)
				hdr += fmt::format("  {:.1f}kHz · tap {} ≈{:.1f}ms", vu.sample_rate / 1000.0, vu.buffer_frames,
					vu.buffer_frames * 1000.0 / vu.sample_rate);
			out += Mv::to(y + 1, x + 2) + Theme::c("graph_text") + uresize(hdr, (size_t)max(1, CLW - 10));
			const string clips = "clips " + to_string(vu.clip_count);
			out += Mv::to(y + 1, x + 2 + CLW - (int)clips.size())
				+ (vu.clip_count > 0 ? Theme::g("temp").at(90) : Theme::c("inactive_fg")) + clips;
		}

		//? scale ticks row (shared by both needles), red zone from 0 VU up
		{
			static const array<std::pair<double, string>, 8> ticks{{
				{-20, "20"}, {-10, "10"}, {-7, "7"}, {-5, "5"}, {-3, "3"}, {-1, "1"}, {0, "0"}, {3, "+3"}}};
			string txt(MN, ' ');
			string hot(MN, '0');
			for (const auto& [db, lbl] : ticks) {
				const int c = clamp((int)lround(vu_pos(db - 14.0) * (MN - 1)) - (int)lbl.size() / 2, 0, MN - (int)lbl.size());
				for (size_t k = 0; k < lbl.size(); k++) { txt[c + k] = lbl[k]; hot[c + k] = db >= 0 ? '1' : '0'; }
			}
			out += Mv::to(row_scale, x + 4);
			string cur;
			for (int j = 0; j < MN; j++) {
				const string col = hot[j] == '1' ? Theme::g("temp").at(90) : Theme::c("graph_text");
				if (col != cur) { out += col; cur = col; }
				out += txt[j];
			}
		}

		//? clip LED: latches bright for 2 s after the collector's clip counter advances
		if (vu.clip_count > led_clips) { led_clips = vu.clip_count; led_ms = now; }
		const bool led_on = led_ms != 0 and now - led_ms < 2000;

		//? one analog needle: dim faceplate track, bright needle ray + foot, readout on the base row
		auto needle = [&](int row, const string& lbl, double dbfs, bool led) {
			const double pos = vu_pos(dbfs);
			const int tip = clamp((int)lround(pos * (MN - 1)), 0, MN - 1);
			const int center = MN / 2;
			const int foot = clamp((tip + center) / 2, 1, MN - 2);
			const string ncol = Theme::g("cpu").at((long long)clamp(pos * 100.0, 0.0, 100.0));
			out += Mv::to(row, x + 2) + Theme::c("title") + Fx::b + ljust(lbl, 2) + Fx::ub;
			string cur;
			for (int j = 0; j < MN; j++) {
				string col, gly;
				if (j == tip) {
					col = ncol;
					gly = tip > center + 1 ? (tty ? "/"s : "╱"s) : tip < center - 1 ? (tty ? "\\"s : "╲"s) : (tty ? "|"s : "│"s);
				} else {
					col = j >= red0 ? Theme::g("temp").at(60) : Theme::c("inactive_fg");
					gly = tty ? "-"s : "╌"s;
				}
				if (col != cur) { out += col; cur = col; }
				out += gly;
			}
			out += " " + (led ? Theme::g("temp").at(100) + (tty ? "*"s : "●"s)
				: Theme::c("inactive_fg") + (tty ? "o"s : "○"s));
			out += Mv::to(row + 1, x + 4) + Theme::c("inactive_fg") + (tty ? "\\"s : "╰"s);
			for (int j = 1; j < MN - 1; j++)
				out += j == foot ? ncol + (tty ? "@"s : "●"s) + Theme::c("inactive_fg") : (tty ? "-"s : "─"s);
			out += (tty ? "/"s : "╯"s);
			out += " " + ncol + rjust(dbfs <= -59.0 ? "--"s : fmt::format("{:.1f}", dbfs), 6) + Theme::c("main_fg");
		};
		needle(row_scale + 1, "L", vu.vu_l_db, led_on);
		needle(row_scale + 3, "R", vu.vu_r_db, led_on);

		//? dBFS bars: current 100 ms block peak, with a peak-hold tick (1.5 s hold, 18 dB/s fall)
		auto bar = [&](int row, const string& lbl, double peak_db, double& hold, uint64_t& hold_ms) {
			if (peak_db >= hold) { hold = peak_db; hold_ms = now; }
			else if (now - hold_ms > 1500) hold = max(peak_db, hold - 18.0 * dt);
			const int pct = (int)clamp((peak_db + 60.0) / 60.0 * 100.0, 0.0, 100.0);
			const int hold_pct = (int)clamp((hold + 60.0) / 60.0 * 100.0, 0.0, 100.0);
			out += Mv::to(row, x + 2) + Theme::c("title") + Fx::b + ljust(lbl, 2) + Fx::ub + bar_meter(pct)
				+ Theme::c("title") + rjust(peak_db <= -59.0 ? "--"s : fmt::format("{:.1f}", peak_db), 6)
				+ Theme::c("graph_text") + " dBFS";
			const int hcol = (int)lround(hold_pct / 100.0 * (MN - 9));
			out += Mv::to(row, x + 4 + hcol) + Theme::c("main_fg") + (tty ? "|"s : "▏"s);
		};
		bar(row_bars, "L", vu.peak_l_db, hold_l, hold_ms_l);
		bar(row_bars + 1, "R", vu.peak_r_db, hold_r, hold_ms_r);

		//? correlation rail: -1..+1 with center detent; goes hot toward mono-incompatibility
		{
			const int RW = MN - 8;
			const int marker = clamp((int)lround((clamp(vu.corr, -1.0, 1.0) + 1.0) / 2.0 * (RW - 1)), 0, RW - 1);
			const string ccol = vu.corr < 0.0 ? Theme::g("temp").at(100)
				: vu.corr < 0.3 ? Theme::g("temp").at(60) : Theme::g("available").at(100);
			out += Mv::to(row_corr, x + 2) + Theme::c("graph_text") + "corr -1 " + Theme::c("inactive_fg");
			for (int j = 0; j < RW; j++)
				out += j == marker ? ccol + (tty ? "@"s : "●"s) + Theme::c("inactive_fg")
					: j == RW / 2 ? (tty ? "+"s : "┼"s) : (tty ? "-"s : "─"s);
			out += Theme::c("graph_text") + " +1 " + ccol + fmt::format("{:+.2f}", clamp(vu.corr, -1.0, 1.0));
		}

		//? loudness readout: momentary is the headline, colored against the -14 LUFS target band
		{
			const string mcol = vu.lufs_m > -12.0 ? Theme::g("temp").at(90)
				: vu.lufs_m >= -16.0 ? Theme::g("available").at(100) : Theme::c("graph_text");
			auto lfmt = [](double v) { return v <= -69.0 ? "  --"s : fmt::format("{:.1f}", v); };
			out += Mv::to(row_lufs, x + 2) + Theme::c("title") + Fx::b + "M " + mcol + lfmt(vu.lufs_m) + Fx::ub
				+ Theme::c("graph_text") + " LUFS   S " + Theme::c("main_fg") + lfmt(vu.lufs_s)
				+ Theme::c("graph_text") + "   target -14";
		}

		//? LUFS trend panel: short-term history on a fixed -60..0 scale with the target on the axis
		if (pw >= 14) {
			out += Mv::to(y + 1, px0) + Theme::c("title") + Fx::b + "LUFS" + Fx::ub
				+ Theme::c("graph_text") + " short-term trend";
			out += Mv::to(y + 2, px0) + lufs_graph(vu.lufs_hist, redraw or data_same);
			const int ax = px0 + gw + 1;
			if (ax + 3 <= x + 1 + inner_w) {
				out += Mv::to(y + 2, ax) + Theme::c("graph_text") + "0";
				out += Mv::to(y + 2 + (int)lround(14.0 / 60.0 * (gh - 1)), ax) + Theme::c("proc_misc") + "-14";
				out += Mv::to(y + 2 + gh - 1, ax) + Theme::c("graph_text") + "-60";
			}
		}

		//? goniometer: mid/side scatter of raw sample pairs on a braille canvas - a vertical
		//? line is mono, a round cloud is wide, a tilt is channel imbalance. Autogain keeps
		//? post-system-volume levels visible; a 3-frame trail (older = dim) adds persistence.
		if (not data_same) {
			gonio_trail.push_back(vu.gonio);
			while (gonio_trail.size() > 3) gonio_trail.pop_front();
		}
		if (show_gonio) {
			out += Mv::to(y + 1, gx0) + Theme::c("graph_text") + "stereo field";
			double pk = 0.0;
			if (not gonio_trail.empty())
				for (const auto& [l, r] : gonio_trail.back())
					pk = max({pk, (double)std::abs(l), (double)std::abs(r)});
			gonio_pk = max(pk, gonio_pk * 0.85);
			const double gain = clamp(0.85 / max(gonio_pk, 1e-4), 1.0, 30.0);
			vector<vector<uint8_t>> cells_old((size_t)GR, vector<uint8_t>((size_t)GC, 0));
			vector<vector<uint8_t>> cells_new((size_t)GR, vector<uint8_t>((size_t)GC, 0));
			static constexpr uint8_t bit[4][2] = {{0x01, 0x08}, {0x02, 0x10}, {0x04, 0x20}, {0x40, 0x80}};
			for (size_t layer = 0; layer < gonio_trail.size(); layer++) {
				auto& cells = layer + 1 == gonio_trail.size() ? cells_new : cells_old;
				for (const auto& [l, r] : gonio_trail[layer]) {
					if (l == 0.0f and r == 0.0f) continue;
					const double mm = clamp((l + r) * 0.70710678 * gain, -1.0, 1.0);
					const double ss = clamp((l - r) * 0.70710678 * gain, -1.0, 1.0);
					const int dx = (int)lround((ss + 1.0) / 2.0 * (GC * 2 - 1));
					const int dy = (int)lround((1.0 - mm) / 2.0 * (GR * 4 - 1));
					cells[dy / 4][dx / 2] |= bit[dy % 4][dx % 2];
				}
			}
			const string dim = Theme::c("inactive_fg");
			const string bright = Theme::g("available").at(100);
			for (int rr = 0; rr < GR; rr++) {
				out += Mv::to(y + 2 + rr, gx0);
				string cur;
				for (int cc = 0; cc < GC; cc++) {
					const uint8_t v = cells_old[rr][cc] | cells_new[rr][cc];
					if (v == 0) { out += " "; continue; }
					const string& col = cells_new[rr][cc] != 0 ? bright : dim;
					if (col != cur) { out += col; cur = col; }
					out += (char)0xE2;
					out += (char)(0x80 | (((0x2800 + v) >> 6) & 0x3F));
					out += (char)(0x80 | (v & 0x3F));
				}
			}
		}

		redraw = false;
		return out + Fx::reset + Theme::c("main_fg");
	}
#endif
}

namespace Mem {
	int width_p = 45, height_p = 36;
	int min_width = 36, min_height = 10;
	int x = 1, y, width = 20, height;
	int mem_width, disks_width, divider, item_height, mem_size, mem_meter, graph_height, disk_meter;
	int disks_io_h = 0;
	int disks_io_half = 0;
	bool shown = true, redraw = true;
	string box;
	std::unordered_map<string, Draw::Meter> mem_meters;
	std::unordered_map<string, Draw::Graph> mem_graphs;
	std::unordered_map<string, Draw::Meter> disk_meters_used;
	std::unordered_map<string, Draw::Meter> disk_meters_free;
	std::unordered_map<string, Draw::Graph> io_graphs;
#ifdef __APPLE__
	//? Apple unified-memory column elements (composition-bar layout)
	Draw::Graph am_press_graph;
	std::unordered_map<string, Draw::Graph> am_spark_graphs;
	std::unordered_map<string, Draw::Meter> am_meters;
#endif

	string draw(const mem_info& mem, bool force_redraw, bool data_same) {
		if (Runner::stopping) return "";
		if (force_redraw) redraw = true;
		auto show_swap = Config::getB("show_swap");
		auto swap_disk = Config::getB("swap_disk");
		auto show_disks = Config::getB("show_disks");
		auto show_io_stat = Config::getB("show_io_stat");
		auto io_mode = Config::getB("io_mode");
		auto io_graph_combined = Config::getB("io_graph_combined");
		auto use_graphs = Config::getB("mem_graphs");
		auto tty_mode = Config::getB("tty_mode");
		auto& graph_symbol = (tty_mode ? "tty" : Config::getS("graph_symbol_mem"));
		auto& graph_bg = Symbols::graph_symbols.at((graph_symbol == "default" ? Config::getS("graph_symbol") + "_up" : graph_symbol + "_up")).at(6);
		auto totalMem = Mem::get_totalMem();
		string out;
		out.reserve(height * width);

		//* Redraw elements not needed to be updated every cycle
		if (redraw) {
			out += box;
			mem_meters.clear();
			mem_graphs.clear();
			disk_meters_free.clear();
			disk_meters_used.clear();
			io_graphs.clear();

			//? Mem graphs and meters
			for (const auto& name : mem_names) {
				//? (#11) "available" uses the neutral "cached" gradient: available≠free, so avoid the green "more=good" read.
				const string grad = (name == "available") ? "cached" : name;
				if (use_graphs)
					mem_graphs[name] = Draw::Graph{mem_meter, graph_height, grad, safeVal(mem.percent, name), graph_symbol};
				else
					mem_meters[name] = Draw::Meter{mem_meter, grad};
			}
			//? Memory pressure meter/graph (macOS) — "used" gradient so it runs green->red
			if (not safeVal(mem.percent, "pressure"s).empty()) {
				if (use_graphs)
					mem_graphs["pressure"] = Draw::Graph{mem_meter, graph_height, "used", safeVal(mem.percent, "pressure"s), graph_symbol};
				else
					mem_meters["pressure"] = Draw::Meter{mem_meter, "used"};
			}
			if (show_swap and has_swap) {
				for (const auto& name : swap_names) {
					if (use_graphs)
						mem_graphs[name] = Draw::Graph{mem_meter, graph_height, name.substr(5), safeVal(mem.percent, name), graph_symbol};
					else
						mem_meters[name] = Draw::Meter{mem_meter, name.substr(5)};
				}
			}

			//? Disk meters and io graphs
			if (show_disks) {
				if (show_io_stat or io_mode) {
					std::unordered_map<string, int> custom_speeds;
					int half_height = 0;
					if (io_mode) {
						disks_io_h = max((int)floor((double)(height - 2 - (disk_ios * 2)) / max(1, disk_ios)), (io_graph_combined ? 1 : 2));
						half_height = ceil((double)disks_io_h / 2);

						if (not Config::getS("io_graph_speeds").empty()) {
							auto split = ssplit(Config::getS("io_graph_speeds"));
							for (const auto& entry : split) {
								auto vals = ssplit(entry, ':');
								if (vals.size() == 2 and mem.disks.contains(vals.at(0)) and isint(vals.at(1)))
									try {
										custom_speeds[vals.at(0)] = std::stoi(vals.at(1));
									}
									catch (const std::out_of_range&) { continue; }
							}
						}
					}

					for (const auto& [name, disk] : mem.disks) {
						if (disk.io_read.empty()) continue;

						io_graphs[name + "_activity"] = Draw::Graph{disks_width - 6, 1, "available", disk.io_activity, graph_symbol};

						if (io_mode) {
							//? Create one combined graph for IO read/write if enabled
							long long speed = (custom_speeds.contains(name) ? custom_speeds.at(name) : 100) << 20;
							if (io_graph_combined) {
								deque<long long> combined(disk.io_read.size(), 0);
								rng::transform(disk.io_read, disk.io_write, combined.begin(), std::plus<long long>());
								io_graphs[name] = Draw::Graph{
									disks_width, disks_io_h, "available", combined,
									graph_symbol, false, true, speed};
							}
							else {
								io_graphs[name + "_read"] = Draw::Graph{
									disks_width, half_height, "free",
									disk.io_read, graph_symbol, false,
									true, speed};
								io_graphs[name + "_write"] = Draw::Graph{
									disks_width, disks_io_h - half_height,
									"used", disk.io_write, graph_symbol,
									true, true, speed};
							}
						}
					}
				}

				for (int i = 0; const auto& [name, ignored] : mem.disks) {
					if (i * 2 > height - 2) break;
					disk_meters_used[name] = Draw::Meter{disk_meter, "used"};
					if (cmp_less_equal(mem.disks.size() * 3, height - 1))
						disk_meters_free[name] = Draw::Meter{disk_meter, "free"};
				}

				out += Mv::to(y, x + width - 6) + Fx::ub + Theme::c("mem_box") + Symbols::title_left + (io_mode ? Fx::b : "") + Theme::c("hi_fg")
				+ 'i' + Theme::c("title") + 'o' + Fx::ub + Theme::c("mem_box") + Symbols::title_right;
				Input::mouse_mappings["i"] = {y, x + width - 5, 1, 2};
			}

		}

		//? Mem and swap
		int cx = 1, cy = 1;
		string divider = (graph_height > 0 ? Mv::l(2) + Theme::c("mem_box") + Symbols::div_left + Theme::c("div_line") + Symbols::h_line * (mem_width - 1)
						+ (show_disks ? "" : Theme::c("mem_box")) + Symbols::div_right + Mv::l(mem_width - 1) + Theme::c("main_fg") : "");
		string up = (graph_height >= 2 ? Mv::l(mem_width - 2) + Mv::u(graph_height - 1) : "");
		bool big_mem = mem_width > 21;

		out += Mv::to(y + 1, x + 2) + Theme::c("title") + Fx::b + "Total:" + rjust(floating_humanizer(totalMem), mem_width - 9) + Fx::ub + Theme::c("main_fg");
#ifdef __APPLE__
		//? Apple unified-memory layout: Used/Available/Cached/Free are all views of one pool, so a
		//? single composition bar shows where the RAM is, Pressure gets the history graph (the one
		//? trend that predicts trouble), and per-metric meter rows scale with whatever height the
		//? active preset gave the box - tall presets add per-metric trend rows, short ones shed
		//? the redundant tail (Cached/Free stay visible in the bar).
		if (not safeVal(mem.percent, "pressure"s).empty() and mem_width >= 34) {
			const int W = max(8, mem_width - 3);
			const long long v_used = safeVal(mem.stats, "used"s), v_cached = safeVal(mem.stats, "cached"s),
				v_free = safeVal(mem.stats, "free"s);
			const int rows_avail = height - 3;
			const int rem = rows_avail - 4;  //? bar + spacer + legend + pressure title
			int metric_h = clamp((rem - 2) / 4, 1, 3);
			int n_metrics = 4;
			int press_h = rem - n_metrics * metric_h;
			if (press_h < 1) { metric_h = 1; n_metrics = clamp(rem - 1, 0, 4); press_h = rem - n_metrics; }
			press_h = clamp(press_h, 1, 8);
			const int gap = max(0, rem - press_h - n_metrics * metric_h);
			const int meter_w = clamp(W - 25, 8, 80);
			const std::array<std::pair<string, string>, 4> metrics {{
				{"used"s, "Used"s}, {"available"s, "Available"s}, {"cached"s, "Cached"s}, {"free"s, "Free"s}}};

			if (redraw) {
				am_meters.clear(); am_spark_graphs.clear();
				for (const auto& [name, ignored] : metrics) {
					//? (#11) "available" keeps the neutral gradient: available != free
					const string grad = (name == "available") ? "available" : name;
					am_meters[name] = Draw::Meter{meter_w, grad};
					if (metric_h > 1)
						am_spark_graphs[name] = Draw::Graph{meter_w, metric_h - 1, grad, safeVal(mem.percent, name), graph_symbol};
				}
				am_press_graph = Draw::Graph{W, press_h, "used", safeVal(mem.percent, "pressure"s), graph_symbol};
			}

			int r = y + 2;
			int spare = gap;  //? surplus rows become breathing space between sections, not one hole
			auto breathe = [&] { if (spare > 0) { r++; spare--; } };

			//? Composition bar: glyph + color dual-coded (solid orange / medium yellow / light dim)
			int wu = (int)round((double)W * v_used / max(1.0, (double)totalMem));
			int wc = (int)round((double)W * v_cached / max(1.0, (double)totalMem));
			if (wu + wc > W) wc = W - wu;
			const int wf = max(0, W - wu - wc);
			out += Mv::to(r++, x + 2) + Theme::g("used").at(100) + "█"s * wu
				+ Theme::g("cached").at(100) + "▒"s * wc + Theme::c("inactive_fg") + "░"s * wf + Theme::c("main_fg");
			r++;  //? spacer: keep the legend glyphs clear of the bar above

			//? Legend, padded to W so shrinking values leave no stale glyphs
			{
				string legend; int vis = 0;
				auto seg = [&](const string& color, const string& gly, const string& lbl, long long v, bool first) {
					const string val = floating_humanizer(v, true);
					const string txt = (W >= 46 ? lbl + " " : "") + val;
					legend += (first ? "" : "  ") + color + gly + " " + Theme::c("main_fg") + txt;
					vis += (first ? 0 : 2) + 2 + (int)ulen(txt);
				};
				seg(Theme::g("used").at(100), "█", "Used", v_used, true);
				seg(Theme::g("cached").at(100), "▒", "Cached", v_cached, false);
				seg(Theme::c("inactive_fg"), "░", "Free", v_free, false);
				out += Mv::to(r++, x + 2) + legend + string(max(0, W - vis), ' ');
			}
			breathe();

			//? Pressure hero: level colors the readout, history below on the "used" gradient
			const long long ppct = clamp(safeVal(mem.percent, "pressure"s).back(), 0ll, 100ll);
			out += Mv::to(r++, x + 2) + Theme::c("main_fg") + Fx::b + "Pressure" + Fx::ub
				+ Theme::g("used").at(ppct) + rjust(to_string(ppct), 4) + Theme::c("main_fg") + "%"
				+ Theme::c("graph_text") + "  " + ljust(floating_humanizer(safeVal(mem.stats, "pressure"s)) + " wired+comp", W - 16) + Theme::c("main_fg");
			out += Mv::to(r, x + 2) + am_press_graph(safeVal(mem.percent, "pressure"s), redraw or data_same);
			r += press_h;
			breathe();

			//? Metric rows: SoC-idiom label + meter + value column, optional trend rows beneath
			for (int mi = 0; mi < n_metrics; ++mi) {
				if (mi > 0) breathe();
				const auto& [name, label] = metrics[mi];
				const long long pct = clamp(safeVal(mem.percent, name).back(), 0ll, 100ll);
				out += Mv::to(r++, x + 2) + Theme::c("main_fg") + Fx::b + ljust(label, 10) + Fx::ub
					+ Theme::c("title") + rjust(to_string(pct), 3) + Theme::c("main_fg") + "% "
					+ am_meters.at(name)(pct) + " " + Theme::c("title") + rjust(floating_humanizer(safeVal(mem.stats, name)), 9) + Theme::c("main_fg");
				if (metric_h > 1) {
					out += Mv::to(r, x + 2 + 15) + am_spark_graphs.at(name)(safeVal(mem.percent, name), redraw or data_same);
					r += metric_h - 1;
				}
			}
		} else {
#endif
		//? Memory pressure row (macOS): wired+compressed bytes on the right, % bar below, green->red
		if (not safeVal(mem.percent, "pressure"s).empty()) {
			const long long pct = safeVal(mem.percent, "pressure"s).back();
			const string humanized = floating_humanizer(safeVal(mem.stats, "pressure"s));
			const int p_offset = max(0, divider.empty() ? 9 - (int)humanized.size() : 0);
			const string graphics = (
				use_graphs and mem_graphs.contains("pressure") ? mem_graphs.at("pressure")(safeVal(mem.percent, "pressure"s), redraw or data_same)
				: mem_meters.contains("pressure") ? mem_meters.at("pressure")(pct)
				: "");
			if (mem_size > 2) {
				const string pct_str = to_string(pct) + "%";
				out += Mv::to(y+1+cy, x+1+cx) + divider + string(big_mem ? "Pressure" : "Press") + ":"
					+ Mv::to(y+1+cy, x+cx + mem_width - 2 - (int)humanized.size()) + (divider.empty() ? Mv::l(p_offset) + string(" ") * p_offset + humanized : trans(humanized));
				//? (#20) tall-graph layout: set the % on the value line just left of the value so row 2 is a clean sparkline
				if (graph_height >= 2 and mem_width - 3 - (int)humanized.size() - (int)pct_str.size() >= (big_mem ? 12 : 7))
					out += Mv::to(y+1+cy, x+cx + mem_width - 3 - (int)humanized.size() - (int)pct_str.size()) + Theme::c("title") + pct_str + Theme::c("main_fg")
						+ Mv::to(y+2+cy, x+cx) + graphics;
				else
					out += Mv::to(y+2+cy, x+cx + (graph_height >= 2 ? 0 : 1)) + graphics + up + rjust(pct_str, 4);
				cy += (graph_height == 0 ? 2 : graph_height + 1);
			}
			else {
				out += Mv::to(y+1+cy, x+1+cx) + ljust((mem_size > 1 ? "Press" : "P"), (mem_size > 1 ? 5 : 1)) + (graph_height >= 2 ? "" : " ")
					+ graphics + Theme::c("title") + rjust(to_string(pct) + "%", (mem_size > 1 ? 9 : 7));
				cy += (graph_height == 0 ? 1 : graph_height);
			}
		}
		vector<string> comb_names (mem_names.begin(), mem_names.end());
		if (show_swap and has_swap and not swap_disk) comb_names.insert(comb_names.end(), swap_names.begin(), swap_names.end());
		for (const auto& name : comb_names) {
			if (cy > height - 4) break;
			string title;
			if (name == "swap_used") {
				if (cy > height - 5) break;
				if (height - cy > 6) {
					if (graph_height > 0) out += Mv::to(y+1+cy, x+1+cx) + divider;
					cy += 1;
				}
				out += Mv::to(y+1+cy, x+1+cx) + Theme::c("title") + Fx::b + "Swap:" + rjust(floating_humanizer(safeVal(mem.stats, "swap_total"s)), mem_width - 8)
					+ Theme::c("main_fg") + Fx::ub;
				cy += 1;
				title = "Used";
			}
			else if (name == "swap_free")
				title = "Free";

			if (title.empty()) title = capitalize(name);
			const string humanized = floating_humanizer(safeVal(mem.stats, name));
			const int offset = max(0, divider.empty() ? 9 - (int)humanized.size() : 0);
			const string graphics = (
				use_graphs and mem_graphs.contains(name) ? mem_graphs.at(name)(safeVal(mem.percent, name), redraw or data_same)
				: mem_meters.contains(name) ? mem_meters.at(name)(safeVal(mem.percent, name).back())
				: "");
			if (mem_size > 2) {
				const string pct_str = to_string(safeVal(mem.percent, name).back()) + "%";
				out += Mv::to(y+1+cy, x+1+cx) + divider + title.substr(0, big_mem ? 10 : 5) + ":"
					+ Mv::to(y+1+cy, x+cx + mem_width - 2 - humanized.size()) + (divider.empty() ? Mv::l(offset) + string(" ") * offset + humanized : trans(humanized));
				//? (#20) tall-graph layout: set the % on the value line just left of the value so row 2 is a clean sparkline
				if (graph_height >= 2 and mem_width - 3 - (int)humanized.size() - (int)pct_str.size() >= (big_mem ? 12 : 7))
					out += Mv::to(y+1+cy, x+cx + mem_width - 3 - (int)humanized.size() - (int)pct_str.size()) + Theme::c("title") + pct_str + Theme::c("main_fg")
						+ Mv::to(y+2+cy, x+cx) + graphics;
				else
					out += Mv::to(y+2+cy, x+cx + (graph_height >= 2 ? 0 : 1)) + graphics + up + rjust(pct_str, 4);
				cy += (graph_height == 0 ? 2 : graph_height + 1);
			}
			else {
				out += Mv::to(y+1+cy, x+1+cx) + ljust(title, (mem_size > 1 ? 5 : 1)) + (graph_height >= 2 ? "" : " ")
					+ graphics + Theme::c("title") + rjust(humanized, (mem_size > 1 ? 9 : 7));
				cy += (graph_height == 0 ? 1 : graph_height);
			}
		}
		if (graph_height > 0 and cy < height - 2)
			out += Mv::to(y+1+cy, x+1+cx) + divider;
#ifdef __APPLE__
		}
#endif

		//? Disks
		if (show_disks) {
			const auto& disks = mem.disks;
			cx = mem_width; cy = 0;
			bool big_disk = disks_width >= 25;
			divider = Mv::l(1) + Theme::c("div_line") + Symbols::div_left + Symbols::h_line * disks_width + Theme::c("mem_box") + Fx::ub + Symbols::div_right + Mv::l(disks_width);
			const string hu_div = Theme::c("div_line") + Symbols::h_line + Theme::c("main_fg");
			if (io_mode) {
				for (const auto& mount : mem.disks_order) {
					if (not disks.contains(mount)) continue;
					if (cy > height - 3) break;
					const auto disk = safeVal(disks, mount);
					if (disk.io_read.empty()) continue;
					const string total = floating_humanizer(disk.total, not big_disk);
					out += Mv::to(y+1+cy, x+1+cx) + divider + Theme::c("title") + Fx::b + uresize(disk.name, disks_width - 8) + Mv::to(y+1+cy, x+cx + disks_width - total.size())
						+ trans(total) + Fx::ub;
					if (big_disk) {
						const string used_percent = to_string(disk.used_percent);
						out += Mv::to(y+1+cy, x+1+cx + round((double)disks_width / 2) - round((double)used_percent.size() / 2) - 1) + hu_div + used_percent + '%' + hu_div;
					}
					if (io_graphs.contains(mount + "_activity")) {
					out += Mv::to(y+2+cy++, x+1+cx) + (big_disk ? " IO% " : " IO   " + Mv::l(2)) + Theme::c("inactive_fg") + graph_bg * (disks_width - 6)
						+ Mv::l(disks_width - 6) + io_graphs.at(mount + "_activity")(disk.io_activity, redraw or data_same) + Theme::c("main_fg");
					}
					if (++cy > height - 3) break;
					if (io_graph_combined) {
						if (not io_graphs.contains(mount)) continue;
						auto comb_val = disk.io_read.back() + disk.io_write.back();
						const string humanized = (disk.io_write.back() > 0 ? "▼"s : ""s) + (disk.io_read.back() > 0 ? "▲"s : ""s)
												+ (comb_val > 0 ? Mv::r(1) + floating_humanizer(comb_val, true) : "RW");
						if (disks_io_h == 1) out += Mv::to(y+1+cy, x+1+cx) + string(5, ' ');
						out += Mv::to(y+1+cy, x+1+cx) + io_graphs.at(mount)({comb_val}, redraw or data_same)
							+ Mv::to(y+1+cy, x+1+cx) + Theme::c("main_fg") + humanized;
						cy += disks_io_h;
					}
					else {
						if (not io_graphs.contains(mount + "_read") or not io_graphs.contains(mount + "_write")) continue;
						const string human_read = (disk.io_read.back() > 0 ? "▲" + floating_humanizer(disk.io_read.back(), true) : "R");
						const string human_write = (disk.io_write.back() > 0 ? "▼" + floating_humanizer(disk.io_write.back(), true) : "W");
						if (disks_io_h <= 3) out += Mv::to(y+1+cy, x+1+cx) + string(5, ' ') + Mv::to(y+cy + disks_io_h, x+1+cx) + string(5, ' ');
						out += Mv::to(y+1+cy, x+1+cx) + io_graphs.at(mount + "_read")(disk.io_read, redraw or data_same) + Mv::l(disks_width)
							+ Mv::d(1) + io_graphs.at(mount + "_write")(disk.io_write, redraw or data_same)
							+ Mv::to(y+1+cy, x+1+cx) + human_read + Mv::to(y+cy + disks_io_h, x+1+cx) + human_write;
						cy += disks_io_h;
					}
				}
			}
			else {
				for (const auto& mount : mem.disks_order) {
					if (not disks.contains(mount)) continue;
					if (cy > height - 3) break;
					const auto disk = safeVal(disks, mount);
					if (disk.name.empty() or not disk_meters_used.contains(mount)) continue;
					auto comb_val = (not disk.io_read.empty() ? disk.io_read.back() + disk.io_write.back() : 0ll);
					const string human_io = (comb_val > 0 ? (disk.io_write.back() > 0 and big_disk ? "▼"s : ""s) + (disk.io_read.back() > 0 and big_disk ? "▲"s : ""s)
											+ floating_humanizer(comb_val, true) : "");
					const string human_total = floating_humanizer(disk.total, not big_disk);
					const string human_used = floating_humanizer(disk.used, not big_disk);
					const string human_free = floating_humanizer(disk.free, not big_disk);

					out += Mv::to(y+1+cy, x+1+cx) + divider + Theme::c("title") + Fx::b + uresize(disk.name, disks_width - 8) + Mv::to(y+1+cy, x+cx + disks_width - human_total.size())
						+ trans(human_total) + Fx::ub + Theme::c("main_fg");
					if (big_disk and not human_io.empty())
						out += Mv::to(y+1+cy, x+1+cx + round((double)disks_width / 2) - round((double)human_io.size() / 2) - 1) + hu_div + human_io + hu_div;
					if (++cy > height - 3) break;
					if (show_io_stat and io_graphs.contains(mount + "_activity")) {
						out += Mv::to(y+1+cy, x+1+cx) + (big_disk ? " IO% " : " IO   " + Mv::l(2)) + Theme::c("inactive_fg") + graph_bg * (disks_width - 6) + Theme::g("available").at(clamp(disk.io_activity.back(), 50ll, 100ll))
							+ Mv::l(disks_width - 6) + io_graphs.at(mount + "_activity")(disk.io_activity, redraw or data_same) + Theme::c("main_fg");
						if (not big_disk) out += Mv::to(y+1+cy, x+cx+1) + Theme::c("main_fg") + human_io;
						if (++cy > height - 3) break;
					}

					out += Mv::to(y+1+cy, x+1+cx) + (big_disk ? " Used:" + rjust(to_string(disk.used_percent) + '%', 4) : "U") + ' '
						+ disk_meters_used.at(mount)(disk.used_percent) + rjust(human_used, (big_disk ? 9 : 5));
					if (++cy > height - 3) break;

					if (disk_meters_free.contains(mount) and cmp_less_equal(disks.size() * 3 + (show_io_stat ? disk_ios : 0), height - 1)) {
						out += Mv::to(y+1+cy, x+1+cx) + (big_disk ? " Free:" + rjust(to_string(disk.free_percent) + '%', 4) : "F") + ' '
						+ disk_meters_free.at(mount)(disk.free_percent) + rjust(human_free, (big_disk ? 9 : 5));
						cy++;
						if (cmp_less_equal(disks.size() * 4 + (show_io_stat ? disk_ios : 0), height - 1)) cy++;
					}

				}
			}
			if (cy < height - 2) out += Mv::to(y+1+cy, x+1+cx) + divider;
		}

		redraw = false;
		return out + Fx::reset;
	}

}

namespace Net {
	int width_p = 45, height_p = 32;
	int min_width = 36, min_height = 6;
	int x = 1, y, width = 20, height;
	int b_x, b_y, b_width, b_height, d_graph_height, u_graph_height;
	bool shown = true, redraw = true;
	const int MAX_IFNAMSIZ = 15;
	string old_ip;
	std::unordered_map<string, Draw::Graph> graphs;
	string box;

	string draw(const net_info& net, bool force_redraw, bool data_same) {
		if (Runner::stopping) return "";
		if (force_redraw) redraw = true;
		auto net_sync = Config::getB("net_sync");
		auto net_auto = Config::getB("net_auto");
		auto tty_mode = Config::getB("tty_mode");
		auto swap_upload_download = Config::getB("swap_upload_download");
		auto& graph_symbol = (tty_mode ? "tty" : Config::getS("graph_symbol_net"));
		string ip_addr = (net.ipv4.empty() ? net.ipv6 : net.ipv4);
		if (old_ip != ip_addr) {
			old_ip = ip_addr;
			redraw = true;
		}
		string out;
		out.reserve(width * height);
		const string title_left = Theme::c("net_box") + Fx::ub + Symbols::title_left;
		const string title_right = Theme::c("net_box") + Fx::ub + Symbols::title_right;
		const int i_size = min((int)selected_iface.size(), MAX_IFNAMSIZ);
		const long long down_max = (net_auto ? safeVal(graph_max, "download"s) : ((long long)(Config::getI("net_download")) << 20) / 8);
		const long long up_max = (net_auto ? safeVal(graph_max, "upload"s) : ((long long)(Config::getI("net_upload")) << 20) / 8);

		//* Redraw elements not needed to be updated every cycle
		if (redraw) {
			out = box;
			//? Graphs
			graphs.clear();
			if (safeVal(net.bandwidth, "download"s).empty() or safeVal(net.bandwidth, "upload"s).empty())
				return out + Fx::reset;

			graphs["download"] = Draw::Graph{
				width - b_width - 2, u_graph_height, "download",
				net.bandwidth.at("download"), graph_symbol,
				swap_upload_download, true, down_max};
			graphs["upload"] = Draw::Graph{
				width - b_width - 2, d_graph_height, "upload",
				net.bandwidth.at("upload"), graph_symbol, !swap_upload_download, true, up_max};

			//? Interface selector and buttons

			out += Mv::to(y, x+width - i_size - 9) + title_left + Fx::b + Theme::c("hi_fg") + Symbols::left + "b " + Theme::c("title")
				+ uresize(selected_iface, MAX_IFNAMSIZ) + Theme::c("hi_fg") + " n" + Symbols::right + title_right
				+ Mv::to(y, x+width - i_size - 15) + title_left + Theme::c("hi_fg") + (safeVal(net.stat, "download"s).offset + safeVal(net.stat, "upload"s).offset > 0 ? Fx::b : "") + 'z'
				+ Theme::c("title") + "ero" + title_right;
			Input::mouse_mappings["b"] = {y, x+width - i_size - 8, 1, 3};
			Input::mouse_mappings["n"] = {y, x+width - 6, 1, 3};
			Input::mouse_mappings["z"] = {y, x+width - i_size - 14, 1, 4};
			if (width - i_size - 20 > 6) {
				out += Mv::to(y, x+width - i_size - 21) + title_left + Theme::c("hi_fg") + (net_auto ? Fx::b : "") + 'a' + Theme::c("title") + "uto" + title_right;
				Input::mouse_mappings["a"] = {y, x+width - i_size - 20, 1, 4};
			}
			if (width - i_size - 20 > 13) {
				out += Mv::to(y, x+width - i_size - 27) + title_left + Theme::c("title") + (net_sync ? Fx::b : "") + 's' + Theme::c("hi_fg")
					+ 'y' + Theme::c("title") + "nc" + title_right;
				Input::mouse_mappings["y"] = {y, x+width - i_size - 26, 1, 4};
			}
		}

		//? IP or device address
		if (not ip_addr.empty() and cmp_greater(width - i_size - 36, ip_addr.size())) {
			out += Mv::to(y, x + 8) + title_left + Theme::c("title") + Fx::b + ip_addr + title_right;
		}

		//? Graphs and stats
		for (const string dir : {"download", "upload"}) {
			//         |  upload  |  download  |
			// no swap |  bottom  |     top    |
			//  swap   |    top   |   bottom   |
			// XNOR operation (==)
			if ((not swap_upload_download and dir == "download") or (swap_upload_download and dir == "upload")) {
				out += Mv::to(y+1, x + 1);
			} else {
				out += Mv::to(y + u_graph_height + 1 + ((height * swap_upload_download) % 2), x + 1);
			}
			out += graphs.at(dir)(safeVal(net.bandwidth, dir), redraw or data_same or not net.connected)
				+ Mv::to(y+1 + (((dir == "upload") == (!swap_upload_download)) * (height - 3)), x + 1) + Fx::ub + Theme::c("graph_text")
				+ floating_humanizer((dir == "upload" ? up_max : down_max), true);
			const string speed = floating_humanizer(safeVal(net.stat, dir).speed, false, 0, false, true);
			const string speed_bits = (b_width >= 20 ? floating_humanizer(safeVal(net.stat, dir).speed, false, 0, true, true) : "");
			const string top = floating_humanizer(safeVal(net.stat, dir).top, false, 0, true, true);
			const string total = floating_humanizer(safeVal(net.stat, dir).total);
			const string symbol = (dir == "upload" ? "▲" : "▼");
			if ((swap_upload_download and dir == "upload") or (not swap_upload_download and dir == "download")) {
				// Top graph
				out += Mv::to(b_y+1, b_x+1) + Fx::ub + Theme::c("main_fg") + symbol + ' ' + ljust(speed, 10) + (b_width >= 20 ? rjust('(' + speed_bits + ')', 13) : "");
				if (b_height >= 8)
					out += Mv::to(b_y+2, b_x+1) + symbol + ' ' + "Top: " + rjust('(' + top, (b_width >= 20 ? 17 : 9)) + ')';
				if (b_height >= 6)
					out += Mv::to(b_y+2 + (b_height >= 8), b_x+1) + symbol + ' ' + "Total: " + rjust(total, (b_width >= 20 ? 16 : 8));
			} else {
				// Bottom graph
				out += Mv::to(b_y + b_height - (b_height / 2), b_x + 1) + Fx::ub + Theme::c("main_fg") + symbol + ' ' + ljust(speed, 10) + (b_width >= 20 ? rjust('(' + speed_bits + ')', 13) : "");
				if (b_height >= 8)
					out += Mv::to(b_y + b_height - (b_height / 2) + 1, b_x + 1) + symbol + ' ' + "Top: " + rjust('(' + top, (b_width >= 20 ? 17 : 9)) + ')';
				if (b_height >= 6)
					out += Mv::to(b_y + b_height - (b_height / 2) + 1 + (b_height >= 8), b_x + 1) + symbol + ' ' + "Total: " + rjust(total, (b_width >= 20 ? 16 : 8));
			}
		}

		redraw = false;
		return out + Fx::reset;
	}

}

namespace Proc {
	int width_p = 55, height_p = 68;
	int min_width = 44, min_height = 16;
	int x, y, width = 20, height;
	int start, selected, select_max;
	bool shown = true, redraw = true;
	int selected_pid = 0, selected_depth = 0;
	int scroll_pos;
	string selected_name;
	std::unordered_map<size_t, Draw::Graph> p_graphs;
	std::unordered_map<size_t, bool> p_wide_cmd;
	std::unordered_map<size_t, int> p_counters;
	int counter = 0;
	Draw::TextEdit filter;
	Draw::Graph detailed_cpu_graph;
	Draw::Graph detailed_mem_graph;
	int user_size, thread_size, prog_size, cmd_size, tree_size;
	int dgraph_x, dgraph_width, d_width, d_x, d_y;

	string box;

	int selection(const std::string_view cmd_key) {
		if ((Config::getB("follow_process") and not Config::getB("pause_proc_list"))) {
			Config::flip("follow_process");
			Config::set("followed_pid", 0);
			redraw = true;
		}
		auto start = Config::getI("proc_start");
		auto selected = Config::getI("proc_selected");
		auto last_selected = Config::getI("proc_last_selected");
		const int select_max = (Config::getB("show_detailed") ? (Config::getB("proc_banner_shown") ? Proc::select_max - 9 : Proc::select_max - 8) :
																(Config::getB("proc_banner_shown") ? Proc::select_max - 1 : Proc::select_max));
		auto vim_keys = Config::getB("vim_keys");

		int numpids = Proc::numpids;
		if ((cmd_key == "up" or (vim_keys and cmd_key == "k")) and selected > 0) {
			if (start > 0 and selected == 1) start--;
			else selected--;
			if (Config::getI("proc_last_selected") > 0) Config::set("proc_last_selected", 0);
		}
		else if (cmd_key == "mouse_scroll_up" and start > 0) {
			start = max(0, start - 3);
		}
		else if (cmd_key == "mouse_scroll_down" and start < numpids - select_max) {
			start = min(numpids - select_max, start + 3);
		}
		else if (cmd_key == "down" or (vim_keys and cmd_key == "j")) {
			if (start < numpids - select_max and selected == select_max) start++;
			else if (selected == 0 and last_selected > 0) {
				selected = last_selected;
				Config::set("proc_last_selected", 0);
			}
			else selected++;
		}
		else if (cmd_key == "page_up") {
			if (selected > 0 and start == 0) selected = 0;
			else start = max(0, start - select_max);
		}
		else if (cmd_key == "page_down") {
			if (selected > 0 and start >= numpids - select_max) selected = select_max;
			else start = clamp(start + select_max, 0, max(0, numpids - select_max));
		}
		else if (cmd_key == "home" or (vim_keys and cmd_key == "g")) {
			start = 0;
			if (selected > 0) selected = 1;
		}
		else if (cmd_key == "end" or (vim_keys and cmd_key == "G")) {
			start = max(0, numpids - select_max);
			if (selected > 0) selected = select_max;
		}
		else if (cmd_key.starts_with("mousey")) {
			int mouse_y = std::atoi(cmd_key.substr(6).data());
			start = clamp((int)round((double)mouse_y * (numpids - select_max - 2) / (select_max - 2)), 0, max(0, numpids - select_max));
		}

		bool changed = false;
		if (start != Config::getI("proc_start")) {
			Config::set("proc_start", start);
			changed = true;
		}
		if (selected != Config::getI("proc_selected")) {
			Config::set("proc_selected", selected);
			changed = true;
		}
		return (not changed ? -1 : selected);
	}

	string draw(const vector<proc_info>& plist, bool force_redraw, bool data_same) {
		if (Runner::stopping) return "";
		auto proc_tree = Config::getB("proc_tree");
		bool show_detailed = (Config::getB("show_detailed") and cmp_equal(Proc::detailed.last_pid, Config::getI("detailed_pid")));
		bool proc_gradient = (Config::getB("proc_gradient") and not Config::getB("lowcolor") and Theme::gradients.contains("proc"));
		auto proc_colors = Config::getB("proc_colors");
		auto tty_mode = Config::getB("tty_mode");
		auto& graph_symbol = (tty_mode ? "tty" : Config::getS("graph_symbol_proc"));
		auto& graph_bg = Symbols::graph_symbols.at((graph_symbol == "default" ? Config::getS("graph_symbol") + "_up" : graph_symbol + "_up")).at(6);
		auto mem_bytes = Config::getB("proc_mem_bytes");
		auto vim_keys = Config::getB("vim_keys");
		auto show_graphs = Config::getB("proc_cpu_graphs");
		const auto pause_proc_list = Config::getB("pause_proc_list");
		auto follow_process = Config::getB("follow_process"); 
		int followed_pid = Config::getI("followed_pid");
		auto proc_banner_shown = pause_proc_list or follow_process;
		Config::set("proc_banner_shown", proc_banner_shown);
		start = Config::getI("proc_start");
		selected = Config::getI("proc_selected");
		const int y = show_detailed ? Proc::y + 8 : Proc::y;
		const int height = show_detailed ? Proc::height - 8 : Proc::height;
		const int select_max = show_detailed ? (proc_banner_shown ? Proc::select_max - 9 : Proc::select_max - 8) : 
												(proc_banner_shown ? Proc::select_max - 1 : Proc::select_max);
		auto totalMem = Mem::get_totalMem();
		int numpids = Proc::numpids;
		if (force_redraw) redraw = true;
		string out;
		out.reserve(width * height);

		//? Move current selection/view to the selected process when a process should be followed
		if (follow_process and (not pause_proc_list or Config::getB("update_following"))) {
			Config::set("update_following", false);
			int loc = 1;
			bool can_follow = false;
			for (auto& p : plist) {
				if (p.filtered or (proc_tree and p.tree_index == plist.size())) continue;
				if (p.pid == (size_t)followed_pid) {
					can_follow = true;
					break;
				}
				loc++;
			}

			if (can_follow) {
				start = max(0, loc - (select_max / 2));
				selected = loc < (select_max / 2) ? loc : start > numpids - select_max ? select_max - numpids + loc : select_max / 2;
			}
			else {
				Config::set("followed_pid", followed_pid = 0);
				Config::set("follow_process", follow_process = false);
				Config::set("proc_banner_shown", proc_banner_shown = pause_proc_list);
			}
		}

		//* Redraw elements not needed to be updated every cycle
		if (redraw) {
			out = box;
			const string title_left = Theme::c("proc_box") + Symbols::title_left;
			const string title_right = Theme::c("proc_box") + Symbols::title_right;
			const string title_left_down = Theme::c("proc_box") + Symbols::title_left_down;
			const string title_right_down = Theme::c("proc_box") + Symbols::title_right_down;
			for (const auto& key : {"T", "K", "S", "enter"})
				if (Input::mouse_mappings.contains(key)) Input::mouse_mappings.erase(key);

			//? Adapt sizes of text fields
			user_size = (width < 75 ? 5 : 10);
			thread_size = (width < 75 ? - 1 : 4);
			prog_size = (width > 70 ? 16 : ( width > 55 ? 8 : width - user_size - thread_size - 33));
			cmd_size = (width > 55 ? width - prog_size - user_size - thread_size - 33 : -1);
			tree_size = width - user_size - thread_size - 23;
			if (not show_graphs) {
				cmd_size += 5;
				tree_size += 5;
			}

			//? Detailed box
			if (show_detailed) {
				bool alive = detailed.status != "Dead";
				dgraph_x = x;
				dgraph_width = max(width / 3, width - 121);
				d_width = width - dgraph_width - 1;
				d_x = x + dgraph_width + 1;
				d_y = Proc::y;

				//? Create cpu and mem graphs if process is alive
				if (alive or pause_proc_list) {
					detailed_cpu_graph = Draw::Graph{dgraph_width - 1, 7, "cpu", detailed.cpu_percent, graph_symbol, false, true};
					detailed_mem_graph = Draw::Graph{d_width / 3, 1, "", detailed.mem_bytes, graph_symbol, false, false, detailed.first_mem};
				}

				//? Draw structure of details box
				const string pid_str = to_string(detailed.entry.pid);
				out += Mv::to(y, x) + Theme::c("proc_box") + Symbols::div_left + Symbols::h_line + title_left + Theme::c("hi_fg") + Fx::b
				+ (tty_mode ? "4" : Symbols::superscript.at(4)) + Theme::c("title") + "proc"
					+ Fx::ub + title_right + Symbols::h_line * (width - 10) + Symbols::div_right
					+ Mv::to(d_y, dgraph_x + 2) + title_left + Fx::b + Theme::c("title") + pid_str + Fx::ub + title_right
					+ title_left + Fx::b + Theme::c("title") + uresize(detailed.entry.name, dgraph_width - pid_str.size() - 7, true) + Fx::ub + title_right;

				out += Mv::to(d_y, d_x - 1) + Theme::c("proc_box") + Symbols::div_up + Mv::to(y, d_x - 1) + Symbols::div_down + Theme::c("div_line");
				for (const int& i : iota(1, 8)) out += Mv::to(d_y + i, d_x - 1) + Symbols::v_line;

				const string t_color = (not alive or selected > 0 ? Theme::c("inactive_fg") : Theme::c("title"));
				const string hi_color = (not alive or selected > 0 ? t_color : Theme::c("hi_fg"));
				int mouse_x = d_x + 2;
				out += Mv::to(d_y, d_x + 1);
				if (width > 55) {
					out += Fx::ub + title_left + hi_color + Fx::b + 't' + t_color + "erminate" + Fx::ub + title_right;
					if (alive and selected == 0) Input::mouse_mappings["t"] = {d_y, mouse_x, 1, 9};
					mouse_x += 11;
				}
				out += title_left + hi_color + Fx::b + (vim_keys ? 'K' : 'k') + t_color + "ill" + Fx::ub + title_right
					+ title_left + hi_color + Fx::b + 's' + t_color + "ignals" + Fx::ub + title_right
					+ title_left + hi_color + Fx::b + 'N' + t_color + "ice" + Fx::ub + title_right;
				if (alive and selected == 0) {
					Input::mouse_mappings["k"] = {d_y, mouse_x, 1, 4};
					mouse_x += 6;
					Input::mouse_mappings["s"] = {d_y, mouse_x, 1, 7};
				    mouse_x += 9;
					Input::mouse_mappings["N"] = {d_y, mouse_x, 1, 5};
				}

				//? Labels
				const int item_fit = floor((double)(d_width - 2) / 10);
				const int item_width = floor((double)(d_width - 2) / min(item_fit, 8));
				out += Mv::to(d_y + 1, d_x + 1) + Fx::b + Theme::c("title")
										+ cjust("Status:", item_width)
										+ cjust("Elapsed:", item_width);
				if (item_fit >= 3) out += cjust("IO/R:", item_width);
				if (item_fit >= 4) out += cjust("IO/W:", item_width);
				if (item_fit >= 5) out += cjust("Parent:", item_width);
				if (item_fit >= 6) out += cjust("User:", item_width);
				if (item_fit >= 7) out += cjust("Threads:", item_width);
				if (item_fit >= 8) out += cjust("Nice:", item_width);


				//? Command line
				for (int i = 0; const auto& l : {'C', 'M', 'D'})
				out += Mv::to(d_y + 5 + i++, d_x + 1) + l;

				out += Theme::c("main_fg") + Fx::ub;
				const auto san_cmd = replace_ascii_control(detailed.entry.cmd);
				const int cmd_size = ulen(san_cmd, true);
				for (int num_lines = min(3, (int)ceil((double)cmd_size / (d_width - 5))), i = 0; i < num_lines; i++) {
					out += Mv::to(d_y + 5 + (num_lines == 1 ? 1 : i), d_x + 3)
						+ cjust(luresize(san_cmd, cmd_size - (d_width - 5) * i, true), d_width - 5, true, true);
				}

			}

			//? Filter
			auto filtering = Config::getB("proc_filtering"); // ? filter(20) : Config::getS("proc_filter"))
			const auto filter_text = (filtering) ? filter(max(6, width - 66)) : uresize(Config::getS("proc_filter"), max(6, width - 66));
			out += Mv::to(y, x+9) + title_left + (not filter_text.empty() ? Fx::b : "") + Theme::c("hi_fg") + 'f'
				+ Theme::c("title") + (not filter_text.empty() ? ' ' + filter_text : "ilter")
				+ (not filtering and not filter_text.empty() ? Theme::c("hi_fg") + " del" : "")
				+ (filtering ? Theme::c("hi_fg") + ' ' + Symbols::enter : "") + Fx::ub + title_right;
			if (not filtering) {
				int f_len = (filter_text.empty() ? 6 : ulen(filter_text) + 2);
				Input::mouse_mappings["f"] = {y, x + 10, 1, f_len};
				if (filter_text.empty() and Input::mouse_mappings.contains("delete"))
					Input::mouse_mappings.erase("delete");
				else if (not filter_text.empty())
					Input::mouse_mappings["delete"] = {y, x + 11 + f_len, 1, 3};
			}

			//? pause, per-core, reverse, tree and sorting
			const auto& sorting = Config::getS("proc_sorting");
			const int sort_len = sorting.size();
			const int sort_pos = x + width - sort_len - 8;

			if (width > 60 + sort_len) {
			    fmt::format_to(std::back_inserter(out), "{}{}{}{}{}{}{}{}{}{}{}",
					Mv::to(y, sort_pos - 32), title_left, pause_proc_list ? Fx::b : "",
					Theme::c("title"), "pa", Theme::c("hi_fg"), 'u', Theme::c("title"), "se",
			    	Fx::ub, title_right);
			    Input::mouse_mappings["u"] = {y, sort_pos - 31, 1, 5};
			}
			if (width > 55 + sort_len) {
				out += Mv::to(y, sort_pos - 25) + title_left + (Config::getB("proc_per_core") ? Fx::b : "") + Theme::c("title")
					+ "per-" + Theme::c("hi_fg") + 'c' + Theme::c("title") + "ore" + Fx::ub + title_right;
				Input::mouse_mappings["c"] = {y, sort_pos - 24, 1, 8};
			}
			if (width > 45 + sort_len) {
				out += Mv::to(y, sort_pos - 15) + title_left + (Config::getB("proc_reversed") ? Fx::b : "") + Theme::c("hi_fg")
					+ 'r' + Theme::c("title") + "everse" + Fx::ub + title_right;
				Input::mouse_mappings["r"] = {y, sort_pos - 14, 1, 7};
			}
			if (width > 35 + sort_len) {
				out += Mv::to(y, sort_pos - 6) + title_left + (Config::getB("proc_tree") ? Fx::b : "") + Theme::c("title") + "tre"
					+ Theme::c("hi_fg") + 'e' + Fx::ub + title_right;
				Input::mouse_mappings["e"] = {y, sort_pos - 5, 1, 4};
			}
			out += Mv::to(y, sort_pos) + title_left + Fx::b + Theme::c("hi_fg") + Symbols::left + " " + Theme::c("title") + sorting + " " + Theme::c("hi_fg")
				+ Symbols::right + Fx::ub + title_right;
				Input::mouse_mappings["left"] = {y, sort_pos + 1, 1, 2};
				Input::mouse_mappings["right"] = {y, sort_pos + sort_len + 3, 1, 2};

			//? select, info, signal, and follow buttons
			const string down_button = (selected == select_max and start == numpids - select_max ? Theme::c("inactive_fg") : Theme::c("hi_fg")) + Symbols::down;
			const string t_color = (selected == 0 ? Theme::c("inactive_fg") : Theme::c("title"));
			const string hi_color = (selected == 0 ? Theme::c("inactive_fg") : Theme::c("hi_fg"));
			int mouse_x = x + 14;
			out += Mv::to(y + height - 1, x + 1) + title_left_down + Fx::b + hi_color + Symbols::up + Theme::c("title") + " select " + down_button + Fx::ub + title_right_down
				+ title_left_down + Fx::b + t_color + "info " + hi_color + Symbols::enter + Fx::ub + title_right_down;
				if (selected > 0) Input::mouse_mappings["info_enter"] = {y + height - 1, mouse_x, 1, 6};
				else Input::mouse_mappings.erase("info_enter");
				mouse_x += 8;
			if (width > 60) {
				out += title_left_down + Fx::b + hi_color + 't' + t_color + "erminate" + Fx::ub + title_right_down;
				if (selected > 0) Input::mouse_mappings["t"] = {y + height - 1, mouse_x, 1, 9};
				mouse_x += 11;
			}
			if (width > 55) {
				out += title_left_down + Fx::b + hi_color + (vim_keys ? 'K' : 'k') + t_color + "ill" + Fx::ub + title_right_down;
				if (selected > 0) Input::mouse_mappings["k"] = {y + height - 1, mouse_x, 1, 4};
				mouse_x += 6;
			}
			out += title_left_down + Fx::b + hi_color + 's' + t_color + "ignals" + Fx::ub + title_right_down;
			if (selected > 0) Input::mouse_mappings["s"] = {y + height - 1, mouse_x, 1, 7};
		    mouse_x += 9;
		    out += title_left_down + Fx::b + hi_color + 'N' + t_color + "ice" + Fx::ub + title_right_down;
		    if (selected > 0) Input::mouse_mappings["N"] = {y + height -1, mouse_x, 1, 5};
			mouse_x += 6;
			if (width > 72) {
			    fmt::format_to(std::back_inserter(out), "{}{}{}{}{}{}{}{}",
			    	title_left_down, follow_process ? Fx::b : "",
			    	hi_color, 'F', t_color, "ollow",
			    	Fx::ub, title_right_down);
			    if (selected > 0) Input::mouse_mappings["F"] = {y + height - 1, mouse_x, 1, 6};
			}

			//? Labels for fields in list
			if (not proc_tree)
				out += Mv::to(y+1, x+1) + Theme::c("title") + Fx::b
					+ rjust("Pid:", 8) + ' '
					+ ljust("Program:", prog_size) + ' '
					+ (cmd_size > 0 ? ljust("Command:", cmd_size) : "") + ' ';
			else
				out += Mv::to(y+1, x+1) + Theme::c("title") + Fx::b
					+ ljust("Tree:", tree_size) + ' ';

			out += (thread_size > 0 ? Mv::l(4) + "Threads: " : "")
					+ ljust("User:", user_size) + ' '
					+ rjust((mem_bytes ? "MemB" : "Mem%"), 5) + ' '
					+ rjust("Cpu%", (show_graphs ? 10 : 5)) + Fx::ub;
		}
		//* End of redraw block

		//? Draw details box if shown
		if (show_detailed) {
			bool alive = detailed.status != "Dead";
			const int item_fit = floor((double)(d_width - 2) / 10);
			const int item_width = floor((double)(d_width - 2) / min(item_fit, 8));

			//? Graph part of box
			string cpu_str = (alive or pause_proc_list ? fmt::format("{:.2f}", detailed.entry.cpu_p) : "");
			if (alive or pause_proc_list) {
				cpu_str.resize(4);
				if (cpu_str.ends_with('.')) { cpu_str.pop_back(); cpu_str.pop_back(); }
			}
			out += Mv::to(d_y + 1, dgraph_x + 1) + Fx::ub + detailed_cpu_graph(detailed.cpu_percent, (redraw or data_same or not alive))
				+ Mv::to(d_y + 1, dgraph_x + 1) + Theme::c("title") + Fx::b + rjust(cpu_str, 4) + "%";
			for (int i = 0; const auto& l : {'C', 'P', 'U'})
					out += Mv::to(d_y + 3 + i++, dgraph_x + 1) + l;

			//? Info part of box
			const string stat_color = (not alive ? Theme::c("inactive_fg") : (detailed.status == "Running" ? Theme::c("proc_misc") : Theme::c("main_fg")));
			out += Mv::to(d_y + 2, d_x + 1) + stat_color + Fx::ub
									+ cjust(detailed.status, item_width) + Theme::c("main_fg")
									+ cjust(detailed.elapsed, item_width);
			if (item_fit >= 3) out += cjust(detailed.io_read, item_width);
			if (item_fit >= 4) out += cjust(detailed.io_write, item_width);
			if (item_fit >= 5) out += cjust(detailed.parent, item_width, true);
			if (item_fit >= 6) out += cjust(detailed.entry.user, item_width, true);
			if (item_fit >= 7) out += cjust(to_string(detailed.entry.threads), item_width);
			if (item_fit >= 8) out += cjust(to_string(detailed.entry.p_nice), item_width);


			const double mem_p = detailed.mem_bytes.back() * 100.0 / totalMem;
			string mem_str = fmt::format("{:.2f}", mem_p);
			mem_str.resize(4);
			if (mem_str.ends_with('.')) mem_str.pop_back();
			out += Mv::to(d_y + 4, d_x + 1) + Theme::c("title") + Fx::b + rjust((item_fit > 4 ? "Memory: " : "M:") + rjust(mem_str, 4) + "% ", (d_width / 3) - 2)
				+ Theme::c("inactive_fg") + Fx::ub + graph_bg * (d_width / 3) + Mv::l(d_width / 3)
				+ Theme::c("proc_misc") + detailed_mem_graph(detailed.mem_bytes, (redraw or data_same or not alive)) + ' '
				+ Theme::c("title") + Fx::b + detailed.memory;
		}

		//? Check bounds of current selection and view
		if (start > 0 and numpids <= select_max)
			start = 0;
		if (start > numpids - select_max)
			start = max(0, numpids - select_max);
		if (selected > select_max)
			selected = select_max;
		if (selected > numpids)
			selected = numpids;

		//* Iteration over processes
		int lc = 0;
		for (int n=0; auto& p : plist) {
			if (p.filtered or (proc_tree and p.tree_index == plist.size()) or n++ < start) continue;
			bool is_selected = (lc + 1 == selected);
			bool is_followed = followed_pid == (int)p.pid;
			if (is_selected) {
				selected_pid = (int)p.pid;
				selected_name = p.name;
				selected_depth = p.depth;
			}

			//? Update graphs for processes with above 0.0% cpu usage, delete if below 0.1% 10x times
			bool has_graph = show_graphs ? p_counters.contains(p.pid) : false;
			if (show_graphs and ((p.cpu_p > 0 and not has_graph) or (not data_same and has_graph))) {
				if (not has_graph) {
					p_graphs[p.pid] = Draw::Graph{5, 1, "", {}, graph_symbol};
					p_counters[p.pid] = 0;
				}
				else if (p.cpu_p < 0.1 and ++p_counters[p.pid] >= 10) {
					if (p_graphs.contains(p.pid)) p_graphs.erase(p.pid);
					p_counters.erase(p.pid);
				}
				else
					p_counters[p.pid] = 0;
			}

			out += Fx::reset;

			//? Set correct gradient colors if enabled
			string c_color, m_color, t_color, g_color, end;
			if (is_selected or is_followed) {
				c_color = m_color = t_color = g_color = Fx::b;
				end = Fx::ub;
				const string highlight = is_followed ? Theme::c("followed_bg") + Theme::c("followed_fg") : Theme::c("selected_bg") + Theme::c("selected_fg");
				fmt::format_to(std::back_inserter(out), "{}{}", highlight, Fx::b);
			}
			else {
				int calc = (selected > lc) ? selected - lc : lc - selected;
				if (proc_colors) {
					end = Theme::c("main_fg") + Fx::ub;
					array<string, 3> colors;
					for (int i = 0; int v : {(int)round(p.cpu_p), (int)round(p.mem * 100 / totalMem), (int)p.threads / 3}) {
						if (proc_gradient) {
							int val = (min(v, 100) + 100) - calc * 100 / select_max;
							if (val < 100) colors[i++] = Theme::g("proc_color").at(max(0, val));
							else colors[i++] = Theme::g("process").at(clamp(val - 100, 0, 100));
						}
						else
							colors[i++] = Theme::g("process").at(clamp(v, 0, 100));
					}
					c_color = colors.at(0); m_color = colors.at(1); t_color = colors.at(2);
				}
				else {
					c_color = m_color = t_color = Fx::b;
					end = Fx::ub;
				}
				if (proc_gradient) {
					g_color = Theme::g("proc").at(clamp(calc * 100 / select_max, 0, 100));
				}
			}

			//? Command column accent - keeps the cmdline readable apart from the gradient-faded metrics
			const string cmd_color = (is_selected or is_followed) ? g_color : Theme::c("proc_misc");
			const auto san_cmd = replace_ascii_control(p.cmd);

			if (not p_wide_cmd.contains(p.pid)) p_wide_cmd[p.pid] = ulen(san_cmd) != ulen(san_cmd, true);

			//? Normal view line
			if (not proc_tree) {
				out += Mv::to(y+2+lc, x+1)
					+ g_color + rjust(to_string(p.pid), 8) + ' '
					+ c_color + ljust(p.name, prog_size, true) + ' ' + end
					+ (cmd_size > 0 ? cmd_color + ljust(san_cmd, cmd_size, true, p_wide_cmd[p.pid]) + Mv::to(y+2+lc, x+11+prog_size+cmd_size) + ' ' : "");
			}
			//? Tree view line
			else {
				const string prefix_pid = p.prefix + to_string(p.pid);
				int width_left = tree_size;
				out += Mv::to(y+2+lc, x+1) + g_color + uresize(prefix_pid, width_left) + ' ';
				width_left -= ulen(prefix_pid);
				if (width_left > 0) {
					out += c_color + uresize(p.name, width_left - 1) + end + ' ';
					width_left -= (ulen(p.name) + 1);
				}
				if (width_left > 7) {
					const string_view cmd = width_left > 40 ? rtrim(san_cmd) : p.short_cmd;
					if (not cmd.empty() and cmd != p.name) {
						out += cmd_color + '(' + uresize(string{cmd}, width_left - 3, p_wide_cmd[p.pid]) + ") ";
						width_left -= (ulen(string{cmd}, true) + 3);
					}
				}
				out += string(max(0, width_left), ' ') + Mv::to(y+2+lc, x+2+tree_size);
			}
			//? Common end of line
			string cpu_str = fmt::format("{:.2f}", p.cpu_p);
			if (p.cpu_p < 10 or (p.cpu_p >= 100 and p.cpu_p < 1000)) cpu_str.resize(3);
			else if (p.cpu_p >= 10'000) {
				cpu_str = fmt::format("{:.2f}", p.cpu_p / 1000);
				cpu_str.resize(3);
				if (cpu_str.ends_with('.')) cpu_str.pop_back();
				cpu_str += "k";
			}
			string mem_str = (mem_bytes ? floating_humanizer(p.mem, true) : "");
			if (not mem_bytes) {
				double mem_p = clamp((double)p.mem * 100 / totalMem, 0.0, 100.0);
				mem_str = mem_p < 0.01 ? "0" : fmt::format("{:.1f}", mem_p);
				if (mem_str.size() > 3) mem_str.resize(3);
				if (mem_str.ends_with('.')) mem_str.pop_back();
				mem_str += '%';
			}

			// Shorten process thread representation when larger than 5 digits: 10000 -> 10K ...
			const std::string proc_threads_string = [&] {
				if (p.threads > 9999) {
					return std::to_string(p.threads / 1000) + 'K';
				} else {
					return std::to_string(p.threads);
				}
			}();

			out += (thread_size > 0 ? t_color + rjust(proc_threads_string, thread_size) + ' ' + end : "" )
				+ g_color + ljust((cmp_greater(p.user.size(), user_size) ? p.user.substr(0, user_size - 1) + '+' : p.user), user_size) + ' '
				+ m_color + rjust(mem_str, 5) + end + ' '
				+ (is_selected or is_followed ? "" : Theme::c("inactive_fg")) + (show_graphs ? graph_bg * 5: "")
				+ (p_graphs.contains(p.pid) ? Mv::l(5) + c_color + p_graphs.at(p.pid)({(p.cpu_p >= 0.1 and p.cpu_p < 5 ? 5ll : (long long)round(p.cpu_p))}, data_same) : "") + end + ' '
				+ c_color + rjust(cpu_str, 4) + "  " + end;
			if (lc++ > height - 5) break;
			else if (lc > height - 5 and proc_banner_shown) break;
		}

		out += Fx::reset;
		while (lc++ < height - 3) out += Mv::to(y+lc+1, x+1) + string(width - 2, ' ');
		if (proc_banner_shown) {
			fmt::format_to(std::back_inserter(out), "{}{}{}{}{:^{}}{}",
				Mv::to(y + height - 2, x + 1),
				(pause_proc_list and follow_process) ? Theme::c("proc_banner_bg")
					: pause_proc_list ? Theme::c("proc_pause_bg")
					: Theme::c("proc_follow_bg"), 
				Theme::c("proc_banner_fg"), Fx::b,
				(pause_proc_list and follow_process) ? "Paused list and Following process"
					: pause_proc_list ? "Process list paused"
					: "Following process", width - 2,
				Fx::reset);
		}

		//? Draw scrollbar if needed
		if (numpids > select_max) {
			scroll_pos = clamp((int)round((double)start * select_max / (numpids - select_max)), 0, height - 5);
			out += Mv::to(y + 1, x + width - 2) + Fx::b + Theme::c("main_fg") + Symbols::up
				+ Mv::to(y + height - 2, x + width - 2) + Symbols::down;

			for (int i = y + 2; i < y + height - 2; i++) {
				out += Mv::to(i, x + width - 2) + ((i == y + 2 + scroll_pos) ? "█" : " ");
			}
		}

		//? Current selection and number of processes
		string location = to_string(start + selected) + '/' + to_string(numpids);
		string loc_clear = Symbols::h_line * max((size_t)0, 9 - location.size());
		out += Mv::to(y + height - 1, x+width - 3 - max(9, (int)location.size())) + Fx::ub + Theme::c("proc_box") + loc_clear
			+ Symbols::title_left_down + Theme::c("title") + Fx::b + location + Fx::ub + Theme::c("proc_box") + Symbols::title_right_down;

		//? Clear out left over graphs from dead processes at a regular interval
		if (not data_same and ++counter >= 100) {
			counter = 0;

			std::erase_if(p_graphs, [&](const auto& pair) {
				return rng::find(plist, pair.first, &proc_info::pid) == plist.end();
			});

			std::erase_if(p_counters, [&](const auto& pair) {
				return rng::find(plist, pair.first, &proc_info::pid) == plist.end();
			});

			std::erase_if(p_wide_cmd, [&](const auto& pair) {
				return rng::find(plist, pair.first, &proc_info::pid) == plist.end();
			});
		}

		//? Draw hide button if detailed view is shown
		if (show_detailed) {
			const bool greyed_out = selected_pid != Config::getI("detailed_pid") && selected > 0; 
			fmt::format_to(std::back_inserter(out), "{}{}{}{}{}{}{}{}{}{}{}",
				Mv::to(d_y, d_x + d_width - 10), 
				Theme::c("proc_box"), Symbols::title_left, Fx::b,
				greyed_out ? Theme::c("inactive_fg") : Theme::c("title"), "hide ",
				greyed_out ? "" : Theme::c("hi_fg"), Symbols::enter,
				Fx::ub, Theme::c("proc_box"), Symbols::title_right);
			if (not greyed_out) Input::mouse_mappings["enter"] = {d_y, d_x + d_width - 9, 1, 6};
			else Input::mouse_mappings.erase("enter");
		}

		if (selected == 0 and selected_pid != 0) {
			selected_pid = 0;
			selected_name.clear();
		}
		redraw = false;
		return out + Fx::reset;
	}

}

namespace Draw {
	void calcSizes() {
		atomic_wait(Runner::active);
		Config::unlock();
		auto boxes = Config::getS("shown_boxes");
		auto cpu_bottom = Config::getB("cpu_bottom");
		auto mem_below_net = Config::getB("mem_below_net");
		auto proc_left = Config::getB("proc_left");

		Cpu::box.clear();

		Mem::box.clear();
		Net::box.clear();
		Proc::box.clear();
		Global::clock.clear();
		Global::overlay.clear();
		Runner::pause_output = false;
		Runner::redraw = true;
		Proc::p_counters.clear();
		Proc::p_graphs.clear();
		if (Menu::active) Menu::redraw = true;

		Input::mouse_mappings.clear();

		Cpu::x = Mem::x = Net::x = Proc::x = 1;
		Cpu::y = Mem::y = Net::y = Proc::y = 1;
		Cpu::width = Mem::width = Net::width = Proc::width = 0;
		Cpu::height = Mem::height = Net::height = Proc::height = 0;
		Cpu::redraw = Mem::redraw = Net::redraw = Proc::redraw = true;

		Cpu::shown = boxes.contains("cpu");
	#ifdef GPU_SUPPORT
		Gpu::box.clear();
		Gpu::width = 0;
		Gpu::shown_panels.clear();
		if (Gpu::count > 0) {
			std::istringstream iss(boxes, std::istringstream::in);
			string current;
			while (iss >> current) {
				if (current.starts_with("gpu"))
					Gpu::shown_panels.push_back(current.back()-'0');
			}
		}
		Gpu::shown = Gpu::shown_panels.size();

		// Calculate the minimum possible GPU height, store in total_height
		// The actual total_height value will of course be overwritten later
		Gpu::total_height = 0;
		for (int i = 0; i < Gpu::shown; i++) {
			using namespace Gpu;
			total_height += 4 + gpu_b_height_offsets[shown_panels[i]];
		}

		Soc::box.clear();
		Soc::shown = boxes.contains("soc");
		//? Fixed-height SoC dashboard; computed once here so the cpu/mem/net/proc geometry below
		//? (which subtracts Soc::total_height) and the Soc block itself agree on the value.
		Soc::total_height = Soc::shown
			? clamp(Soc::min_height + 3, Soc::min_height, max(Soc::min_height, Term::height - Cpu::min_height - 1))
			: 0;

	#ifdef __APPLE__
		Docker::box.clear();
		Docker::shown = boxes.contains("docker");
		//? Fixed-height Docker band, same vertical-stack treatment as the SoC box above it.
		Docker::total_height = Docker::shown
			? clamp(Docker::min_height + 3, Docker::min_height, max(Docker::min_height, Term::height - Cpu::min_height - 1))
			: 0;

		Vu::box.clear();
		Vu::shown = boxes.contains("vu");
		//? Audio meter band, third in the vertical band stack. With cpu shown it stays a fixed
		//? strip like soc/docker; without cpu (the Audio preset) it expands into the leftover
		//? height so the meters dominate, reserving ~30% of the terminal for mem/net/proc.
		Vu::total_height = 0;
		if (Vu::shown) {
			Vu::total_height = clamp(Vu::min_height + 3, Vu::min_height, max(Vu::min_height, Term::height - Cpu::min_height - 1));
			if (not boxes.contains("cpu")) {
				const int main_min = (boxes.contains("mem") ? Mem::min_height : 0)
					+ (boxes.contains("net") ? Net::min_height : 0)
					+ (boxes.contains("proc") ? Proc::min_height : 0);
				const int reserved = main_min > 0 ? max(main_min, Term::height * 30 / 100) : 0;
				Vu::total_height = max(Vu::total_height,
					Term::height - Gpu::total_height - Soc::total_height - Docker::total_height - reserved);
			}
		}
	#endif
		//? Combined height of the Apple-Silicon vertical bands (SoC + Docker) that sit below the
		//? cpu/gpu region; mem/net/proc subtract this and offset their y by it.
		const int bands_height = Soc::total_height
	#ifdef __APPLE__
			+ Docker::total_height + Vu::total_height
	#endif
			;
	#endif
		Mem::shown = boxes.contains("mem");
		Net::shown = boxes.contains("net");
		Proc::shown = boxes.contains("proc");

		//* Calculate and draw cpu box outlines
		if (Cpu::shown) {
			using namespace Cpu;
		#ifdef GPU_SUPPORT
			// inline GPU information
			int gpus_extra_height =
				Config::getS("show_gpu_info") == "On" ? Gpu::count
				: Config::getS("show_gpu_info") == "Auto" ? Gpu::count - Gpu::shown
				: 0;
		#endif
            const bool show_temp = (Config::getB("check_temp") and got_sensors);
			width = round((double)Term::width * width_p / 100);
		#ifdef GPU_SUPPORT
			if ((Gpu::shown != 0 or bands_height > 0) and not (Mem::shown or Net::shown or Proc::shown)) {
				height = Term::height - Gpu::total_height - bands_height - gpus_extra_height;
			} else {
				//? Carve the fixed soc/docker bands out of cpu's share too (gpu bands already shrink cpu
				//? via the /(Gpu::shown+1) divisor; without this the proportional mem/net height goes negative).
				height = max(8, (int)ceil((double)(Term::height - bands_height) * (trim(boxes) == "cpu" ? 100 : height_p/(Gpu::shown+1) + (Gpu::shown != 0)*5) / 100));
			}
			if (height <= Term::height-gpus_extra_height) height += gpus_extra_height;
		#else
			height = max(8, (int)ceil((double)Term::height * (trim(boxes) == "cpu" ? 100 : height_p) / 100));
		#endif
			x = 1;
			y = cpu_bottom ? Term::height - height + 1 : 1;

		#ifdef GPU_SUPPORT
			b_columns = max(2, (int)ceil((double)(Shared::coreCount + 1) / (height - gpus_extra_height - 5)));
		#else
			b_columns = max(1, (int)ceil((double)(Shared::coreCount + 1) / (height - 5)));
		#endif
			if (b_columns * (21 + 12 * show_temp) < width - (width / 3)) {
				b_column_size = 2;
				b_width =  max(29, (21 + 12 * show_temp) * b_columns - (b_columns - 1));
			}
			else if (b_columns * (15 + 6 * show_temp) < width - (width / 3)) {
				b_column_size = 1;
				b_width = (15 + 6 * show_temp) * b_columns - (b_columns - 1);
			}
			else if (b_columns * (8 + 6 * show_temp) < width - (width / 3)) {
				b_column_size = 0;
			}
			else {
				b_columns = (width - width / 3) / (8 + 6 * show_temp);
				b_column_size = 0;
			}

			if (b_column_size == 0) b_width = (8 + 6 * show_temp) * b_columns + 1;
		#ifdef GPU_SUPPORT
			//gpus_extra_height = max(0, gpus_extra_height - 1);
			b_height = min(height - 2, (int)ceil((double)Shared::coreCount / b_columns) + 4 + gpus_extra_height);
		#else
			b_height = min(height - 2, (int)ceil((double)Shared::coreCount / b_columns) + 4);
		#endif

			b_x = x + width - b_width - 1;
			b_y = y + ceil((double)(height - 2) / 2) - ceil((double)b_height / 2) + 1;

			box = createBox(x, y, width, height, Theme::c("cpu_box"), true, (cpu_bottom ? "" : "cpu"), (cpu_bottom ? "cpu" : ""), 1);

			auto& custom = Config::getS("custom_cpu_name");
			static const bool hasCpuHz = not Cpu::get_cpuHz().empty();
		#ifdef __linux__
			static const bool freq_range = Config::getS("freq_mode") == "range";
		#else
			static const bool freq_range = false;
		#endif
			const string cpu_title = uresize(
					(custom.empty() ? Cpu::cpuName : custom),
					b_width - (Config::getB("show_cpu_freq") and hasCpuHz ? (freq_range ? 24 : 14) : 5)
			);
			box += createBox(b_x, b_y, b_width, b_height, "", false, cpu_title, "", 0, true);
		}

	#ifdef GPU_SUPPORT
		//* Calculate and draw gpu box outlines
		if (Gpu::shown != 0) {
			using namespace Gpu;
			x_vec.resize(shown); y_vec.resize(shown);
			b_x_vec.resize(shown); b_y_vec.resize(shown);
			b_height_vec.resize(shown);
			box.resize(shown);
			graph_upper_vec.resize(shown); graph_lower_vec.resize(shown);
			temp_graph_vec.resize(shown);
			mem_used_graph_vec.resize(shown); mem_util_graph_vec.resize(shown);
			gpu_meter_vec.resize(shown);
			pwr_meter_vec.resize(shown);
			enc_meter_vec.resize(shown);
			redraw.resize(shown);
			total_height = 0;
			for (auto i = 0; i < shown; ++i) {
				redraw[i] = true;
				int height = 0;
				width = Term::width;
				if (Cpu::shown)
					if (not (Mem::shown or Net::shown or Proc::shown))
						height = min_height;
					else height = Cpu::height;
				else
					if (not (Mem::shown or Net::shown or Proc::shown))
						height = (Term::height - total_height) / (Gpu::shown - i) + (i == 0) * ((Term::height - total_height) % (Gpu::shown - i));
					else
						height = max(min_height, (int)ceil((double)Term::height * height_p/Gpu::shown / 100));

				b_height_vec[i] = gpu_b_height_offsets[shown_panels[i]] + 2;
				height += (height+Cpu::height == Term::height-1);
				height = max(height, b_height_vec[i] + 2);
				x_vec[i] = 1; y_vec[i] = 1 + total_height + (not Config::getB("cpu_bottom"))*Cpu::shown*Cpu::height;
				box[i] = createBox(x_vec[i], y_vec[i], width, height, Theme::c("cpu_box"), true, std::string("gpu") + (char)(shown_panels[i]+'0'), "", (shown_panels[i]+5)%10); // TODO gpu_box
				b_width = clamp(width/2, min_width, 65);
				total_height += height;

				//? Main statistics box
				b_x_vec[i] = x_vec[i] + width - b_width - 1;
				b_y_vec[i] = y_vec[i] + ceil((double)(height - 2 - b_height_vec[i]) / 2) + 1;

				string name = Config::getS(std::string("custom_gpu_name") + (char)(shown_panels[i]+'0'));
				if (name.empty()) name = gpu_names[shown_panels[i]];

#ifdef __APPLE__
				//? The Apple dashboard draws straight into the band interior - no nested stats sub-frame
				(void)name;
#else
				box[i] += createBox(b_x_vec[i], b_y_vec[i], b_width, b_height_vec[i], "", false, name.substr(0, b_width-5), "", 0, true);
#endif
				b_height_vec[i] = height - 2;
			}
		}

		//* Calculate and draw soc box outline (Apple Silicon SoC dashboard).
		//* Stacks directly below the cpu+gpu region; mem/net/proc absorb its height below.
		if (Soc::shown) {
			using namespace Soc;
			width = Term::width;
			height = total_height;
			x = 1;
			y = 1 + Gpu::total_height + (not cpu_bottom) * Cpu::shown * Cpu::height;
			b_x = x; b_y = y; b_width = width; b_height = height;
			box = createBox(x, y, width, height, Theme::c("cpu_box"), true, "soc", "", 6);
		}

	#ifdef __APPLE__
		//* Calculate and draw docker box outline (container panel).
		//* Stacks below the SoC band; mem/net/proc absorb its height via bands_height.
		if (Docker::shown) {
			using namespace Docker;
			width = Term::width;
			height = total_height;
			x = 1;
			y = 1 + Gpu::total_height + Soc::total_height + (not cpu_bottom) * Cpu::shown * Cpu::height;
			b_x = x; b_y = y; b_width = width; b_height = height;
			box = createBox(x, y, width, height, Theme::c("proc_box"), true, "docker", "", 0);
		}

		//* Calculate and draw vu box outline (audio meter band).
		//* Stacks below the SoC and Docker bands; mem/net/proc absorb it via bands_height.
		if (Vu::shown) {
			using namespace Vu;
			width = Term::width;
			height = total_height;
			x = 1;
			y = 1 + Gpu::total_height + Soc::total_height + Docker::total_height + (not cpu_bottom) * Cpu::shown * Cpu::height;
			b_x = x; b_y = y; b_width = width; b_height = height;
			box = createBox(x, y, width, height, Theme::c("net_box"), true, "audio", "", 0);
		}
	#endif
	#endif

		//* Calculate and draw mem box outlines
		if (Mem::shown) {
			using namespace Mem;
			auto show_disks = Config::getB("show_disks");
			auto swap_disk = Config::getB("swap_disk");
			auto mem_graphs = Config::getB("mem_graphs");

			width = round((double)Term::width * (Proc::shown ? width_p : 100) / 100);
		#ifdef GPU_SUPPORT
			height = ceil((double)Term::height * (100 - Net::height_p * Net::shown*4 / ((Gpu::shown != 0 and Cpu::shown) + 4)) / 100) - Cpu::height - Gpu::total_height - bands_height;
			height = max(min_height, height);  // floor: fixed bands can otherwise drive this <=0 and throw
		#else
			height = ceil((double)Term::height * (100 - Cpu::height_p * Cpu::shown - Net::height_p * Net::shown) / 100) + 1;
		#endif
			x = (proc_left and Proc::shown) ? Term::width - width + 1: 1;
			if (mem_below_net and Net::shown)
		#ifdef GPU_SUPPORT
				y = Term::height - height + 1 - (cpu_bottom ? Cpu::height : 0);
			else
				y = (cpu_bottom ? 1 : Cpu::height + 1) + Gpu::total_height + bands_height;
		#else
				y = Term::height - height + 1 - (cpu_bottom ? Cpu::height : 0);
			else
				y = cpu_bottom ? 1 : Cpu::height + 1;
		#endif

			if (show_disks) {
				mem_width = ceil((double)(width - 3) / 2);
				mem_width += mem_width % 2;
				disks_width = width - mem_width - 2;
				divider = x + mem_width;
			}
			else
				mem_width = width - 1;

			item_height = has_swap and not swap_disk ? 6 : 4;
			if (height - (has_swap and not swap_disk ? 3 : 2) > 2 * item_height)
				mem_size = 3;
			else if (mem_width > 25)
				mem_size = 2;
			else
				mem_size = 1;

			mem_meter = max(0, mem_width - (mem_size > 2 ? 7 : 17));
			if (mem_size == 1) mem_meter += 6;

			if (mem_graphs) {
				graph_height = max(1, (int)round((double)((height - (has_swap and not swap_disk ? 2 : 1)) - (mem_size == 3 ? 2 : 1) * item_height) / item_height));
				if (graph_height > 1) mem_meter += 6;
			}
			else
				graph_height = 0;

			if (show_disks) {
				disk_meter = max(-14, width - mem_width - 23);
				if (disks_width < 25) disk_meter += 14;
			}

			box = createBox(x, y, width, height, Theme::c("mem_box"), true, "mem", "", 2);
			box += Mv::to(y, (show_disks ? divider + 2 : x + width - 9)) + Theme::c("mem_box") + Symbols::title_left + (show_disks ? Fx::b : "")
				+ Theme::c("hi_fg") + 'd' + Theme::c("title") + "isks" + Fx::ub + Theme::c("mem_box") + Symbols::title_right;
			Input::mouse_mappings["d"] = {y, (show_disks ? divider + 3 : x + width - 8), 1, 5};
			if (show_disks) {
				box += Mv::to(y, divider) + Symbols::div_up + Mv::to(y + height - 1, divider) + Symbols::div_down + Theme::c("div_line");
				for (auto i : iota(1, height - 1))
					box += Mv::to(y + i, divider) + Symbols::v_line;
			}
		}

		//* Calculate and draw net box outlines
		if (Net::shown) {
			using namespace Net;
			width = round((double)Term::width * (Proc::shown ? width_p : 100) / 100);
		#ifdef GPU_SUPPORT
			height = Term::height - Cpu::height - Gpu::total_height - bands_height - Mem::height;
			height = max(min_height, height);  // floor: fixed bands can otherwise drive this <=0 and throw
		#else
			height = Term::height - Cpu::height - Mem::height;
		#endif
			x = (proc_left and Proc::shown) ? Term::width - width + 1 : 1;
			if (mem_below_net and Mem::shown)
			#ifdef GPU_SUPPORT
				y = (cpu_bottom ? 1 : Cpu::height + 1) + Gpu::total_height + bands_height;
			#else
				y = cpu_bottom ? 1 : Cpu::height + 1;
			#endif
			else
				y = Term::height - height + 1 - (cpu_bottom ? Cpu::height : 0);

			b_width = (width > 45) ? 27 : 19;
			b_height = (height > 10) ? 9 : height - 2;
			b_x = x + width - b_width - 1;
			b_y = y + ((height - 2) / 2) - b_height / 2 + 1;
			d_graph_height = round((double)(height - 2) / 2);
			u_graph_height = height - 2 - d_graph_height;

			box = createBox(x, y, width, height, Theme::c("net_box"), true, "net", "", 3);
			auto swap_up_down = Config::getB("swap_upload_download");
			if (swap_up_down)
				box += createBox(b_x, b_y, b_width, b_height, "", false, "upload", "download", 0, true);
			else
				box += createBox(b_x, b_y, b_width, b_height, "", false, "download", "upload", 0, true);
		}

		//* Calculate and draw proc box outlines
		if (Proc::shown) {
			using namespace Proc;
			width = Term::width - (Mem::shown ? Mem::width : (Net::shown ? Net::width : 0));
		#ifdef GPU_SUPPORT
			height = Term::height - Cpu::height - Gpu::total_height - bands_height;
			height = max(min_height, height);  // floor: fixed bands can otherwise drive this <=0 and throw
		#else
			height = Term::height - Cpu::height;
		#endif
			x = proc_left ? 1 : Term::width - width + 1;
		#ifdef GPU_SUPPORT
			y = ((cpu_bottom and Cpu::shown) ? 1 : Cpu::height + 1) + Gpu::total_height + bands_height;
		#else
			y = (cpu_bottom and Cpu::shown) ? 1 : Cpu::height + 1;
		#endif
			select_max = height - 3;
			box = createBox(x, y, width, height, Theme::c("proc_box"), true, "proc", "", 4);
		}
	}
}

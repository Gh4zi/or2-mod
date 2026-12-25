#include "enhancements/dualsense_haptics.hpp"
#include "enhancements/tweaks.hpp"
#include "enhancements/vibration.hpp"
#include "enhancements/vibration_calc.hpp"
#include "enhancements/video.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace outrun::enhancements
{
	namespace
	{
		VibrationOutput g_output;
		HdVibrationOutput g_hd_output;
		std::function<bool()> g_hd_present;
		float g_low{}, g_high{}; // the last values sent
		VibrationCue g_cue{};    // and their cue (HD frames only)
		unsigned g_since{};      // calls since the last send
		bool g_running{};        // the motors may be on
		unsigned g_idle{};       // host frames since the game's last vibration_set
		unsigned g_pulse{};      // frames left of the VIBRATION On pulse
		unsigned g_ticks{};      // vibration_tick calls (OR2_VIB_TRACE)

		bool hd_active()
		{
			return hd_vibration_supported();
		}

		void send(float low, float high, VibrationCue cue)
		{
			g_low = low;
			g_high = high;
			g_cue = cue;
			g_since = 0;
			g_running = low > 0.f || high > 0.f;
			// Port diagnostic: OR2_VIB_TRACE, each change sent to the motors.
			if (static const bool trace = std::getenv("OR2_VIB_TRACE") != nullptr; trace)
			{
				static unsigned n = 0;
				std::fprintf(stderr, "[vib] %u tick %u idle %u low %.2f high %.2f cue %u\n", ++n, g_ticks, g_idle, low,
				             high, unsigned(cue));
			}
			if (hd_active())
				g_hd_output(hd_vibration_frames(low, high, cue));
			else if (g_output)
				g_output(low, high);
		}

		// The two bands' frequency factors per cue: {low band, high band}.
		struct CueShape
		{
			float low, high;
		};

		CueShape cue_shape(VibrationCue c)
		{
			switch (c)
			{
			case VibrationCue::Engine:
				return {1.1f, 1.f};
			case VibrationCue::Rough:
				return {0.8f, 1.3f}; // gravel, sand: a coarser grain
			case VibrationCue::Bump:
				return {0.6f, 0.8f}; // a deep thud
			case VibrationCue::Impact:
				return {0.5f, 0.7f}; // crashes and walls: the deepest
			case VibrationCue::Contact:
				return {0.9f, 1.5f}; // scraping a wall or a car
			case VibrationCue::Gear:
				return {1.25f, 1.1f}; // a short click
			case VibrationCue::Drift:
				return {1.f, 1.35f};
			default:
				return {1.f, 1.f};
			}
		}

		// One side: `main` on the side's own band, a share of it on the other; the frequencies rise
		// with the intensity (x0.85 at rest .. x1.15 at full), clamped to the HD Rumble bands.
		HdVibrationFrame side_frame(float main, bool low_side, CueShape s)
		{
			constexpr float Share = 0.4f;
			const float pitch = 0.85f + 0.3f * main;
			HdVibrationFrame f;
			f.amp_low = low_side ? main : main * Share;
			f.amp_high = low_side ? main * Share : main;
			f.freq_low = main > 0.f ? std::clamp(HdVibrationLowHz * s.low * pitch, 41.f, 626.f) : HdVibrationLowHz;
			f.freq_high = main > 0.f ? std::clamp(HdVibrationHighHz * s.high * pitch, 82.f, 1252.f) : HdVibrationHighHz;
			return f;
		}
	}

	HdVibration hd_vibration_frames(float low, float high, VibrationCue cue)
	{
		low = std::clamp(low, 0.f, 1.f);
		high = std::clamp(high, 0.f, 1.f);
		const auto s = cue_shape(cue);
		return {side_frame(low, true, s), side_frame(high, false, s), cue};
	}

	TriggerRumble hd_trigger_rumble(const HdVibration& v)
	{
		const float low = std::clamp(v.left.amp_low, 0.f, 1.f), high = std::clamp(v.right.amp_high, 0.f, 1.f);
		switch (v.cue)
		{
		case VibrationCue::Impact:
		{
			const float m = std::max(low, high);
			return {m, m};
		}
		case VibrationCue::Bump:
			return {low * 0.6f, low * 0.6f};
		case VibrationCue::Rough:
			return {low * 0.4f, std::min(1.f, high + low * 0.5f)};
		case VibrationCue::Contact:
		{
			const float m = 0.5f * std::max(low, high);
			return {m, m};
		}
		case VibrationCue::Gear:
			return {0.f, std::max(low, 0.4f)};
		case VibrationCue::Drift:
			return {low * 0.5f, 0.f};
		default:
			return {};
		}
	}

	void set_vibration_output(VibrationOutput out)
	{
		if (g_output && g_running)
			g_output(0.f, 0.f);
		g_output = std::move(out);
		g_running = false;
		g_low = g_high = 0.f;
		g_since = 0;
	}

	void set_hd_vibration_output(HdVibrationOutput out, std::function<bool()> present)
	{
		if (g_hd_output && g_running)
			g_hd_output(hd_vibration_frames(0.f, 0.f, VibrationCue::None));
		g_hd_output = std::move(out);
		g_hd_present = std::move(present);
		g_running = false;
		g_low = g_high = 0.f;
		g_since = 0;
	}

	bool hd_vibration_supported()
	{
		return g_hd_output && (!g_hd_present || g_hd_present());
	}

	bool vibration_row_available()
	{
		return bool(g_output) || bool(g_hd_output);
	}

	std::vector<std::string> vibration_choices(int& index)
	{
		index = tweak_on(Tweak::Vibration) ? 1 : 0;
		return {"Off", "On"};
	}

	bool vibration_step(bool next)
	{
		int index{};
		const int n = int(vibration_choices(index).size());
		const int to = index + (next ? 1 : -1);
		if (to < 0 || to >= n)
			return false;
		vibration_stop();
		set_tweak(Tweak::Vibration, to != 0);
		if (to)
			vibration_pulse(); // On: felt at once
		const auto& path = tweaks_options_path();
		if (!path.empty())
			write_options(path, {{tweak_key(Tweak::Vibration), to ? "1" : "0"}});
		return true;
	}

	void vibration_set(float low, float high, VibrationCue cue)
	{
		if (!tweak_on(Tweak::Vibration))
		{
			vibration_stop();
			return;
		}
		const float scale = float(tweak_vibration_strength()) / 100.f;
		low = std::clamp(low, 0.f, 1.f) * scale;
		high = std::clamp(high, 0.f, 1.f) * scale;
		if (!hd_active())
			cue = VibrationCue::None; // the motor pads: the speeds alone
		++g_since;
		g_idle = 0;
		g_pulse = 0;
		if (low != g_low || high != g_high || cue != g_cue || (g_running && g_since >= VibrationRefreshCalls))
			send(low, high, cue);
	}

	void vibration_stop()
	{
		if (g_running || g_low > 0.f || g_high > 0.f)
			send(0.f, 0.f, VibrationCue::None);
	}

	void vibration_tick(bool racing)
	{
		++g_ticks;
		if (g_pulse)
		{
			if (--g_pulse == 0u)
				vibration_stop();
			return;
		}
		if (g_idle < VibrationIdleTicks)
			++g_idle;
		if (!racing || g_idle >= VibrationIdleTicks)
			vibration_stop();
	}

	void vibration_pulse()
	{
		if (!tweak_on(Tweak::Vibration) || !vibration_row_available())
			return;
		const float v = 0.7f * float(tweak_vibration_strength()) / 100.f;
		send(v, v, hd_active() ? VibrationCue::Bump : VibrationCue::None);
		g_pulse = VibrationPulseTicks;
	}
}

// Xbox CalcVibrationValues (0x114C60) and its surface table (0x1149C0), after OutRun2006Tweaks
// v0.6.1 (commit 08e5efb, https://github.com/emoose/OutRun2006Tweaks), Copyright (c) 2023 emoose,
// MIT licence (THIRD_PARTY_NOTICES.md). The labels in the comments are the Xbox code's.

namespace outrun::enhancements
{
	namespace
	{
		struct Car
		{
			std::uint8_t* p;
			std::size_t n;

			std::uint32_t u32(std::size_t o) const
			{
				std::uint32_t v = 0;
				if (o + 4 <= n)
					std::memcpy(&v, p + o, 4);
				return v;
			}

			std::int32_t i32(std::size_t o) const
			{
				return std::int32_t(u32(o));
			}

			float f32(std::size_t o) const
			{
				float v = 0.f;
				if (o + 4 <= n)
					std::memcpy(&v, p + o, 4);
				return v;
			}

			std::int16_t i16(std::size_t o) const
			{
				std::int16_t v = 0;
				if (o + 2 <= n)
					std::memcpy(&v, p + o, 2);
				return v;
			}

			void put32(std::size_t o, std::uint32_t v) const
			{
				if (o + 4 <= n)
					std::memcpy(p + o, &v, 4);
			}
		};

		// _ftol2: a 64-bit integer toward zero, of which the code keeps EAX (the low half); NaN and values
		// past the 64-bit range give the integer indefinite 0x8000000000000000, so EAX 0.
		std::uint32_t ftol(double v)
		{
			if (!(std::fabs(v) < 9223372036854775808.0))
				return 0u;
			return std::uint32_t(std::uint64_t(std::int64_t(std::trunc(v))));
		}
	}

	float vibration_surface(std::uint32_t a1, std::uint32_t a2, std::uint32_t stage, std::uint32_t& rough)
	{
		if (a1 > 0x400u)
		{
			if (a1 > 0x100000u)
			{
				switch (a1)
				{
				case 0x200000u:
					return 0.80000001f;
				case 0x400000u:
					if (a2 || stage == 0x12u || stage == 0x30u)
						return 0.25f;
					return 0.89999998f;
				case 0x800000u:
					return 0.5f;
				default:
					return 0.31f;
				}
			}
			if (a1 == 0x100000u)
				return 0.70999998f;
			if (a1 > 0x2000u)
				return a1 == 0x8000u ? 0.40000001f : 0.31f;
			if (a1 == 0x2000u || a1 == 0x800u || a1 == 0x1000u)
				return 0.34999999f;
			return 0.31f;
		}
		if (a1 == 0x400u)
			return 0.30000001f;
		if (a1 > 0x10u)
		{
			if (a1 == 0x80u)
				return 0.85000002f;
			if (a1 == 0x100u)
				return 0.44999999f;
			return a1 == 0x200u ? 0.34999999f : 0.31f;
		}
		if (a1 == 0x10u)
			return 0.89999998f;
		switch (a1)
		{
		case 1u:
			return 0.f;
		case 2u:
			if (a2)
				return 0.25f;
			switch (stage)
			{
			case 0xbu:
			case 0x29u:
				rough |= 1u;
				return 0.72999996f;
			case 0xdu:
			case 0x2bu:
				rough |= 1u;
				return 0.78999996f;
			case 0xeu:
			case 0x2cu:
				rough |= 1u;
				return 0.75999999f;
			default:
				return 0.25f;
			}
		case 4u:
			return 0.69999999f;
		case 8u:
			return 0.85000002f;
		default:
			return 0.31f;
		}
	}

	VibrationMotors vibration_calc(VibrationCalcState& st, const VibrationGame& g)
	{
		const Car e{g.car, g.car_size};
		float left = 0.f, right = 0.f;                // [esp+C] / [esp+10]
		const float lateral = e.f32(0x1d0);           // [esp+20]
		const float lateral_abs = std::fabs(lateral); // [esp+1C]
		std::uint32_t pulse = 0;                      // EDI: frames the left value holds
		VibrationCue cue = VibrationCue::None;
		const float speed = e.f32(0x1c4);
		std::uint32_t f8 = e.u32(8);
		if (f8 & 0x100u)
		{
			f8 = (f8 & ~0x100u) | ((e.u32(4) >> 23) & 0x100u);
			e.put32(8, f8);
		}
		auto common = [&] { // loc_114F6B: crash / contact / surface events
			const std::uint32_t f = e.u32(8);
			const bool hit = (f >> 6) & 1u, bit7 = (f & 0x80u) != 0;
			if (hit && !bit7)
			{
				left += e.f32(0x178) * 0.5f;
				pulse += 20;
				cue = VibrationCue::Contact;
				return;
			}
			auto impact = [&]
			{
				left += 0.75f;
				pulse += 15;
				st.hold = 0;
				cue = VibrationCue::Impact;
			};
			if (!hit && bit7)
			{
				impact();
				return;
			}
			// loc_115029
			bool check_skid = false;
			if (e.f32(0x1dc) == 0.f)
				check_skid = true;
			else if (e.f32(0x2dc) == 0.f)
			{
				impact();
				return;
			}
			else
				check_skid = true;
			if (check_skid && 0.f > e.f32(0x1e4) && e.f32(0x1e0) >= 0.f)
			{
				impact();
				return;
			}
			// loc_115080
			const std::uint32_t f4 = e.u32(4);
			if (f4 & 0x20000u)
			{
				if (f & 0x800u)
				{
					right += speed;
					cue = VibrationCue::Contact;
					return;
				}
				left += 0.75f;
				pulse += ftol(double(lateral_abs) * 10.0);
				if (pulse > 20u)
					pulse = 20u;
				st.hold = 0;
				cue = VibrationCue::Impact;
				return;
			}
			if (f4 & 0x10000u)
			{
				if (f & 0x1000u)
				{
					right += speed * 0.5f;
					cue = VibrationCue::Contact;
					return;
				}
				float other = 0.f;
				if (!g.event_speed || !g.event_speed(e.u32(0xdd4), other))
					return;
				pulse += ftol(std::fabs((other - speed) * 25.f));
				if (pulse > 20u)
					pulse = 20u;
				else if (pulse == 0u)
					return;
				left += 0.75f;
				st.hold = 0;
				cue = VibrationCue::Impact;
				return;
			}
			if (f & 0x2000u)
			{
				left += speed * 0.5f;
				pulse = 2;
				cue = VibrationCue::Contact;
				return;
			}
			if (pulse != 0u)
				return;
			if (e.u32(0x208) != e.u32(0x1d8))
			{
				left += 0.2f;
				pulse = 1;
				cue = VibrationCue::Gear;
				return;
			} // gear change
			if (lateral_abs > 0.0018f &&
			    ((lateral >= 0.f && 0.f > e.f32(0x1d4)) || (0.f > lateral && e.f32(0x1d4) >= 0.f)))
			{
				left += speed * 0.25f;
				pulse = 2;
				cue = VibrationCue::Drift;
				return; // drift direction change
			}
			if (lateral > 0.f)
			{
				if (0.33f > speed && lateral > 0.001f)
				{
					left += 0.3f;
					pulse = 10;
					cue = VibrationCue::Drift;
				}
				return;
			}
			if (-0.002f > lateral)
			{
				if (-0.004f > lateral && e.i32(0x38) > 0)
				{
					left += speed * 0.2f;
					pulse = 2;
				}
				else
				{
					left += 0.2f;
					pulse = 2;
				}
				cue = VibrationCue::Drift;
			}
		};
		if (!(speed > 0.f))
		{
			e.put32(8, e.u32(8) & 0xfffffebfu);
			common();
		}
		else if (e.u32(8) & 0x40u)
		{
			left = e.f32(0x178) * 0.5f;
			pulse = 20;
			cue = VibrationCue::Contact;
			common();
		}
		else
		{
			// loc_114D14: the ground under the four wheels
			const std::int32_t engine = std::abs(std::int32_t(e.i16(0xd34))) - 0x7d0;
			std::uint32_t rough = 0;
			bool stage_known = false;
			std::uint32_t stage = 0;
			auto surface = [&](std::uint32_t ground)
			{
				const std::uint32_t a2 = e.u32(0x5c);
				if (!stage_known && !a2 && (ground == 2u || ground == 0x400000u) && g.stage_unique)
				{
					stage = g.stage_unique();
					stage_known = true;
				}
				return vibration_surface(ground, a2, stage, rough);
			};
			float m = surface(e.u32(0x24c));
			for (std::size_t w : {0x250u, 0x254u, 0x258u})
			{
				const float r = surface(e.u32(w));
				if (r > m)
					m = r;
			}
			const float base = m * speed;
			const float small = base * 0.1f;
			right = small;
			if (small > 0.f)
				cue = VibrationCue::Surface;
			bool done = false;
			float dip = 0.f;
			bool bump = false;
			if (0.1f > e.f32(0x268) && m > 0.3f)
			{
				dip = 0.1f - e.f32(0x268);
				bump = true;
			}
			else if (e.f32(0x264) > -0.1f && m > 0.3f)
			{
				dip = e.f32(0x264) + 0.1f;
				bump = true;
			}
			if (bump)
			{ // loc_114E54: a bump under the car
				if (dip > 2.f)
					dip = 2.f;
				right = dip * speed * 0.01f + small;
				left = right * 3.f;
				pulse = 10;
				done = true;
				cue = VibrationCue::Bump;
			}
			else if (m > 0.7f)
			{ // loc_114E96: rough ground
				cue = VibrationCue::Rough;
				if (rough)
				{
					if (speed > 0.95f)
					{
						left = (m - 0.7f) * speed * 0.75f;
						pulse = 2;
					}
					right = (m - 0.7f) * small * 5.f;
				}
				else
				{
					left = base * 0.3f;
					right = small * 0.75f;
					pulse = 10;
					done = true;
				}
			}
			if (!done)
			{ // loc_114F25: the engine
				const std::int16_t rev = std::int16_t(engine);
				if (rev > 0)
				{
					const float r = float(rev) * 0.00001f;
					right += r * 2.f;
					left += r * 1.5f;
					pulse = 2;
					if (cue != VibrationCue::Rough)
						cue = VibrationCue::Engine;
				}
				else if (e.u32(4) & 0x8000000u)
				{
					const float r = speed * 0.1f;
					if (r > 0.1f)
					{
						right += r;
						left += r;
						pulse = 2;
						if (cue != VibrationCue::Rough)
							cue = VibrationCue::Engine;
					}
				}
				else if (e.u32(8) & 0x100u)
					right *= speed * 10.f + 1.f;
				else
				{
					right = 0.f;
					if (cue == VibrationCue::Surface)
						cue = VibrationCue::None;
				}
			}
			common();
		}
		// loc_1150E1: the motors
		if (0.01f > speed)
		{
			if (0.001f > speed || ++st.slow_frames > 600)
			{
				st.left = st.right = 0.f;
				st.cue = VibrationCue::None;
				return {0.f, 0.f, VibrationCue::None};
			}
		}
		else
			st.slow_frames = 0;
		if (right > 0.5f)
			right = 0.5f;
		st.right = right > 0.75f ? 0.75f : right;
		if (left > 0.75f)
			left = 0.75f;
		if (st.hold != 0u)
		{
			--st.hold;
			if (!(left > st.left))
				return {st.left, st.right, st.cue};
		}
		st.left = left;
		st.cue = cue;
		st.hold = pulse > 25u ? 25u : pulse;
		return {st.left, st.right, cue};
	}

	namespace
	{
		VibrationCalcState& game_state()
		{
			static VibrationCalcState s;
			return s;
		}
	}

	void vibration_game_frame(const VibrationGame& g)
	{
		if (!tweak_on(Tweak::Vibration))
			return;
		const auto m = vibration_calc(game_state(), g);
		vibration_set(m.left, m.right, m.cue);
	}
}

// DualSense HD haptics. crc32_with_seed and build_haptics_report are adapted from
// godot-dualsense-native (commit e7ac41f, native/src/ds_protocol.cpp,
// https://github.com/Lelisvaldo/godot-dualsense-native).
//
// MIT License
//
// Copyright (c) 2026 Lelisvaldo
//
// Permission is hereby granted, free of charge, to any person obtaining a copy
// of this software and associated documentation files (the "Software"), to deal
// in the Software without restriction, including without limitation the rights
// to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
// copies of the Software, and to permit persons to whom the Software is
// furnished to do so, subject to the following conditions:
//
// The above copyright notice and this permission notice shall be included in all
// copies or substantial portions of the Software.
//
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
// AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
// LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
// SOFTWARE.
// PC ports only (Windows, Linux, Mac); the console builds compile this file by directory.
#if defined(_WIN32) || defined(__linux__) || defined(__APPLE__)
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>

namespace outrun::enhancements::dualsense
{
	namespace
	{
		constexpr std::uint8_t CrcSeedOutput = 0xa2;
		constexpr std::uint8_t HapticsReportId = 0x32;
		constexpr std::uint8_t Sized = 0x80; // packet id flag: a length byte follows

		void put_u32(std::uint8_t* p, std::uint32_t v)
		{
			p[0] = std::uint8_t(v);
			p[1] = std::uint8_t(v >> 8);
			p[2] = std::uint8_t(v >> 16);
			p[3] = std::uint8_t(v >> 24);
		}
	}

	std::uint32_t crc32_with_seed(std::uint8_t seed, const std::uint8_t* data, std::size_t size)
	{
		std::uint32_t crc = 0xffffffffu;
		auto feed = [&crc](std::uint8_t byte)
		{
			crc ^= byte;
			for (int k = 0; k < 8; ++k)
				crc = (crc >> 1) ^ (0xedb88320u & (0u - (crc & 1u)));
		};
		feed(seed);
		for (std::size_t i = 0; i < size; ++i)
			feed(data[i]);
		return ~crc;
	}

	// [0] 0x32, [1] seq << 4, packet 0x11 (FE 00 00 00 00 FF counter), packet 0x12 (64 bytes of
	// s8 stereo PCM), zeros, CRC32 of bytes 0..137 in 138..141.
	void build_haptics_report(const std::int8_t (&samples)[2 * HapticsFramesPerReport], std::uint8_t counter,
	                          std::uint8_t seq, std::uint8_t (&out)[HapticsReportSize])
	{
		std::memset(out, 0, sizeof out);
		out[0] = HapticsReportId;
		out[1] = std::uint8_t((seq & 0x0f) << 4);
		const std::uint8_t control[7]{0xfe, 0, 0, 0, 0, 0xff, counter};
		out[2] = 0x11 | Sized;
		out[3] = sizeof control;
		std::memcpy(out + 4, control, sizeof control);
		out[11] = 0x12 | Sized;
		out[12] = 2 * HapticsFramesPerReport;
		std::memcpy(out + 13, samples, sizeof samples);
		put_u32(out + HapticsReportSize - 4, crc32_with_seed(CrcSeedOutput, out, HapticsReportSize - 4));
	}

	Haptics::Haptics(std::function<Link()> open) : open_(std::move(open)) {}

	Haptics::~Haptics()
	{
		stop();
	}

	void Haptics::start()
	{
		if (running_.exchange(true))
			return;
		thread_ = std::thread([this] { loop(); });
	}

	void Haptics::stop()
	{
		running_ = false;
		if (thread_.joinable())
			thread_.join();
	}

	void Haptics::usb_audio_fill(float* quad, int frames, int rate)
	{
		if (frames <= 0)
			return;
		float stereo[2 * 512];
		for (int done = 0; done < frames;)
		{
			const int n = std::min(frames - done, 512);
			synth_.render(stereo, n, rate);
			for (int i = 0; i < n; ++i)
			{
				quad[4 * (done + i) + 2] = stereo[2 * i];
				quad[4 * (done + i) + 3] = stereo[2 * i + 1];
			}
			done += n;
		}
	}

	void Haptics::loop()
	{
		using clock = std::chrono::steady_clock;
		const auto period = std::chrono::nanoseconds(1000000000ll * HapticsFramesPerReport / HapticsRate); // 10.67 ms
		Link link;
		auto next_open = clock::now();
		std::uint8_t counter = 0, seq = 0;
		int quiet_reports = 0;
		auto next = clock::now();
		auto drop = [&]
		{
			if (link.close)
				link.close();
			link = {};
			present_ = false;
			lost_ = false;
		};
		while (running_.load())
		{
			if (!link.write && !link.usb_audio)
			{
				if (clock::now() >= next_open)
				{
					link = open_();
					next_open = clock::now() + std::chrono::seconds(2);
					present_ = bool(link.write) || link.usb_audio;
				}
				std::this_thread::sleep_for(std::chrono::milliseconds(50));
				next = clock::now();
				continue;
			}
			if (lost_)
			{
				drop();
				continue;
			}
			if (link.usb_audio && link.alive && !link.alive())
			{
				drop();
				continue;
			}
			if (link.usb_audio)
			{
				std::this_thread::sleep_for(std::chrono::milliseconds(50));
				next = clock::now();
				continue;
			}
			// Bluetooth: one report per 32 frames; nothing while silent for half a second.
			if (synth_.silent())
			{
				if (++quiet_reports > 48)
				{
					std::this_thread::sleep_for(std::chrono::milliseconds(5));
					next = clock::now();
					continue;
				}
			}
			else
				quiet_reports = 0;
			float frames[2 * HapticsFramesPerReport];
			synth_.render(frames, HapticsFramesPerReport, HapticsRate);
			std::int8_t samples[2 * HapticsFramesPerReport];
			for (int i = 0; i < 2 * HapticsFramesPerReport; ++i)
				samples[i] = std::int8_t(std::lround(std::clamp(frames[i], -1.f, 1.f) * 127.f));
			std::uint8_t report[HapticsReportSize];
			build_haptics_report(samples, counter++, seq, report);
			seq = std::uint8_t((seq + 1) & 0x0f);
			if (!link.write(report, sizeof report))
			{
				drop();
				continue;
			}
			next += period;
			const auto now = clock::now();
			if (next > now)
				std::this_thread::sleep_until(next);
			else
				next = now;
		}
		if (link.close)
			link.close();
		present_ = false;
	}

	void register_hd_output(Haptics& haptics)
	{
		set_hd_vibration_output([&haptics](const HdVibration& v) { haptics.set(v); },
		                        [&haptics] { return haptics.present(); });
	}
}
#endif

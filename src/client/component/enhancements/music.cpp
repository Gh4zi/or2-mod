#include "enhancements/cd_switcher.hpp"
#include "platform/native_runtime.hpp"
#include <array>
#include <cstdio>
#include <numeric>
#include <random>
#include "enhancements/music_flac.hpp"
#include "enhancements/music_wav.hpp"
#include "enhancements/tweaks.hpp"
#include <algorithm>
#include <cstring>
#include <string_view>

namespace outrun::enhancements
{
	namespace
	{
		std::uint32_t u32(const std::vector<std::uint8_t>& f, std::size_t o)
		{
			return std::uint32_t(f[o]) | std::uint32_t(f[o + 1]) << 8 | std::uint32_t(f[o + 2]) << 16 |
			       std::uint32_t(f[o + 3]) << 24;
		}

		std::uint32_t u16(const std::vector<std::uint8_t>& f, std::size_t o)
		{
			return std::uint32_t(f[o]) | std::uint32_t(f[o + 1]) << 8;
		}

		std::int16_t sample(const std::vector<std::uint8_t>& f, const WavInfo& w, std::size_t o)
		{
			if (w.bits == 16u)
				return std::int16_t(std::uint16_t(f[o]) | std::uint16_t(f[o + 1]) << 8);
			if (w.bits == 24u)
				return std::int16_t(std::uint16_t(f[o + 1]) | std::uint16_t(f[o + 2]) << 8);
			float v;
			std::memcpy(&v, f.data() + o, 4);
			v = std::clamp(v, -1.f, 1.f);
			return std::int16_t(v * 32767.f);
		}
	}

	bool music_wav_parse(const std::vector<std::uint8_t>& f, WavInfo& w)
	{
		w = WavInfo{};
		if (f.size() < 12 || std::memcmp(f.data(), "RIFF", 4) || std::memcmp(f.data() + 8, "WAVE", 4))
			return false;
		bool fmt = false;
		for (std::size_t o = 12; o + 8 <= f.size();)
		{
			const std::uint32_t size = u32(f, o + 4);
			const std::size_t body = o + 8;
			if (!std::memcmp(f.data() + o, "fmt ", 4) && size >= 16 && body + size <= f.size())
			{
				w.format = u16(f, body);
				w.channels = u16(f, body + 2);
				w.rate = u32(f, body + 4);
				w.bits = u16(f, body + 14);
				if (w.format == 0xfffeu && size >= 26)
					w.format = u16(f, body + 24); // WAVE_FORMAT_EXTENSIBLE: the sub-format
				fmt = true;
			}
			else if (!std::memcmp(f.data() + o, "data", 4))
			{
				w.data = body;
				w.size = std::min<std::size_t>(size, f.size() - body);
				break;
			}
			if (body + size > f.size())
				return false;
			o = body + size + (size & 1u);
		}
		const bool pcm = (w.format == 1u && (w.bits == 16u || w.bits == 24u)) || (w.format == 3u && w.bits == 32u);
		if (!fmt || !w.size || !pcm || w.channels < 1 || w.channels > 2 || w.rate < 8000 || w.rate > 192000)
			return false;
		w.size -= w.size % (w.channels * w.bits / 8u);
		return w.size != 0;
	}

	std::size_t music_wav_decode(const std::vector<std::uint8_t>& f, const WavInfo& w, std::size_t at,
	                             std::size_t frames, std::vector<std::int16_t>& out)
	{
		const std::size_t bytes = w.bits / 8u, frame = w.channels * bytes;
		for (std::size_t n = 0; n < frames && at + frame <= w.size; ++n, at += frame)
		{
			const std::size_t o = w.data + at;
			const std::int16_t l = sample(f, w, o), r = w.channels == 2u ? sample(f, w, o + bytes) : l;
			out.push_back(l);
			out.push_back(r);
		}
		return at;
	}

	std::vector<std::string> music_custom_names(const std::string& track)
	{
		if (!tweak_on(Tweak::MusicWav))
			return {};
		const auto dot = track.rfind('.');
		if (dot == std::string::npos)
			return {};
		std::string ext = track.substr(dot);
		for (auto& c : ext)
			c = char(c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c);
		if (ext != ".ogg")
			return {};
		const std::string stem = track.substr(0, dot);
		return {stem + ".flac", stem + ".wav"};
	}

	namespace
	{
		// MSB-first bit reader over [at,end) of the file; any read past `end` sets `bad`.
		struct Bits
		{
			const std::uint8_t* p;
			std::size_t at, end;
			std::uint64_t cache{};
			int count{};
			bool bad{};

			Bits(const std::vector<std::uint8_t>& f, std::size_t from) : p(f.data()), at(from), end(f.size()) {}

			void fill()
			{
				while (count <= 56)
				{
					if (at >= end)
					{
						if (count == 0)
							bad = true;
						return;
					}
					cache |= std::uint64_t(p[at++]) << (56 - count);
					count += 8;
				}
			}

			std::uint32_t u(int n)
			{ // n <= 32
				if (n == 0)
					return 0;
				if (count < n)
				{
					fill();
					if (count < n)
					{
						bad = true;
						return 0;
					}
				}
				const std::uint32_t v = std::uint32_t(cache >> (64 - n));
				cache = n == 64 ? 0 : cache << n;
				count -= n;
				return v;
			}

			std::int32_t s(int n)
			{
				if (n == 0)
					return 0;
				const std::uint32_t v = u(n);
				return n == 32 ? std::int32_t(v) : std::int32_t(v << (32 - n)) >> (32 - n);
			}

			std::uint32_t unary()
			{ // zeros before the next one bit
				std::uint32_t zeros = 0;
				for (;;)
				{
					if (count == 0)
					{
						fill();
						if (count == 0)
						{
							bad = true;
							return 0;
						}
					}
					if (cache)
					{
						int lead = 0;
						std::uint64_t c = cache;
						while (!(c >> 56))
						{
							c <<= 8;
							lead += 8;
						}
						while (!(c >> 63))
						{
							c <<= 1;
							++lead;
						}
						if (lead < count)
						{
							zeros += std::uint32_t(lead);
							cache = lead == 63 ? 0 : cache << (lead + 1);
							count -= lead + 1;
							return zeros;
						}
					}
					zeros += std::uint32_t(count);
					cache = 0;
					count = 0;
					if (zeros > (1u << 24))
					{
						bad = true;
						return 0;
					}
				}
			}

			void align()
			{
				const int drop = count & 7;
				cache <<= drop;
				count -= drop;
			}

			std::size_t offset() const
			{
				return at - std::size_t(count / 8);
			}
		};

		std::uint32_t be(const std::vector<std::uint8_t>& f, std::size_t o, int n)
		{
			std::uint32_t v = 0;
			for (int i = 0; i < n; ++i)
				v = v << 8 | f[o + i];
			return v;
		}

		bool residual(Bits& b, std::uint32_t block, std::uint32_t order, std::int32_t* out)
		{
			const std::uint32_t method = b.u(2);
			if (method > 1u)
				return false;
			const int param_bits = method ? 5 : 4;
			const std::uint32_t escape = method ? 31u : 15u;
			const std::uint32_t parts_order = b.u(4), parts = 1u << parts_order;
			if ((block >> parts_order) < order || (block & (parts - 1u)))
				return false;
			std::uint32_t i = order;
			for (std::uint32_t part = 0; part < parts; ++part)
			{
				const std::uint32_t n = (block >> parts_order) - (part == 0 ? order : 0u);
				const std::uint32_t k = b.u(param_bits);
				if (k == escape)
				{
					const std::uint32_t raw = b.u(5);
					for (std::uint32_t j = 0; j < n; ++j)
						out[i++] = b.s(int(raw));
				}
				else
				{
					for (std::uint32_t j = 0; j < n; ++j)
					{
						const std::uint32_t v = (b.unary() << k) | b.u(int(k));
						out[i++] = std::int32_t(v >> 1) ^ -std::int32_t(v & 1u);
					}
				}
				if (b.bad)
					return false;
			}
			return true;
		}

		bool subframe(Bits& b, std::uint32_t block, int bps, std::int32_t* out)
		{
			if (bps > 32 || b.u(1))
				return false;
			const std::uint32_t type = b.u(6);
			int wasted = 0;
			if (b.u(1))
			{
				wasted = int(b.unary()) + 1;
				bps -= wasted;
				if (bps <= 0)
					return false;
			}
			if (type == 0u)
			{
				const std::int32_t v = b.s(bps);
				std::fill(out, out + block, v);
			}
			else if (type == 1u)
			{
				for (std::uint32_t i = 0; i < block; ++i)
					out[i] = b.s(bps);
			}
			else if (type >= 8u && type <= 12u)
			{
				const std::uint32_t order = type - 8u;
				if (order > block)
					return false;
				for (std::uint32_t i = 0; i < order; ++i)
					out[i] = b.s(bps);
				if (!residual(b, block, order, out))
					return false;
				for (std::uint32_t i = order; i < block; ++i)
				{
					std::int64_t p = 0;
					switch (order)
					{
					case 1:
						p = out[i - 1];
						break;
					case 2:
						p = 2 * std::int64_t(out[i - 1]) - out[i - 2];
						break;
					case 3:
						p = 3 * std::int64_t(out[i - 1]) - 3 * std::int64_t(out[i - 2]) + out[i - 3];
						break;
					case 4:
						p = 4 * std::int64_t(out[i - 1]) - 6 * std::int64_t(out[i - 2]) + 4 * std::int64_t(out[i - 3]) -
						    out[i - 4];
						break;
					default:
						break;
					}
					out[i] = std::int32_t(out[i] + p);
				}
			}
			else if (type >= 32u)
			{
				const std::uint32_t order = (type & 31u) + 1u;
				if (order > block)
					return false;
				for (std::uint32_t i = 0; i < order; ++i)
					out[i] = b.s(bps);
				const std::uint32_t precision = b.u(4) + 1u;
				if (precision == 16u)
					return false;
				const std::int32_t shift = b.s(5);
				if (shift < 0)
					return false;
				std::int32_t coef[32];
				for (std::uint32_t j = 0; j < order; ++j)
					coef[j] = b.s(int(precision));
				if (!residual(b, block, order, out))
					return false;
				for (std::uint32_t i = order; i < block; ++i)
				{
					std::int64_t sum = 0;
					for (std::uint32_t j = 0; j < order; ++j)
						sum += std::int64_t(coef[j]) * out[i - 1 - j];
					out[i] = std::int32_t(out[i] + (sum >> shift));
				}
			}
			else
				return false;
			if (wasted)
				for (std::uint32_t i = 0; i < block; ++i)
					out[i] = std::int32_t(std::uint32_t(out[i]) << wasted);
			return !b.bad;
		}

		std::int16_t to16(std::int32_t v, int bps)
		{
			if (bps > 16)
				v >>= bps - 16;
			else if (bps < 16)
				v = std::int32_t(std::uint32_t(v) << (16 - bps));
			return std::int16_t(std::clamp(v, -32768, 32767));
		}

		// One frame at `at`: false when it is not a valid frame.
		bool frame(const std::vector<std::uint8_t>& f, const FlacInfo& info, std::size_t at, std::size_t& next,
		           std::vector<std::int16_t>& out, std::vector<std::int32_t>& work)
		{
			Bits b(f, at);
			if (b.u(14) != 0x3ffeu || b.u(1))
				return false;
			b.u(1); // blocking strategy: the frame/sample number below is not needed for straight playback
			const std::uint32_t bs_code = b.u(4), sr_code = b.u(4), assign = b.u(4), size_code = b.u(3);
			if (b.u(1) || bs_code == 0u || sr_code == 15u || assign > 10u || size_code == 3u)
				return false;
			// UTF-8 style frame/sample number
			const std::uint32_t lead = b.u(8);
			int extra = 0;
			if (lead >= 0xfeu)
				extra = 6;
			else if (lead >= 0xfcu)
				extra = 5;
			else if (lead >= 0xf8u)
				extra = 4;
			else if (lead >= 0xf0u)
				extra = 3;
			else if (lead >= 0xe0u)
				extra = 2;
			else if (lead >= 0xc0u)
				extra = 1;
			else if (lead >= 0x80u)
				return false;
			for (int i = 0; i < extra; ++i)
				if ((b.u(8) & 0xc0u) != 0x80u)
					return false;
			std::uint32_t block;
			if (bs_code == 1u)
				block = 192u;
			else if (bs_code <= 5u)
				block = 576u << (bs_code - 2u);
			else if (bs_code == 6u)
				block = b.u(8) + 1u;
			else if (bs_code == 7u)
				block = b.u(16) + 1u;
			else
				block = 256u << (bs_code - 8u);
			if (sr_code == 12u)
				b.u(8);
			else if (sr_code == 13u || sr_code == 14u)
				b.u(16);
			b.u(8); // CRC-8
			static constexpr int Sizes[8]{0, 8, 12, 0, 16, 20, 24, 32};
			const int bps = size_code ? Sizes[size_code] : int(info.bits);
			const std::uint32_t channels = assign < 8u ? assign + 1u : 2u;
			if (b.bad || channels != info.channels || bps < 4 || bps > 32)
				return false;
			work.resize(std::size_t(block) * 2u);
			std::int32_t* ch[2]{work.data(), work.data() + block};
			for (std::uint32_t c = 0; c < channels; ++c)
			{
				const bool side = (assign == 8u && c == 1u) || (assign == 9u && c == 0u) || (assign == 10u && c == 1u);
				if (!subframe(b, block, bps + (side ? 1 : 0), ch[c]))
					return false;
			}
			b.align();
			b.u(16); // CRC-16
			if (b.bad)
				return false;
			const std::size_t base = out.size();
			out.resize(base + std::size_t(block) * 2u);
			for (std::uint32_t i = 0; i < block; ++i)
			{
				std::int32_t l = ch[0][i], r = channels == 2u ? ch[1][i] : l;
				if (assign == 8u)
					r = l - r; // left/side
				else if (assign == 9u)
					l = l + r; // side/right
				else if (assign == 10u)
				{
					const std::int32_t mid = std::int32_t(std::uint32_t(l) << 1) | (r & 1);
					l = (mid + r) >> 1;
					r = (mid - r) >> 1;
				}
				out[base + i * 2] = to16(l, bps);
				out[base + i * 2 + 1] = to16(r, bps);
			}
			next = b.offset();
			return true;
		}
		// FLAC Vorbis comments use little-endian lengths inside a big-endian block.
		void read_loop_tags(const std::vector<std::uint8_t>& file, std::size_t at, std::size_t end, FlacInfo& info)
		{
			auto field = [&](std::string_view& value)
			{
				if (end - at < 4)
					return false;
				const auto size = u32(file, at);
				at += 4;
				if (size > end - at)
					return false;
				value = std::string_view(reinterpret_cast<const char*>(file.data() + at), size);
				at += size;
				return true;
			};

			std::string_view tag;
			if (!field(tag) || end - at < 4) // vendor
				return;
			const auto count = u32(file, at);
			at += 4;
			constexpr std::uint64_t missing = 1ull << 36; // STREAMINFO sample count is 36 bits
			std::uint64_t start = missing, stop = missing, length = missing;
			for (std::uint32_t i = 0; i < count; ++i)
			{
				if (!field(tag))
					return;
				const auto eq = tag.find('=');
				if (eq != 9 && eq != 7 && eq != 10)
					continue;
				std::string key(tag.substr(0, eq));
				for (auto& c : key)
					if (c >= 'a' && c <= 'z')
						c = char(c - 'a' + 'A');
				auto* target = key == "LOOPSTART" ? &start : key == "LOOPEND" ? &stop :
							   key == "LOOPLENGTH" ? &length : nullptr;
				if (!target)
					continue;
				if (*target != missing || tag.size() == eq + 1)
					return;
				std::uint64_t value = 0;
				for (char c : tag.substr(eq + 1))
				{
					if (c < '0' || c > '9')
						return;
					value = value * 10 + (c - '0');
					if (value >= missing)
						return;
				}
				*target = value;
			}
			if (length != missing)
				stop = start + length;
			if (start < stop && stop <= info.samples)
			{
				info.loop_start = start;
				info.loop_end = stop;
			}
		}

	}

	bool music_flac_parse(const std::vector<std::uint8_t>& f, FlacInfo& info)
	{
		info = FlacInfo{};
		if (f.size() < 42 || std::memcmp(f.data(), "fLaC", 4))
			return false;
		std::size_t o = 4;
		bool streaminfo = false;
		for (;;)
		{
			if (o + 4 > f.size())
				return false;
			const std::uint32_t head = f[o], length = be(f, o + 1, 3);
			const std::size_t body = o + 4;
			if (length > f.size() - body)
				return false;
			if ((head & 0x7fu) == 0u && length >= 34u)
			{
				const std::uint64_t packed = std::uint64_t(be(f, body + 10, 4)) << 32 | be(f, body + 14, 4);
				info.rate = std::uint32_t(packed >> 44);
				info.channels = std::uint32_t(packed >> 41 & 7u) + 1u;
				info.bits = std::uint32_t(packed >> 36 & 31u) + 1u;
				info.samples = packed & 0xfffffffffull;
				streaminfo = true;
			}
			else if ((head & 0x7fu) == 4u && streaminfo)
				read_loop_tags(f, body, body + length, info);
			o = body + length;
			if (head & 0x80u)
				break;
		}
		if (!streaminfo || info.channels > 2u || info.rate < 8000u || info.rate > 192000u || info.bits < 4u ||
		    info.bits > 32u)
			return false;
		info.first = o;
		info.size = f.size();
		return o < f.size();
	}

	std::size_t music_flac_decode(const std::vector<std::uint8_t>& f, const FlacInfo& info, std::size_t at,
	                              std::vector<std::int16_t>& out)
	{
		std::vector<std::int32_t> work;
		// A damaged frame is skipped: search the next frame sync (FF F8 / FF F9).
		while (at + 2 <= info.size)
		{
			std::size_t next = 0;
			if (f[at] == 0xffu && (f[at + 1] & 0xfeu) == 0xf8u && frame(f, info, at, next, out, work))
				return next;
			++at;
		}
		return info.size;
	}

	namespace
	{
		// 5C9AB0: the unlock bit of each track (tracks 0..6 are always available).
		constexpr unsigned Unlocks5c9ab0[CdSwitcherTracks]{174, 174, 174, 174, 174, 174, 174, 172, 173, 174,
		                                                   175, 176, 177, 178, 179, 180, 181, 182, 183, 184,
		                                                   185, 186, 187, 188, 189, 190, 191, 192};
		// OutRun2006Tweaks.ini [CDTracks] names of the 771AD8 tracks 0..27.
		constexpr const char* Titles[CdSwitcherTracks]{"Splash Wave",
		                                               "Magical Sound Shower",
		                                               "Passing Breeze",
		                                               "Risky Ride",
		                                               "Shiny World",
		                                               "Night Flight",
		                                               "Life was a Bore",
		                                               "Radiation",
		                                               "Night Bird",
		                                               "Splash Wave (1986)",
		                                               "Magical Sound Shower (1986)",
		                                               "Passing Breeze (1986)",
		                                               "Shake the Street (1989)",
		                                               "Rush a Difficulty (1989)",
		                                               "Who are You (1989)",
		                                               "Keep Your Heart (1989)",
		                                               "Splash Wave (EuroMix)",
		                                               "Magical Sound Shower (EuroMix)",
		                                               "Passing Breeze (EuroMix)",
		                                               "Risky Ride (Guitar Mix)",
		                                               "Shake the Street (ARRANGED)",
		                                               "Who are You (ARRANGED)",
		                                               "Rush a Difficulty (ARRANGED)",
		                                               "Keep your Heart (ARRANGED)",
		                                               "Shiny World (Prototype)",
		                                               "Night Flight (Prototype)",
		                                               "Life was a Bore (Instrumental)",
		                                               "Night Flight (Instrumental)"};
		// OutRun2006Tweaks' CDSwitcher: 2 seconds, the last 0.75 fading (game frames, 60 a second).
		constexpr int TitleFrames = 120, TitleFadeFrames = 45;
		bool g_next_held{}, g_prev_held{};
		int g_title_frames{}, g_title_track{-1};

		// cd_switcher_shuffle: one order for the whole run, drawn at the first use.
		const int* shuffled_order()
		{
			static const auto order = []
			{
				std::array<int, CdSwitcherTracks> tracks{};
				std::iota(tracks.begin(), tracks.end(), 0);
				std::mt19937 generator{std::random_device{}()};
				std::shuffle(tracks.begin(), tracks.end(), generator);
				return tracks;
			}();
			return order.data();
		}
	}

	int cd_switcher_step(int current, bool next, const std::function<bool(int)>& unlocked, const int* order)
	{
		const int from = current >= 0 && current < CdSwitcherTracks ? current : 0;
		int index = from;
		if (order)
		{
			const auto position = std::find(order, order + CdSwitcherTracks, from);
			if (position != order + CdSwitcherTracks)
				index = static_cast<int>(position - order);
		}
		const int step = next ? 1 : CdSwitcherTracks - 1;
		for (int count = 1; count < CdSwitcherTracks; ++count)
		{
			index = (index + step) % CdSwitcherTracks;
			const int track = order ? order[index] : index;
			if (!unlocked || unlocked(track))
				return track;
		}
		return from;
	}

	const char* cd_switcher_track_title(int track)
	{
		return track >= 0 && track < CdSwitcherTracks ? Titles[track] : nullptr;
	}

	bool cd_switcher_title(std::string& text, std::uint32_t& argb)
	{
		if (g_title_frames <= 0 || !tweak_on(Tweak::CdSwitcherTitle) || !cd_switcher_track_title(g_title_track))
			return false;
		char buf[64];
		std::snprintf(buf, sizeof buf, "#%02d. %s", g_title_track + 1, Titles[g_title_track]);
		text = buf;
		const std::uint32_t alpha =
		    g_title_frames > TitleFadeFrames ? 0xffu : std::uint32_t(float(g_title_frames) / TitleFadeFrames * 255.0f);
		argb = alpha << 24 | 0xffffffu;
		return true;
	}

	bool cd_switcher_unlocked(const std::uint8_t* license, std::size_t size, int track)
	{
		if (track < 0 || track >= CdSwitcherTracks)
			return false;
		if (track <= 6)
			return true;
		const unsigned bit = Unlocks5c9ab0[unsigned(track)];
		const std::size_t at = 0x28 + bit / 8; // 4474E0 on 7C23E0
		return license && at < size && (license[at] & (1u << (bit % 8))) != 0;
	}

	CdSwitcherKeys& cd_switcher_keys()
	{
		static CdSwitcherKeys k;
		return k;
	}

	bool parse_cd_switcher_pad(const std::string& name, CdSwitcherPad& pad)
	{
		if (name == "dpad_up")
		{
			pad = CdSwitcherPad::DpadUp;
			return true;
		}
		if (name == "none")
		{
			pad = CdSwitcherPad::None;
			return true;
		}
		return false;
	}

	void cd_switcher_frame(platform::NativeRuntimeContext& c, bool next_held, bool prev_held)
	{
		const bool next = next_held && !g_next_held, prev = prev_held && !g_prev_held;
		g_next_held = next_held;
		g_prev_held = prev_held;
		if (c.mode_state.current != 16u)
		{
			g_title_frames = 0;
			return;
		}
		if (g_title_frames > 0)
			--g_title_frames;
		if (!tweak_on(Tweak::CdSwitcher) || (!next && !prev))
			return;
		auto& f = c.event_function36;
		const auto& license = f.frontend_profiles.active;
		const int current = std::int8_t(f.music_globals.track_830364);
		const int track = cd_switcher_step(
		    current, next, [&](int t) { return cd_switcher_unlocked(license.data(), license.size(), t); },
		    tweak_on(Tweak::CdSwitcherShuffle) ? shuffled_order() : nullptr);
		if (track == current)
			return;
		f.music_globals.track_830364 = std::uint8_t(track); // 48B1D0
		++f.music_play_requests;
		f.music_last_track = std::uint32_t(track);
		if (f.music_play)
			(void)f.music_play(f.music_user, 0u, unsigned(track), 1u); // 401000(0, track, 1), as 4868C5
		g_title_track = track;
		g_title_frames = TitleFrames;
	}
}

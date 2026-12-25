#include "driving/pc_wall_rebound.hpp"
#include "driving/pc_wall_response.hpp"
#include "driving/pc_x87.hpp"
#include <cmath>
#include <cstring>
#include <limits>

namespace outrun::driving
{
	namespace
	{
		std::int32_t signed32(std::uint32_t u)
		{
			std::int32_t v;
			std::memcpy(&v, &u, 4);
			return v;
		}

		std::int16_t signed16(std::uint16_t u)
		{
			std::int16_t v;
			std::memcpy(&v, &u, 2);
			return v;
		}

		std::int32_t truncate_sse(float f)
		{
			// CVTTSS2SI produces integer indefinite on NaN/out-of-range, not C++ UB.
			if (!(f >= -2147483648.0f && f < 2147483648.0f))
				return std::numeric_limits<std::int32_t>::min();
			return static_cast<std::int32_t>(f);
		}

		CourseProbe read3(Bytes b, std::size_t o)
		{
			return {b.f32(o), b.f32(o + 4), b.f32(o + 8)};
		}

		void write3(Bytes b, std::size_t o, CourseProbe p)
		{
			b.putf(o, p.x);
			b.putf(o + 4, p.y);
			b.putf(o + 8, p.z);
		}

		X87 length(CourseProbe p)
		{
			X87 sq = X87(p.x) * p.x;
			sq += X87(p.y) * p.y;
			sq += X87(p.z) * p.z;
			return x87_sqrt(sq);
		}

		CourseProbe tangent(CourseProbe p, CourseProbe n)
		{
			X87 dot = X87(p.y) * n.y;
			dot += X87(p.x) * n.x;
			dot += X87(n.z) * p.z;
			return {static_cast<float>(X87(p.x) - dot * n.x), static_cast<float>(X87(p.y) - dot * n.y),
			        static_cast<float>(X87(p.z) - dot * n.z)};
		}

		bool entrapment(Bytes event, std::uint16_t position, const WallResponseContext& c, Bytes table)
		{
			// The original resolves stage BEFORE testing event+0x5C.
			event.check(0x5c, 16);
			const auto stage = pc_stage_number(c.stages, event.u32(0x68));
			if (event.u32(0x5c) != 0)
				return false;
			if (stage < 0)
				throw std::out_of_range("negative wall-entrapment stage");
			const std::uint64_t offset = std::uint64_t(stage) * 64;
			if (offset > std::numeric_limits<std::size_t>::max())
				throw std::out_of_range("wall-entrapment offset overflow");
			const auto row = table.sub(static_cast<std::size_t>(offset), 64);
			for (unsigned k = 0; k < 16; ++k)
			{
				const int lo = row.i16(k * 4);
				if (lo < 0)
					return false;
				if (int(position) >= lo && int(position) <= row.i16(k * 4 + 2))
					return true;
			}
			return false;
		}
	}

	std::optional<std::size_t> pc_find_stage_record(const PcStageViews& s, std::uint32_t id)
	{
		if (s.count <= 0)
			return std::nullopt;
		const auto bytes = std::uint64_t(s.count) * 0x78u;
		if (bytes > std::numeric_limits<std::size_t>::max())
			throw std::out_of_range("stage record count overflow");
		s.records.check(0, static_cast<std::size_t>(bytes));
		for (std::size_t k = 0; k < static_cast<std::size_t>(s.count); ++k)
			if (s.records.u32(k * 0x78 + 4) == id)
				return k;
		return std::nullopt;
	}

	std::int32_t pc_stage_number(const PcStageViews& s, std::uint32_t id)
	{
		const auto index = pc_find_stage_record(s, id);
		if (!index)
			return s.fallback_descriptor.i32(0);
		if (*index >= s.descriptors.size())
			throw std::out_of_range("missing explicit stage descriptor");
		return s.descriptors[*index].i32(0);
	}

	bool check_crush_entrapment_length(Bytes e, std::uint16_t p, const WallResponseContext& c)
	{
		return entrapment(e, p, c, c.crush_ranges);
	}

	bool check_friction_entrapment_length(Bytes e, std::uint16_t p, const WallResponseContext& c)
	{
		return entrapment(e, p, c, c.friction_ranges);
	}

	void set_collision_timer(Bytes e, std::int32_t mode, std::uint8_t level)
	{
		std::int32_t timer;
		if (mode == 2)
			timer = 120;
		else if ((mode == 0 || mode == 1) && level > 1)
			timer = 180;
		else
			return;
		if (e.i32(0xdec) < timer)
			e.puti(0xdec, timer);
	}

	void calc_rebound_heading(Bytes e, std::int16_t difference)
	{
		e.check(0, 0xd50);
		const int quarter = -int(difference) / 4;
		const auto delta = signed16(std::uint16_t(std::uint16_t(e.i16(0xd4e)) - std::uint16_t(e.i16(0xd4c))));
		int half = int(delta) / 2;
		if ((half + quarter) * quarter < 0)
			half = -(quarter / 2);
		e.puti(0x290, 1);
		e.put16(0x286, std::uint16_t(int(std::uint16_t(e.i16(0x160))) + half + quarter - int(difference)));
	}

	void calc_friction_status(Bytes e, Bytes w, float angle, PcMatrixStack& s, const WallResponseContext& c)
	{
		// Resolve and validate everything which can reject BEFORE changing state.
		e.check(0, event_size);
		w.check(0, work_size);
		s.current();
		const auto position = std::uint16_t(e.i16(0x64));
		const bool crush = check_crush_entrapment_length(e, position, c);
		const bool friction = check_friction_entrapment_length(e, position, c);
		const float rotation = angle * ((e.u8(0x281) & 1u) ? c.rotation_odd : c.rotation_even);
		const auto units = signed16(std::uint16_t(truncate_sse(rotation)));
		constexpr float angle_scale = 0x1.921fb6p-14f; // bits 0x38C90FDB
		const float radians = static_cast<float>(X87(units) * angle_scale);
		set_collision_timer(e, 0, c.level);
		w.put32(0x244, ((w.u32(0x244) | 8u) & ~16u) | ((crush || friction) ? 16u : 0u));
		const auto value = e.u32(0x1f4);
		int a, b;
		if (crush && friction)
		{
			a = (value >> 7) & 255;
			b = (value >> 3) & 255;
		}
		else if (!crush && !friction)
		{
			a = (value >> 8) & 255;
			b = (value >> 7) & 255;
		}
		else
		{
			a = (value >> 7) & 255;
			b = (value >> 6) & 255;
		}
		if (!(e.u32(0x2a8) & 0x010f0020u))
			b = a;
		const auto decay = truncate_sse(static_cast<float>(b - a) * e.f32(0xdb4));
		b = signed32(std::uint32_t(b) - std::uint32_t(decay));
		if (e.u32(0xdf8))
			b /= 3;
		if (int(e.u8(0x282)) < b)
			e.put8(0x282, static_cast<std::uint8_t>(b));
		// NOT Push/Pop: the caller's current matrix is overwritten and retained.
		pc_matrix_identity(s);
		pc_matrix_rotate_y(s, radians);
		pc_matrix_multiply_current(s, w.sub(0x10, 64));
		pc_matrix_store_rotation(s, w.sub(0x10, 44));
		const auto original = read3(w, 0x5c), normal = read3(w, 0x64c);
		const float magnitude = static_cast<float>(length(original));
		auto projected = tangent(original, normal);
		const X87 projected_length = length(projected);
		// 0x40F080 leaves output unchanged at/below the double literal 1e-4.
		if (projected_length > X87(1.0e-4))
		{
			const X87 scale = X87(magnitude) / projected_length;
			projected = {static_cast<float>(scale * projected.x), static_cast<float>(scale * projected.y),
			             static_cast<float>(scale * projected.z)};
		}
		const float cross_y = static_cast<float>(X87(original.z) * projected.x - X87(original.x) * projected.z);
		if (e.u8(0x281) < 2 ? cross_y < 0.0f : cross_y > 0.0f)
			write3(w, 0x5c, projected);
	}

	namespace
	{
		X87 pc_atan2(float y, float x)
		{
			return x87_atan2(X87(y), X87(x)); // flds y; flds x; fpatan (ST0 kept)
		}

		constexpr float angle_units = 0x1.45f306p+13f; // 6282C0 bits4622F983

		void preflight_route_set(const PcRouteContext& c, std::int32_t index)
		{
			if (index < 0)
				throw std::out_of_range("negative route index");
			if (index >= 14)
				return;
			c.choices.check(std::size_t(index) * 4, 4);
			if (c.mode == 4)
			{
				c.choices.check(0, 56);
				c.save.check(std::size_t(c.slot) * 0x6c, 0x3c);
				c.save.check(0x364, 4);
			}
		}

		bool route_auto_enabled(const PcRouteContext& c)
		{
			return c.enabled[0] || c.enabled[1] || c.enabled[2];
		}

		int route_auto_value(const PcRouteContext& c, std::int32_t index)
		{
			if (index < 0)
				throw std::out_of_range("negative route index");
			if (!route_auto_enabled(c))
				return -1;
			if (c.choices.u32(std::size_t(index) * 4) != 2)
				return -1;
			const auto a = c.selection.i32(0x2c), b = c.selection.i32(0x30);
			if (a == -1 && b != -1)
				return 1;
			if (a != -1 && b == -1)
				return 0;
			return -1;
		}

		void preflight_route_get(const PcRouteContext& c, std::int32_t index)
		{
			const auto value = route_auto_value(c, index);
			if (value >= 0)
				preflight_route_set(c, index);
			if (index < 14)
				c.choices.check(std::size_t(index) * 4, 4);
		}

		std::uint32_t stage_property_value(const PcStageViews& s, std::uint32_t key, Bytes cache)
		{
			cache.check(0, 8);
			if (cache.u32(0) == key)
				return cache.u32(4);
			const auto pos = pc_find_stage_record(s, key);
			return pos ? s.records.u32(*pos * 0x78 + 8) : 0u;
		}

		void preflight_sound(const PcSoundQueue& q)
		{
			if ((q.control & 3u) != 2 || (q.control & 16u))
				return;
			q.state.check(0, 8);
			if (q.state.u32(0) == q.state.u32(4))
				return;
			q.entries.check(0, 128);
			if (q.state.u32(4) >= 32)
				throw std::out_of_range("invalid sound queue write cursor");
		}

		void simple_heading(Bytes e, std::int16_t difference)
		{
			e.put32(0x290, 0);
			e.put16(0x286, std::uint16_t(std::uint16_t(e.i16(0x160)) - (int(difference) * 5) / 4));
		}
	}

	std::uint32_t pc_stage_property(const PcStageViews& s, std::uint32_t key, Bytes cache)
	{
		const auto value = stage_property_value(s, key, cache);
		if (cache.u32(0) != key)
		{
			cache.put32(0, key);
			cache.put32(4, value);
		}
		return value;
	}

	std::uint32_t pc_pack_route(Bytes choices)
	{
		choices.check(0, 56);
		std::uint32_t result = 0;
		for (unsigned n = 14; n != 0; --n)
			result = (result << 2) | (choices.u32((n - 1) * 4) & 3u);
		return result;
	}

	void pc_unpack_route(Bytes choices, std::uint32_t packed)
	{
		choices.check(0, 56);
		for (unsigned n = 0; n < 14; ++n)
		{
			choices.put32(n * 4, packed & 3u);
			packed >>= 2;
		}
	}

	void pc_save_route_progress(Bytes save, std::uint8_t slot, std::uint32_t packed, std::uint32_t clock)
	{
		auto row = save.sub(std::size_t(slot) * 0x6c, 0x3c);
		unsigned n = 0;
		auto tail = packed;
		while (n < 14 && (tail & 3u) != 2)
		{
			tail >>= 2;
			++n;
		}
		if (n > row.u32(0x38))
		{
			row.put32(0x38, n);
			row.put32(0x34, packed);
			row.put32(0x30, clock);
		}
	}

	void pc_set_route_choice(PcRouteContext& c, std::int32_t index, std::uint32_t value)
	{
		preflight_route_set(c, index);
		if (index >= 14)
			return;
		c.choices.put32(std::size_t(index) * 4, value);
		if (c.mode == 4)
		{
			pc_save_route_progress(c.save, c.slot, pc_pack_route(c.choices), c.clock);
			pc_unpack_route(c.choices, c.save.u32(0x364));
		}
	}

	std::uint32_t pc_get_route_choice(PcRouteContext& c, std::int32_t index)
	{
		preflight_route_get(c, index);
		const auto value = route_auto_value(c, index);
		if (value >= 0)
			pc_set_route_choice(c, index, std::uint32_t(value));
		return index < 14 ? c.choices.u32(std::size_t(index) * 4) : 2u;
	}

	void pc_enqueue_sound(PcSoundQueue& q, std::uint32_t command)
	{
		preflight_sound(q);
		if ((q.control & 3u) != 2 || (q.control & 16u))
			return;
		if (q.state.u32(0) == q.state.u32(4))
			return;
		for (unsigned n = 0; n < 32; ++n)
			if (q.entries.u32(n * 4) == command)
				return;
		auto pos = q.state.u32(4);
		q.entries.put32(pos * 4, command);
		q.state.put32(4, pos == 31 ? 0u : pos + 1u);
	}

	void calc_rebound_heading_float(Bytes e, std::int16_t difference)
	{
		e.check(0, event_size);
		X87 magnitude = X87(e.f32(0xdbc)) * e.f32(0x1c4);
		magnitude *= 30.0f;
		const float limit = static_cast<float>(magnitude), lateral = e.f32(0x26c);
		e.put32(0x290, 2);
		if (limit > x87_abs(X87(lateral)))
		{
			const float a = limit * limit, b = lateral * lateral;
			const float root = x87_float(x87_sqrt(X87(a - b)));
			const float angle = static_cast<float>(pc_atan2(lateral, root) * angle_units);
			e.put16(0x286, std::uint16_t(std::uint16_t(e.i16(0xd4c)) + std::uint16_t(truncate_sse(angle))));
		}
		else
		{
			simple_heading(e, difference);
			e.put8(0x282, 0);
		}
	}

	void pc_direction_xz(float ax, float az, float bx, float bz, Bytes out_x, Bytes out_z)
	{
		out_x.check(0, 4);
		out_z.check(0, 4);
		float x = ax - bx, z = az - bz;
		X87 sq = X87(x) * x;
		sq += X87(0.0f);
		sq += X87(z) * z;
		const X87 length = x87_sqrt(sq);
		if (length > X87(1.0e-4))
		{
			const X87 scale = X87(1.0f) / length;
			x = static_cast<float>(scale * x);
			z = static_cast<float>(scale * z);
		}
		// FUCOMIP/LAHF/TEST/JNP selects +1 only when length is exactly zero;
		// unordered stays on the stored-Z path. Tiny positive lengths stay raw.
		if (length == X87(0.0f))
			z = 1.0f;
		out_x.putf(0, x);
		out_z.putf(0, z);
	}

	void cw_rebound_status(Bytes e, Bytes w, CourseProbe normal, WallReboundContext& c)
	{
		e.check(0, event_size);
		w.check(0, work_size);
		const bool crush = check_crush_entrapment_length(e, std::uint16_t(e.i16(0x64)), c.response);
		const bool assisted = e.u32(0xdf8) != 0;
		const bool query_route = !assisted && e.u32(0x1f4) >= 100 && e.u8(0x284) == 0 && e.u32(0x5c) != 0;
		if (query_route)
		{
			const auto property = stage_property_value(c.response.stages, e.u32(0x68), c.stage_cache);
			preflight_route_get(c.route, signed32(property));
		}
		if (e.i8(0xd23) <= 0)
			preflight_sound(c.sounds);
		e.put32(8, (e.u32(8) & ~64u) | 256u);
		set_collision_timer(e, 1, c.response.level);
		const float negative_z = 0.0f - normal.z;
		const float angle = static_cast<float>(pc_atan2(negative_z, normal.x) * angle_units);
		auto heading = std::uint32_t(truncate_sse(angle));
		const int delta = signed16(std::uint16_t(heading - std::uint16_t(e.i16(0xd4c))));
		if (std::abs(delta) >= 0x4000)
			heading -= 0x8000u;
		const auto difference = signed16(std::uint16_t(std::uint16_t(e.i16(0x160)) - heading));
		if (crush)
		{
			const float t = 1.0f - e.f32(0xdb4);
			const float u = t * 0.25f;
			const float factor = 1.0f - u;
			for (unsigned k = 0; k < 3; ++k)
				w.putf(0x5c + 4 * k, static_cast<float>(X87(w.f32(0x5c + 4 * k)) * factor));
			e.putf(0x1c4, e.f32(0x1c4) * factor);
		}
		if (e.u8(0x284) == 0)
		{
			const float t = 1.0f - e.f32(0xdb4), u = t * 24.0f;
			const auto byte = std::uint8_t(truncate_sse(u));
			if (e.u8(0x282) < byte)
				e.put8(0x282, byte);
		}
		if (assisted)
			calc_rebound_heading_float(e, difference);
		else
		{
			bool regular = e.u32(0x1f4) >= 100 && e.u8(0x284) == 0;
			if (regular && e.u32(0x5c) != 0)
			{
				const auto property = pc_stage_property(c.response.stages, e.u32(0x68), c.stage_cache);
				regular = pc_get_route_choice(c.route, signed32(property)) != 2;
			}
			if (regular)
				calc_rebound_heading(e, difference);
			else
				simple_heading(e, difference);
		}
		e.put32(0x28c, e.u32(0x1c4));
		e.put16(0x288, std::uint16_t(std::uint16_t(e.i16(0x286)) - std::uint16_t(e.i16(0x2e))));
		e.put8(0x283, 30);
		e.put8(0x284, 36);
		if (e.i8(0xd23) <= 0)
		{
			e.put8(0xd23, 60);
			pc_enqueue_sound(c.sounds, 75);
		}
	}
}

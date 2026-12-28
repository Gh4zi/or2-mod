#include "driving/pc_crash.hpp"
#include "driving/pc_crash_entry.hpp"
#include "driving/pc_x87.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>

namespace outrun::driving
{
	namespace
	{
		std::size_t crash_index(std::uint32_t s)
		{
			const auto u = std::uint8_t(s);
			std::int8_t i;
			std::memcpy(&i, &u, 1);
			if (i < 0)
				throw std::out_of_range("negative signed-byte crash-table index");
			return std::size_t(i);
		}

		void sound_preflight(const PcSoundQueue& q)
		{
			if ((q.control & 3u) != 2u || (q.control & 16u))
				return;
			q.state.check(0, 8);
			if (q.state.u32(0) == q.state.u32(4))
				return;
			q.entries.check(0, 128);
			if (q.state.u32(4) >= 32u)
				throw std::out_of_range("invalid sound write cursor");
		}

		void validate_channel(const PcCrashChannel& c)
		{
			if (c.count <= 0)
				throw std::out_of_range("crash sampler needs at least one key");
			c.keys.check(0, std::size_t(c.count) * 16);
		}

		std::uint32_t encoded_state(std::uint32_t flags)
		{
			return (flags >> 2) & 0xffffff1fu;
		}

		constexpr float crash_dt = 0x1.1028d2p-6f; // PC62812C bits3C881469, NOT 1/60
	}

	X87 calc_wall_impact_angle_x87(CourseVec3 motion, CourseVec3 wall, const PcMatrixStack& s,
	                               std::uint32_t crt_math_mode)
	{
		const float sq = x87_float(course_vec3_length_squared_x87(motion));
		CourseVec3 v;
		if (sq > 0.0f)
		{
			const X87 scale = X87(1.0f) / x87_sqrt(X87(sq));
			v = {static_cast<float>(scale * motion.x), static_cast<float>(scale * motion.y),
			     static_cast<float>(scale * motion.z)};
		}
		else
		{
			const auto m = s.current();
			v = {m.f32(0x20), m.f32(0x24), m.f32(0x28)};
		}
		const float dot = static_cast<float>((X87(v.z) * wall.z + X87(v.y) * wall.y) + X87(v.x) * wall.x);
		const float magnitude = std::fabs(dot);
		return X87(0x1.921fb6p+0f) - x87_crt_acos_582300(magnitude, crt_math_mode);
	}

	long double calc_wall_impact_angle(CourseVec3 motion, CourseVec3 wall, const PcMatrixStack& s,
	                                   std::uint32_t crt_math_mode)
	{
		return calc_wall_impact_angle_x87(motion, wall, s, crt_math_mode).v;
	}

	void pc_collision_material_sound(Bytes e, Bytes w, Bytes contacts, std::uint32_t state,
	                                 const PcMaterialSounds& tables, PcSoundQueue& q)
	{
		// PC reads count before the cooldown gate, but reads no contact on an early exit.
		const auto count = w.i32(0x68c);
		e.check(0xd23, 1);
		if (e.i8(0xd23) > 0)
			return;
		std::uint32_t flags = 0;
		if (count > 0)
		{
			contacts.check(0, std::size_t(count) * 16);
			for (std::int32_t i = 0; i < count; ++i)
				flags |= contacts.u32(std::size_t(i) * 16 + 8);
		}
		tables.priority_masks.check(0, 32);
		unsigned material = 0;
		for (unsigned i = 0; i < 8; ++i)
			if (flags & tables.priority_masks.u32(4 * i))
			{
				material = i;
				break;
			}
		const auto command = tables.commands[material].u32(std::size_t(state) * 4);
		if (command)
			sound_preflight(q);
		e.put8(0xd23, 60);
		if (command)
			pc_enqueue_sound(q, command);
	}

	std::uint16_t pc_course_end_position(const PcCourseEndView& c)
	{
		if (!c.header)
			return 0;
		const auto count = c.header->u32(0xc);
		if (count == 0)
			return 0;
		return std::uint16_t(c.positions.i16(std::size_t(count - 1) * 2));
	}

	void pc_crash_effect_dispatch(Bytes e, std::uint32_t state, const std::array<PcCourseEndView, 4>& courses,
	                              std::uint32_t mode, std::uint32_t variant)
	{
		if (e.i8(0xd23) > 0 || e.u32(0) != 8u)
			return;
		const auto type = e.u32(0x5c);
		if (type >= courses.size())
			throw std::out_of_range("effect course type");
		const auto end = pc_course_end_position(courses[type]);
		volatile float progress = static_cast<float>(e.i16(0x64)) / static_cast<float>(end);
		progress = progress * 100.0f;
		// 49A650 is RET in the pinned PC file. The original dispatcher issues
		// either one or two calls with identical arguments. No replacement effect.
		(void)progress;
		(void)state;
		(void)mode;
		(void)variant;
	}

	void pc_find_crash_segment(PcCrashCursor& c, float t)
	{
		if (c.channel.count < 0)
			throw std::out_of_range("negative crash-key count");
		if (c.channel.count == 0)
		{
			c.lower.reset();
			c.upper.reset();
			return;
		}
		if (!c.lower || !c.upper)
			throw std::invalid_argument("missing crash-key cursor");
		auto lo = *c.lower, hi = *c.upper;
		const auto n = std::size_t(c.channel.count);
		const auto capacity = c.channel.keys.size() / 16;
		if (lo >= capacity || hi > capacity || n > capacity - hi)
			throw std::out_of_range("crash cursor outside keys");
		c.channel.keys.check(lo * 16, 16);
		c.channel.keys.check(hi * 16, n * 16);
		auto remaining = n - 1;
		// Equivalent ordered scan to the PC four-way unrolled loop. Unordered
		// time comparisons do not take JAE and therefore advance through keys.
		while (remaining && !(c.channel.keys.f32(hi * 16) >= t))
		{
			lo = hi;
			++hi;
			--remaining;
		}
		if (!remaining && t > c.channel.keys.f32(hi * 16))
			lo = hi;
		c.lower = lo;
		c.upper = hi;
	}

	X87 pc_interpolate_crash_keys_x87(Bytes keys, std::size_t lo, std::size_t hi, float t)
	{
		if (lo >= keys.size() / 16 || hi >= keys.size() / 16)
			throw std::out_of_range("crash key index");
		const auto a = keys.sub(lo * 16, 16), b = keys.sub(hi * 16, 16);
		if (lo == hi)
			return a.f32(4);
		const float d = t - a.f32(0), span = b.f32(0) - a.f32(0), inv = 1.0f / span;
		const float d2 = d * d, inv2 = inv * inv, q = d2 * inv2;
		const float three = q * 3.0f, qd = q * d, d2inv = d2 * inv, outgoing = qd - d2inv;
		const float cubic = qd * inv, twice = cubic * 2.0f;
		X87 v = ((X87(outgoing) - d2inv) + d) * a.f32(12);
		v += ((X87(twice) - three) + 1.0f) * a.f32(4);
		v += (X87(three) - twice) * b.f32(4);
		v += X87(outgoing) * b.f32(8);
		return v;
	}

	long double pc_interpolate_crash_keys(Bytes keys, std::size_t lo, std::size_t hi, float t)
	{
		return pc_interpolate_crash_keys_x87(keys, lo, hi, t).v;
	}

	X87 pc_sample_crash_channel_x87(const PcCrashChannel& c, float t)
	{
		validate_channel(c);
		PcCrashCursor cursor{c, 0, 0};
		pc_find_crash_segment(cursor, t);
		return pc_interpolate_crash_keys_x87(c.keys, *cursor.lower, *cursor.upper, t);
	}

	long double pc_sample_crash_channel(const PcCrashChannel& c, float t)
	{
		return pc_sample_crash_channel_x87(c, t).v;
	}

	void pc_sample_crash_pose(const PcCrashPose& pose, float t, Bytes translation, Bytes rotation)
	{
		translation.check(0, 12);
		rotation.check(0, 12);
		for (const auto& c : pose)
			validate_channel(c);
		for (unsigned i = 0; i < 6; ++i)
		{
			auto out = i < 3 ? translation : rotation;
			out.putf((i % 3) * 4, x87_float(pc_sample_crash_channel_x87(pose[i], t)));
		}
	}

	float pc_crash_duration(const PcCrashTables& c, std::uint32_t s)
	{
		return c.primary.f32(crash_index(s) * 8 + 4);
	}

	float pc_crash_recovery_duration(const PcCrashTables& c, std::uint32_t s)
	{
		return c.recovery.f32(crash_index(s) * 12);
	}

	void pc_advance_crash_state(Bytes e, const PcCrashTables& c)
	{
		e.check(0, 0x104c);
		// Preflight the branch-dependent data before the first state write.
		const float old = e.f32(0x2c8);
		const float next = old - crash_dt;
		const PcCrashPose* pose = nullptr;
		float cooldown = 0;
		if (old > 0.0f)
		{
			if (!(0.0f < next))
				cooldown = pc_crash_recovery_duration(c, encoded_state(e.u32(0x2f0) & 0xfffffc7du));
			else
			{
				const auto i = crash_index(encoded_state(e.u32(0x2f0)));
				if (i >= c.poses.size())
					throw std::out_of_range("missing crash pose");
				pose = &c.poses[i];
				for (const auto& ch : *pose)
					validate_channel(ch);
			}
		}
		e.put32(4, e.u32(4) & 0x7fffffffu);
		if (old > 0.0f)
		{
			e.putf(0x2c8, next);
			if (e.f32(0x2d0) > 0.0f)
				e.put32(0x2f0, e.u32(0x2f0) & ~1u);
			e.put32(0x2f4, e.u32(0x2f4) + 1u);
			const float step = e.f32(0x2d4) * crash_dt;
			e.putf(0x2d0, e.f32(0x2d0) + step);
			if (!(0.0f < next))
			{
				e.put32(0x2f0, e.u32(0x2f0) & 0xfffffc7du);
				for (auto o :
				     {0x2c8, 0x2d8, 0x2dc, 0x2e0, 0x2e4, 0x2e8, 0x2ec, 0x1034, 0x1038, 0x103c, 0x1040, 0x1044, 0x1048})
					e.putf(o, 0.0f);
				e.putf(0x2f8, cooldown);
				e.put32(0xd90, 60);
			}
			e.put32(4, e.u32(4) | 0x80000000u);
		}
		else if (e.f32(0x2f8) > 0.0f)
			e.putf(0x2f8, e.f32(0x2f8) - crash_dt);
		if (e.f32(0x2c8) > 0.0f)
		{
			pc_sample_crash_pose(*pose, e.f32(0x2d0), e.sub(0x2d8, 12), e.sub(0x2e4, 12));
			const auto flip = (e.u32(0x2f0) >> 7) & 7u;
			if (flip == 1)
			{
				e.putf(0x2e8, 0.0f - e.f32(0x2e8));
				e.putf(0x2ec, 0.0f - e.f32(0x2ec));
			}
			else if (flip == 2)
			{
				e.putf(0x2e4, 0.0f - e.f32(0x2e4));
				e.putf(0x2e8, 0.0f - e.f32(0x2e8));
			}
		}
	}

	namespace
	{
		float ssub(float a, float b)
		{
			volatile float v = a - b;
			return v;
		}

		float smul(float a, float b)
		{
			volatile float v = a * b;
			return v;
		}

		float sadd(float a, float b)
		{
			volatile float v = a + b;
			return v;
		}

		float sdiv(float a, float b)
		{
			volatile float v = a / b;
			return v;
		}

		float ratio(float n, float d)
		{
			return std::clamp(sdiv(n, d), 0.1f, 1.0f);
		}

		void check_feedback(const PcImpactFeedback& c, std::uint32_t state)
		{
			c.thresholds.check(0, 12);
			const std::uint64_t o = std::uint64_t(state) * 4;
			if (o > std::numeric_limits<std::size_t>::max())
				throw std::out_of_range("feedback index");
			c.increments.check(static_cast<std::size_t>(o), 4);
		}

		std::uint32_t resolve_entry(Bytes e, std::uint32_t state, const PcCrashEntryContext& c)
		{
			if (state != 1 || e.u32(0x5c) != 0)
				return state;
			const auto stage = pc_stage_number(c.stages, e.u32(0x68));
			if (stage < 0)
				throw std::out_of_range("negative crash reroute stage");
			const auto row = c.reroute_ranges.sub(std::size_t(stage) * 64, 64);
			const int pos = e.i16(0x64);
			for (unsigned k = 0; k < 16; ++k)
			{
				const int lo = row.i16(4 * k);
				if (lo < 0)
					break;
				if (pos >= lo && pos <= row.i16(4 * k + 2))
					return 5;
			}
			return state;
		}

		int feedback_kind(std::uint32_t state)
		{
			// Original switch table 4A23E4. Filled from the verified reference executable.
			constexpr signed char kinds[19] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, -1, -1, 2, 1, 1};
			return state < 19 ? kinds[state] : -1;
		}

		std::int32_t trunc_x87(X87 v)
		{
			return x87_ftol32(v); // _ftol2; out of range/NaN -> 0x80000000
		}

		std::int32_t trunc_sse_i32(float v)
		{
			if (!(v >= -2147483648.0f && v < 2147483648.0f))
				return std::numeric_limits<std::int32_t>::min();
			return static_cast<std::int32_t>(v);
		}

		std::int32_t crash_wrecker_phase(float duration)
		{
			// PC 4A2358: MULSS by 628110 (bits 4270CCCD) followed by CVTTSS2SI.
			return trunc_sse_i32(smul(duration, 60.200000762939453125f));
		}

		struct EntryPlan
		{
			std::uint32_t state, flags;
			float duration;
			int feedback;
			bool wrecker;
			std::int32_t phase;
		};

		EntryPlan plan_entry(Bytes e, std::uint32_t state, std::uint32_t reverse, bool tow,
		                     const PcCrashEntryContext& c)
		{
			e.check(0, 0x10f0); // the car work (stride 10F0); the fields read end at +E68
			state = resolve_entry(e, state, c);
			const auto flags = ((((reverse & 7u) << 5) | (state & 31u)) << 2) | (e.u32(0x2f0) & 0xfffffc03u) | 3u;
			const auto duration = pc_crash_duration(c.tables, (flags >> 2) & 31u);
			const bool wrecker = tow && (e.u32(4) & 1u);
			if (wrecker && (!c.wrecker || !c.wrecker->services))
				throw PcMissingWrecker();
			const int feedback = (e.u32(4) & 0x20u) && c.feedback.enabled ? feedback_kind(state) : -1;
			if (feedback >= 0)
				check_feedback(c.feedback, static_cast<unsigned>(feedback));
			return {state, flags, duration, feedback, wrecker, crash_wrecker_phase(duration)};
		}

		void apply_entry_state(Bytes e, float rate, const EntryPlan& p)
		{
			e.put32(0x2f0, p.flags);
			e.putf(0x2cc, p.duration);
			e.put16(0xd8c, std::uint16_t(e.i16(0x1fe)));
			e.putf(0x2c8, p.duration);
			e.putf(0x2d0, 0);
			e.putf(0x2d4, rate);
			e.putf(0x2f8, 0);
			e.put32(0x2f4, 0);
		}

		void execute_entry(Bytes e, float rate, const PcCrashEntryContext& c, const EntryPlan& p)
		{
			apply_entry_state(e, rate, p);
			if (p.wrecker)
			{
				const auto& w = *c.wrecker;
				pc_pl_wrecker(e, w.work, w.body_params, w.wheel_block, p.phase, *w.services);
			}
			if (p.feedback >= 0)
				pc_add_impact_feedback(e, static_cast<unsigned>(p.feedback), 1.0f, c.feedback);
		}
	}

	void pc_calc_impact_bands(float value, std::uint32_t option2, std::uint32_t option3, Bytes thresholds,
	                          const PcImpactBands& o)
	{
		(void)option3;
		thresholds.check(0, 12);
		for (auto b : {o.count, o.low, o.middle, o.middle_ratio, o.high, o.high_ratio})
			b.check(0, 4);
		// Preserve original write/read order. Validation uses disjoint view fields.
		o.count.put32(0, 0);
		if (value >= thresholds.f32(0))
		{
			o.low.put32(0, 1);
			o.count.put32(0, o.count.u32(0) + 1);
		}
		else
			o.low.put32(0, 0);
		if (value >= thresholds.f32(4))
		{
			o.middle.put32(0, 1);
			o.middle_ratio.putf(0, ratio(ssub(value, thresholds.f32(4)), ssub(thresholds.f32(8), thresholds.f32(4))));
			o.count.put32(0, o.count.u32(0) + 1);
		}
		else
		{
			o.middle.put32(0, 0);
			o.middle_ratio.putf(0, 0);
		}
		if (value >= thresholds.f32(8))
		{
			o.high.put32(0, 1);
			o.count.put32(0, o.count.u32(0) + 1);
			o.middle_ratio.putf(0, 1);
			o.high_ratio.putf(0, ratio(ssub(value, thresholds.f32(8)), ssub(1.0f, thresholds.f32(8))));
		}
		else
		{
			o.high.put32(0, 0);
			o.high_ratio.putf(0, 0);
		}
		if (option2 == 0 && thresholds.f32(8) > value)
		{
			o.low.put32(0, 1);
			o.middle.put32(0, 1);
			if (0.5f > o.middle_ratio.f32(0))
				o.middle_ratio.putf(0, 0.5f);
		}
	}

	void pc_refresh_impact_feedback(Bytes e, const PcImpactFeedback& c)
	{
		e.check(0, 0xc37);
		c.thresholds.check(0, 12);
		std::uint8_t buf[24]{};
		Bytes b(buf, sizeof buf);
		const auto flags = e.u32(0xc);
		pc_calc_impact_bands(e.f32(0xbd0), e.u8(0xc36), (flags >> 25) & 1u, c.thresholds,
		                     {b.sub(8, 4), b.sub(4, 4), b.sub(16, 4), b.sub(0, 4), b.sub(12, 4), b.sub(20, 4)});
		const auto packed =
		    ((((((b.u32(4) & 1u) << 4) | (b.u32(8) & 3u)) << 2) | (b.u32(12) & 1u)) << 1) | (b.u32(16) & 1u);
		e.putf(0xbd4, b.f32(0));
		e.put32(0xc, (flags & 0xfffec9ffu) | (packed << 9));
		e.putf(0xbd8, b.f32(20));
	}

	void pc_add_impact_feedback(Bytes e, std::uint32_t state, float scale, const PcImpactFeedback& c)
	{
		if (!(e.u32(4) & 0x20u) || !c.enabled)
			return;
		e.check(0, 0xc37);
		check_feedback(c, state);
		float q = sadd(smul(c.increments.f32(std::size_t(state) * 4), scale), e.f32(0xbd0));
		if (q > 1.0f)
			q = 1.0f;
		else if (0.0f > q)
			q = 0.0f;
		e.putf(0xbd0, q);
		pc_refresh_impact_feedback(e, c);
	}

	void pc_enter_crash(Bytes e, std::uint32_t state, std::uint32_t reverse, bool tow, float rate,
	                    const PcCrashEntryContext& c)
	{
		if (c.capture_without_crashes)
			return;
		const auto p = plan_entry(e, state, reverse, tow, c);
		execute_entry(e, rate, c, p);
	}

	void pc_start_crash(Bytes e, std::uint32_t state, std::uint32_t reverse, bool tow, const PcCrashEntryContext& c)
	{
		pc_enter_crash(e, state, reverse, tow, 1.0f, c);
	}

	bool pc_cw_crush_status(Bytes e, Bytes w, float angle, Bytes contacts, const PcCrashEntryContext& c,
	                        const WallResponseContext& wall, const PcCrushSelection& tuning,
	                        const PcMaterialSounds& materials, PcSoundQueue& queue,
	                        const std::array<PcCourseEndView, 4>& ends, std::uint32_t mode, std::uint32_t variant)
	{
		if (c.capture_without_crashes)
			return false;
		e.check(0, 0x10f0);
		w.check(0, 0x800); // the car work (stride 10F0); the fields read end at +E68
		if (e.f32(0x2c8) > 0 || e.f32(0x2f8) > 0 || e.u32(0xdf8))
			return false;
		const bool trapped = check_crush_entrapment_length(e, std::uint16_t(e.i16(0x64)), wall);
		const X87 d = e.f32(0xdb4);
		std::uint32_t low, high;
		if (trapped)
		{
			low = 180u - std::uint32_t(trunc_x87(d * tuning.trapped_low));
			high = 350u - std::uint32_t(trunc_x87(d * tuning.trapped_high));
		}
		else
		{
			const auto n = std::uint32_t(trunc_x87(X87(e.f32(0xe64)) * tuning.ordinary_speed));
			low = n - std::uint32_t(trunc_x87(d * tuning.ordinary_low)) - 70u;
			high = n - std::uint32_t(trunc_x87(d * tuning.ordinary_high)) - 20u;
		}
		const auto speed = e.u32(0x1f4);
		if (speed <= low)
		{
			set_collision_timer(e, 2, wall.level);
			return false;
		}
		const auto state = speed > high ? 1u : angle >= tuning.angle_threshold ? 5u : 2u;
		const auto reverse = (w.u32(0x670) & 0xa0000000u) ? 1u : 0u;
		const auto plan = plan_entry(e, state, reverse, true, c); // reject missing wrecker transactionally
		// Preflight the remaining services on private scratch states. No side effects
		// escape on invalid native views; the real calls below preserve original order.
		std::uint8_t scratch_event[0x1100], scratch_queue[128], scratch_indices[8];
		// The car work is 0x10F0 bytes (PcVehicleObjectBytes): copy the view, never past it.
		const std::size_t event_bytes = std::min<std::size_t>(e.size(), sizeof scratch_event);
		std::memcpy(scratch_event, e.data(), event_bytes);
		queue.entries.check(0, 128);
		queue.state.check(0, 8);
		for (unsigned k = 0; k < 128; ++k)
			scratch_queue[k] = queue.entries.u8(k);
		for (unsigned k = 0; k < 8; ++k)
			scratch_indices[k] = queue.state.u8(k);
		Bytes se(scratch_event, event_bytes);
		PcSoundQueue sq{{scratch_queue, 128}, {scratch_indices, 8}, queue.control};
		const auto command = tuning.commands.u32(state * 4);
		pc_crash_effect_dispatch(se, state, ends, mode, variant);
		pc_enqueue_sound(sq, command);
		pc_collision_material_sound(se, w, contacts, state, materials, sq);
		set_collision_timer(e, 2, wall.level);
		execute_entry(e, 1.0f, c, plan);
		pc_crash_effect_dispatch(e, state, ends, mode, variant);
		pc_enqueue_sound(queue, command);
		pc_collision_material_sound(e, w, contacts, state, materials, queue);
		return true;
	}
}

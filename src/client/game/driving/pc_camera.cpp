#include "driving/pc_camera.hpp"
#include "driving/pc_course_spline.hpp"
#include "driving/pc_d3dx.hpp"
#include "driving/pc_race_camera.hpp"
#include "driving/pc_x87.hpp"
#include "enhancements/camera_views.hpp"
#include "enhancements/camera_znear.hpp"
#include <array>
#include <cmath>
#include <cstring>
#include <limits>
#include <stdexcept>

namespace outrun::driving
{
	namespace
	{
		using X = X87;

		X x87_atan(X v)
		{
			return x87_atan2(v, X(1.0f));
		} // fld1; fpatan

		CourseProbe get3(Bytes b, std::size_t o)
		{
			return {b.f32(o), b.f32(o + 4), b.f32(o + 8)};
		}

		void put3(Bytes b, std::size_t o, const CourseProbe& v)
		{
			b.putf(o, v.x);
			b.putf(o + 4, v.y);
			b.putf(o + 8, v.z);
		}

		void copy_words(Bytes to, std::size_t t, Bytes from, std::size_t f, unsigned n)
		{
			for (unsigned k = 0; k < n; ++k)
				to.put32(t + k * 4, from.u32(f + k * 4));
		}

		void copy_words(Bytes b, std::size_t to, std::size_t from, unsigned n)
		{
			copy_words(b, to, b, from, n);
		}

		float wrap(float v)
		{ // SSE comiss loops; NaN leaves the value unchanged
			constexpr float pi = 3.14159274101257324f, two_pi = 6.28318548202514648f, minus_pi = -3.14159274101257324f;
			if (v > pi)
			{
				do
					v -= two_pi;
				while (v > pi);
			}
			if (minus_pi > v)
			{
				do
					v += two_pi;
				while (minus_pi > v);
			}
			return v;
		}
	}

	float camera_blend_4493e0(const PcCameraBlend& b)
	{
		if (b.interpolation_override_82e7d8 != 0)
			return 1.f;
		const std::int32_t mode = (b.owner_flags_79fb4e & 3u) == 2u ? b.owner_mode_799ca0_1c : 0; // 4B5FD0
		return mode == 3 ? 1.f : b.frame_blend_634b34;
	}

	std::array<float, 4> pc_d3dx_plane_from_points(const CourseProbe& p1, const CourseProbe& p2, const CourseProbe& p3)
	{
		const X a0 = X(p1.x) - p2.x, a1 = X(p1.y) - p2.y, a2 = X(p1.z) - p2.z;
		const float b0 = float(X(p1.x) - p3.x), b1 = float(X(p1.y) - p3.y);
		const X b2 = X(p1.z) - p3.z;
		CourseProbe n{float(b2 * a1 - X(b1) * a2), float(a2 * b0 - b2 * a0), float(X(b1) * a0 - X(b0) * a1)};
		n = pc_normalize_vector_40ef00(n);
		const float d = float(-((X(n.y) * p1.y + X(n.z) * p1.z) + X(n.x) * p1.x));
		return {n.x, n.y, n.z, d};
	}

	float camera_angle_lerp_449580(float from, float to, float t)
	{
		const float a = wrap(from), b = wrap(to);
		const float d = wrap(b - a);
		return float(X(d) * t + a);
	}

	void camera_fov_483c10(Bytes c, const PcCameraScreen& s)
	{
		const X authored = x87_tan(X(c.f32(0xac)) * 0.5f);
		const X p = authored * (X(s.width_740c8c) / s.height_740c90) * 0.75f;
		const X q = (X(s.height_740c90) / s.width_740c8c) * p;
		const X a4 = x87_atan(p), a0 = x87_atan(q);
		c.putf(0xa4, float(a4 + a4));
		c.putf(0xa0, float(a0 + a0));
	}

	void camera_perspective_404310(PcMatrixStack& s, float fov, float aspect, float zn, float zf, float shift_x,
	                               float shift_y, PcCameraDevice& d)
	{
		const X t = x87_tan(X(float(X(fov) * 0.5f))) * zn; // fstp to the float argument, then FPTAN
		const X u = X(aspect) * t;
		const float neg_u = float(-u);
		const X tsy = t * shift_y;
		const float ushift = float(u * shift_x);
		const float top = float(t + tsy), bottom = float(-t + tsy);
		const float right = float(u + ushift), left = float(X(neg_u) + ushift);
		d.frustum_95bf40 = {left, right, bottom, top, zn, zf};
		pc_d3dx_perspective_off_center_rh(s.current(), left, right, bottom, top, zn, zf);
		const CourseProbe o{0.f, 0.f, 0.f};
		const CourseProbe v1{-left, -top, zn}, v2{-right, -top, zn}, v3{-right, -bottom, zn}, v4{-left, -bottom, zn};
		d.planes_95bf58[0] = pc_d3dx_plane_from_points(o, v1, v4);
		d.planes_95bf58[1] = pc_d3dx_plane_from_points(o, v3, v2);
		d.planes_95bf58[2] = pc_d3dx_plane_from_points(o, v4, v3);
		d.planes_95bf58[3] = pc_d3dx_plane_from_points(o, v2, v1);
	}

	void camera_device_store(PcMatrixStack& s, PcCameraDevice& d, std::uint32_t slot)
	{
		PcCameraDevice::Store e{slot, {}};
		const auto m = s.current();
		for (unsigned k = 0; k < 64; ++k)
			e.matrix[k] = m.u8(k);
		if (slot < d.slots_95d860.size())
			d.slots_95d860[slot] = e.matrix;
		d.stores.push_back(e);
		d.transforms.push_back(slot);
	}

	void camera_view_482f20(Bytes c, PcMatrixStack& s, PcCameraDevice& d, float f)
	{
		c.check(0, 0x3b4);
		const auto eye = get3(c, 0xf8), prev_eye = get3(c, 0x390);
		bool reset = course_vec3_distance({eye.x, eye.y, eye.z}, {prev_eye.x, prev_eye.y, prev_eye.z}) > 10.0L;
		if (!reset)
		{
			const auto t = get3(c, 0x104), pt = get3(c, 0x39c);
			reset = course_vec3_distance({t.x, t.y, t.z}, {pt.x, pt.y, pt.z}) > 10.0L;
		}
		if (reset)
		{
			copy_words(c, 0x384, 0x128, 3);
			copy_words(c, 0x3a8, 0xd4, 3);
			copy_words(c, 0x390, 0xf8, 3);
			copy_words(c, 0x39c, 0x104, 3);
		}
		const CourseProbe l{camera_angle_lerp_449580(c.f32(0x384), c.f32(0x128), f),
		                    camera_angle_lerp_449580(c.f32(0x388), c.f32(0x12c), f),
		                    camera_angle_lerp_449580(c.f32(0x38c), c.f32(0x130), f)};
		const float g = 1.f - f;
		const auto a = get3(c, 0xf8), b = get3(c, 0x390);
		const CourseProbe p{float(X(b.x) * g + X(a.x) * f), float(X(float(X(b.y) * g)) + X(a.y) * f),
		                    float(X(float(X(b.z) * g)) + float(X(a.z) * f))};
		pc_matrix_push_unit(s);
		pc_matrix_rotate_z(s, 0.f - l.z);
		pc_matrix_rotate_x(s, 0.f - l.x);
		pc_matrix_rotate_y(s, 0.f - l.y);
		pc_matrix_translate_vector(s, {-p.x, -p.y, -p.z}); // 40A310
		copy_words(c, 0x180, 0x140, 16);
		pc_matrix_get(s, c.sub(0x140, 64));
		camera_device_store(s, d, 0);
		pc_matrix_pop(s);
		copy_words(c, 0x384, 0x128, 3);
		copy_words(c, 0x390, 0xf8, 3);
		copy_words(c, 0x39c, 0x104, 3);
	}

	void camera_project_484bd0(Bytes c, PcMatrixStack& s, PcCameraDevice& d, const PcCameraScreen& screen,
	                           const PcCameraBlend& blend)
	{
		c.check(0, 0x3b4);
		pc_matrix_push(s);
		camera_fov_483c10(c, screen);
		// Port: z_precision_fix (enhancements/camera_znear.hpp) may raise the near plane (+BC kept).
		const float znear = enhancements::camera_znear(c.f32(0xbc), c.i8(0x34a), c.f32(0x364));
		camera_perspective_404310(s, c.f32(0xa0), c.f32(0xb8), znear, c.f32(0xc0), c.f32(0xc4), c.f32(0xc8), d);
		camera_device_store(s, d, 1);
		pc_matrix_pop(s);
		camera_view_482f20(c, s, d, camera_blend_4493e0(blend));
		pc_matrix_push_load(s, c.sub(0x140, 64));
		pc_d3dx_matrix_inverse(s.current(), nullptr, s.current()); // 40A240
		pc_matrix_get(s, c.sub(0x1c0, 64));
		pc_matrix_pop(s);
		c.putf(0xb4, float(X(240.f) / x87_tan(X(c.f32(0xa0)) * 0.5f)));
		c.putf(0xb0, float(X(320.f) / x87_tan(X(c.f32(0xa4)) * 0.5f)));
	}

	void camera_init_484ee0(Bytes c, PcMatrixStack& s, PcCameraDevice& d, const PcCameraScreen& screen,
	                        const PcCameraBlend& blend, std::int32_t steering, PcCameraTables& t)
	{
		c.check(0, 0x3b4);
		t.rom_5b4a30.check(0, 0x64c);
		t.rom_5ba4e0.check(0, 0x438);
		t.rom_5b5080.check(0, 0x5460);
		t.live_818fe8.check(0, 0x64c);
		t.live_818bb0.check(0, 0x438);
		t.live_813750.check(0, 0x5460);
		c.put32(0x80, 0x3f8fced9u); // 5BA96C 1.1235
		c.putf(0x84, 0.5f);
		c.putf(0x88, 3200.f);
		for (unsigned o : {0x0u, 0x4u, 0x8u, 0x18u, 0x1cu, 0x20u})
			c.putf(o, 0.f);
		c.putf(0x8c, 0.f);
		c.putf(0x90, 0.f);
		c.put32(0x94, 0);
		for (unsigned k = 0; k < 16; ++k)
			c.putf(0x40 + k * 4, (k % 5u) == 0u ? 1.f : 0.f); // 40A060 identity
		c.putf(0xb8, screen.aspect());
		c.putf(0xbc, 0.1f);
		c.putf(0xc0, 5000.f);
		c.put8(0x34b, 0x1e);
		c.put8(0x34a, 0x1e);
		auto row = [&] { return t.rom_5b4a30.sub(std::size_t(std::int32_t(c.i8(0x34a)) * 0x34), 0x34); };
		if (!(blend.interpolation_override_82e7d8 != 0 && steering != 0))
		{
			c.put32(0xa8, 0x3f5f66f3u);
			c.put32(0xa4, 0x3f5f66f3u);
			c.put32(0xac, 0x3f5f66f3u); // 5BA964
			camera_fov_483c10(c, screen);
			const auto r = row();
			for (unsigned k = 0; k < 3; ++k)
			{
				c.put32(0x110 + k * 4, r.u32(k * 4));
				c.put32(0xe0 + k * 4, r.u32(k * 4));
				c.put32(0x11c + k * 4, r.u32(0xc + k * 4));
				c.put32(0xec + k * 4, r.u32(0xc + k * 4));
			}
		}
		copy_words(c, 0x390, 0xf8, 3);
		copy_words(c, 0x3a8, 0xd4, 3);
		copy_words(c, 0x39c, 0x104, 3);
		const auto r = row();
		c.putf(0x384, 0.f);
		c.putf(0x388, 0.f);
		c.putf(0x38c, 0.f);
		c.put32(0xcc, r.u32(0x18));
		c.put32(0xd0, r.u32(0x1c));
		c.put32(0xc4, r.u32(0x18));
		c.put32(0xc8, r.u32(0x1c));
		c.put32(0x35c, r.u32(0x28));
		c.put32(0x358, r.u32(0x28));
		for (unsigned o : {0x33cu, 0x368u, 0x33eu, 0x340u, 0x342u, 0x344u, 0x346u, 0x348u})
			c.put16(o, 0);
		c.put32(0x34c, r.u32(0x30));
		pc_matrix_push_unit(s);
		for (unsigned o : {0x140u, 0x180u, 0x1c0u, 0x200u, 0x240u, 0x280u, 0x2c0u})
			pc_matrix_get(s, c.sub(o, 64));
		pc_matrix_pop(s);
		for (unsigned k = 0; k < 0x64c; ++k)
			t.live_818fe8.put8(k, t.rom_5b4a30.u8(k));
		for (unsigned k = 0; k < 0x438; ++k)
			t.live_818bb0.put8(k, t.rom_5ba4e0.u8(k));
		for (unsigned k = 0; k < 0x5460; ++k)
			t.live_813750.put8(k, t.rom_5b5080.u8(k));
		for (unsigned k = 0; k < 15; ++k)
			c.put32(0x300 + k * 4, 0);
		c.putf(0x374, 0.f);
		c.putf(0x370, 0.f);
		c.putf(0x36c, 0.f);
		c.put32(0x354, 0);
		c.put32(0x378, 0);
		c.put32(0x37c, 0);
		c.putf(0x380, 1.f);
		camera_project_484bd0(c, s, d, screen, blend);
	}

	void camera_car_flags_4a2ba0(Bytes car, Bytes c, std::uint8_t display, std::int32_t mode)
	{
		car.check(0, 0xea2);
		c.check(0, 0x3b4);
		std::int8_t dl = 2;
		std::int16_t di = 0;
		bool counted = false; // counted: 4A2BE6 path
		auto flags = [&] { return car.u32(4); };
		auto set = [&](std::uint32_t v) { car.put32(4, v); };
		if ((display & 3u) == 2u)
		{
			const std::uint32_t m = std::uint32_t(mode) - 15u;
			if (m <= 12u)
			{
				static constexpr std::uint8_t kind[13]{0, 0, 0, 0, 2, 0, 0, 0, 2, 2, 2, 2, 1};
				if (kind[m] == 0)
				{
					dl = c.i8(0x34a);
					counted = true;
				}
				else if (kind[m] == 1)
				{
					const auto a = c.i8(0x34a);
					if (a >= 2)
					{
						dl = a;
						counted = true;
					}
				}
			}
		}
		bool to_c87 = false;
		if (counted)
		{
			di = c.i16(0x33c);
			if (di > 0)
			{
				auto v = (flags() & ~0x8000u) | 0x4000u;
				set(v);
				if (v & 0x10u)
				{
					if (dl == 0 && c.i16(0x368) != 0)
						to_c87 = true;
					else
						set((v & ~0x4000u) | 0x8000u);
				}
				goto after;
			}
		}
		switch (dl)
		{
		case 0:
			if (car.i16(0xea0) > 0)
				set((flags() & ~0x4000u) | 0x8000u);
			else
				set(flags() & ~0xc000u);
			break;
		case 1:
			set((flags() & ~0x4000u) | 0x8000u);
			break;
		default:
			set((flags() & ~0x8000u) | 0x4000u);
			break;
		}
	after:
		if (!to_c87 && dl != 0)
		{
			car.put16(0xea0, 0);
			car.putf(0xe9c, 1.f);
			return;
		}
		if (car.i16(0xea0) < di)
		{
			const std::int32_t yaw = car.i16(0x162);
			car.put16(0xea0, std::uint16_t(di));
			const float angle = float(X(yaw) * 9.58738019107841e-05f); // 4493A0 * 628254
			car.putf(0xe9c, float(x87_cos(angle)));
		}
		if ((flags() & 0xc000u) == 0x8000u)
		{
			const std::int16_t count = car.i16(0xea0);
			const float step = car.f32(0xe9c) / float(count);
			car.putf(0xe9c, car.f32(0xe9c) - step);
			car.put16(0xea0, std::uint16_t(count - 1));
			return;
		}
		car.putf(0xe9c, 1.f);
		if (car.i16(0xea0) > 10)
			car.put16(0xea0, 10);
	}

	void camera_car_test_482e80(Bytes c, const PcCameraControl& k)
	{
		auto car = k.car_799d18;
		car.check(0, 0xea2);
		car.put32(4, car.u32(4) & ~0x10u);
		c.put32(0x354, 0);
		const auto box = k.box_5ba4e0.sub(0xc + std::size_t(std::int32_t(car.i8(0x11)) * 0x24), 0x18);
		const float x = c.f32(0xe0), y = c.f32(0xe4), z = c.f32(0xe8) - 1.f;
		const bool outside = x > box.f32(0) || y > box.f32(4) || z > box.f32(8) || box.f32(0xc) > c.f32(0xe0) ||
		                     box.f32(0x10) > c.f32(0xe4) || box.f32(0x14) > z;
		if (!outside)
		{
			car.put32(4, car.u32(4) | 0x10u);
			c.put32(0x354, 1);
		}
		camera_car_flags_4a2ba0(car, c, k.display_79fcc9, k.game_mode_78026c);
	}

	// 486080 jump table: modes 13/14/16/17/18 share the race case 48618D.
	bool race_camera_mode_48618d(std::int32_t mode)
	{
		return mode == 13 || mode == 14 || mode == 16 || mode == 17 || mode == 18;
	}

	bool camera_control_485fe0(Bytes c, PcMatrixStack& s, PcCameraDevice& d, const PcCameraScreen& screen,
	                           const PcCameraBlend& blend, const PcCameraControl& k)
	{
		c.check(0, 0x3b4);
		const auto mode = k.game_mode_78026c;
		const bool paused = k.pause_780248 != 0 && c.u32(0x94) == 0;
		const bool debug = c.u32(0x94) != 0 || c.u32(0x98) != 0 || c.u32(0x9c) != 0;
		const bool race = race_camera_mode_48618d(mode);
		const bool goal = mode == 19 || mode == 27 || mode == 34 || mode == 35;
		const bool timeover = mode >= 20 && mode <= 22;
		const bool frontend = mode == 32 || mode == 36;

		// Reject missing inputs before touching the previous frame.
		if (!paused)
		{
			if (debug || (!k.race && (race || goal || timeover || mode == 3)))
				return false;
			if (frontend && (k.preset_819634 < 0 || k.preset_819634 > 1))
				throw std::out_of_range("camera preset 819634 outside the two authored entries");
		}
		copy_words(c, 0x3a8, 0xd4, 3);
		// The custom view editor keeps the race camera live during pause.
		if (paused && (debug || !race || !k.race || !enhancements::view_editing()))
		{
			camera_project_484bd0(c, s, d, screen, blend);
			return true;
		}
		camera_car_test_482e80(c, k);
		if (race)
			race_camera_mode16(c, s, d, screen, blend, *k.race);
		else if (goal)
			race_camera_goal_4853d0(c, s, d, screen, blend, *k.race);
		else if (timeover)
			race_camera_timeover_485830(c, s, d, screen, blend, *k.race);
		else if (mode == 24)
			race_camera_ending_485470(c, s, d, screen, blend);
		else if (mode == 3)
		{
			const auto round = k.race->demo_round_83daf4;
			if ((round == 3 || round == 4) && blend.interpolation_override_82e7d8 != 0)
				race_camera_ending_485470(c, s, d, screen, blend);
			else
				race_camera_demo_485b40(c, s, d, screen, blend, *k.race);
		}
		else if (frontend || mode == 10)
		{
			// Preserve the authored bit patterns for both frontend views and attract mode.
			static constexpr std::uint32_t eyes[][3]{{0xbfc66666u, 0x40b80000u, 0x40300000u},
			                                         {0xc0400000u, 0x40e4cccdu, 0x40e00000u},
			                                         {0u, 0x4094cccdu, 0u}};
			const auto& eye = eyes[frontend ? k.preset_819634 : 2];
			for (unsigned i = 0; i < 3; ++i)
				c.put32(0xf8 + i * 4, eye[i]);
			c.put32(0x128, 0xbe449809u);
			c.put32(0x12c, 0);
			c.put32(0x130, 0);
			for (unsigned offset : {0xa0u, 0xa4u, 0xacu})
				c.put32(offset, 0x3f1c61aau);
			camera_project_484bd0(c, s, d, screen, blend);
		}
		return true;
	}

	namespace
	{
		constexpr float AngleUnit = 9.58738019107841e-05f; // 628254

		float word_angle(std::int32_t w)
		{
			return float(X(w) * AngleUnit);
		} // 4493A0 * 628254

		// 582194 (_ftol2): truncation toward zero of ST0; the x87 indefinite value
		// for NaN/overflow.
		std::int64_t ftol2(X v)
		{
			if (!(v.v >= -9223372036854775808.0L && v.v < 9223372036854775808.0L))
				return std::numeric_limits<std::int64_t>::min();
			return std::int64_t(v.v);
		}

		// 4494D0: angle blend (1-t)*a' + b*t with a' unwrapped towards b, wrapped to [-pi,pi].
		float angle_blend_4494d0(float a, float b, float t)
		{
			constexpr float pi = 3.14159274101257324f, two_pi = 6.28318548202514648f, minus_pi = -3.14159274101257324f;
			float x1 = a;
			const float d = a - b;
			if (d > pi)
				x1 = x1 - two_pi;
			else if (minus_pi > d)
				x1 = x1 + two_pi;
			float r = (1.f - t) * x1;
			r = r + b * t;
			if (r > pi)
			{
				do
					r -= two_pi;
				while (r > pi);
			}
			if (minus_pi > r)
			{
				do
					r += two_pi;
				while (minus_pi > r);
			}
			return r;
		}

		// 5E08EC: view-change time table (4F6580, i8 index * 8).
		constexpr std::uint32_t ViewTimes5e08ec[32]{
		    0x3f800000u, 0x40200000u, 0x40000000u, 0x3f800000u, 0x3fc00000u, 0x40000000u, 0x40200000u, 0x3fc00000u,
		    0x40000000u, 0x40000000u, 0x40200000u, 0x40400000u, 0x3fc00000u, 0x40000000u, 0x00000000u, 0x40200000u,
		    0x40400000u, 0x40400000u, 0x40400000u, 0x40400000u, 0x3b973320u, 0x3dcccccdu, 0x0000007fu, 0x3b973320u,
		    0x00000000u, 0x00000002u, 0x3b973320u, 0x3dcccccdu, 0x00000003u, 0x3e3cffe8u, 0x00000000u, 0x00000001u};

		float view_time_4f6580(std::uint8_t b)
		{
			const std::int8_t i = std::int8_t(b);
			if (i < 0 || i >= 32)
				throw std::out_of_range("4F6580 index outside the 5E08EC table");
			float f;
			std::uint32_t w = ViewTimes5e08ec[i];
			std::memcpy(&f, &w, 4);
			return f;
		}

		void rotate_word_y(PcMatrixStack& s, Bytes car, std::size_t o)
		{
			pc_matrix_rotate_y(s, word_angle(car.i16(o)));
		}

		void rotate_word_x(PcMatrixStack& s, Bytes car, std::size_t o)
		{
			pc_matrix_rotate_x(s, word_angle(car.i16(o)));
		}

		void rotate_word_z(PcMatrixStack& s, Bytes car, std::size_t o)
		{
			pc_matrix_rotate_z(s, word_angle(car.i16(o)));
		}

		// 580F40: CRT rand().
		std::int32_t crt_rand(const PcRaceCameraInputs& in)
		{
			if (!in.crt_random_580f40)
				throw std::logic_error("camera: rand() without the CRT state");
			auto& r = *in.crt_random_580f40;
			r = r * 214013u + 2531011u;
			return std::int32_t((r >> 16) & 0x7fffu);
		}

		// rand() % n - n / 2 (signed, as IDIV and SAR do).
		std::int32_t centred_rand(const PcRaceCameraInputs& in, std::int32_t n)
		{
			if (n == 0)
				throw std::domain_error("camera shake: division by a zero frame count");
			return crt_rand(in) % n - n / 2;
		}
	}

	float race_camera_yaw_483110(Bytes cam, Bytes car)
	{
		std::uint16_t di = std::uint16_t(car.i16(0x1fe));
		const std::int8_t view = cam.i8(0x34a);
		if (view == 0 || view == 1)
		{
			const float a = word_angle(car.i16(0x162));
			const float s = float(x87_sin(a));
			const X f = x87_abs(X(s));
			const std::int32_t d = std::int16_t(std::uint16_t(car.i16(0x2e)) - di);
			const X k = view == 0 ? X(-0.600000024f) : X(-0.800000012f); // 62811C / 5BA954
			di = std::uint16_t(di - std::uint16_t(std::uint32_t(ftol2((f * X(d)) * k))));
		}
		const std::int16_t n = cam.i16(0x346);
		if (n > 0)
		{
			const float r = float(1.0L - X(std::int32_t(n)) / X(std::int32_t(cam.i16(0x348))));
			return angle_blend_4494d0(word_angle(car.i16(0xd8c)), word_angle(car.i16(0x2e)), r);
		}
		const float speed = car.f32(0x1c4);
		if (speed > 0.00922849774f)
			return word_angle(std::int16_t(di)); // 5BA950
		if (speed > 0.00461424887f)
		{ // 5B43A4
			float r = 1.f - (speed - 0.00461424887f) * 216.720001f;
			if (0.f > r)
				r = 0.f;
			else if (r > 1.f)
				r = 1.f;
			return angle_blend_4494d0(word_angle(std::int16_t(di)), word_angle(car.i16(0x2e)), r);
		}
		return word_angle(car.i16(0x2e));
	}

	void race_camera_car_matrices_484810(Bytes cam, Bytes car, PcMatrixStack& s, Bytes table)
	{
		const std::int32_t view = cam.i8(0x34a);
		const Bytes t = table.sub(std::size_t(std::int64_t(view) * 0x34 + 0), 0x34); // 484818
		pc_matrix_push(s);
		pc_matrix_identity(s);
		rotate_word_y(s, car, 0x2e);
		rotate_word_x(s, car, 0x2c);
		CourseProbe v{0.f, 0.f, t.f32(0x2c)};
		v = pc_matrix_point(s, v);
		pc_matrix_identity(s);
		pc_matrix_translate_vector(s, get3(car, 0x14));
		rotate_word_y(s, car, 0x2e);
		rotate_word_x(s, car, 0x2c);
		if (view <= 0x15)
			rotate_word_z(s, car, 0x30);
		pc_matrix_get(s, cam.sub(0x280, 64));
		pc_matrix_identity(s);
		pc_matrix_translate_vector(s, v);
		pc_matrix_translate_vector(s, get3(car, 0x14));
		pc_matrix_rotate_y(s, race_camera_yaw_483110(cam, car));
		rotate_word_x(s, car, 0x2c);
		if (view <= 0x15)
			rotate_word_z(s, car, 0x30);
		if (car.f32(0x2c8) > 0.f)
		{
			pc_matrix_translate_vector(s, get3(car, 0x2d8));
			pc_matrix_rotate_z(s, car.f32(0x2ec));
			pc_matrix_rotate_y(s, car.f32(0x2e8));
			pc_matrix_rotate_x(s, car.f32(0x2e4));
		}
		pc_matrix_get(s, cam.sub(0x200, 64));
		pc_matrix_identity(s);
		pc_matrix_translate_vector(s, v);
		pc_matrix_translate_vector(s, get3(car, 0x14));
		pc_matrix_rotate_y(s, race_camera_yaw_483110(cam, car));
		rotate_word_x(s, car, 0x2c);
		rotate_word_z(s, car, 0x200);
		pc_matrix_get(s, cam.sub(0x240, 64));
		pc_matrix_pop(s);
	}

	void race_camera_angles_484df0(Bytes c)
	{
		const float ex = c.f32(0xf8), ey = c.f32(0xfc), ez = c.f32(0x100), tx = c.f32(0x104), ty = c.f32(0x108),
		            tz = c.f32(0x10c);
		// 40F140(target xz, eye xz): x87 distance with y = 0.
		const X dx = X(tx) - ex, dy = X(0.f) - 0.f, dz = X(tz) - ez;
		const float d = float(x87_sqrt((dz * dz + dx * dx) + dy * dy));
		c.putf(0x128, float(x87_atan2(X(ty - ey), X(d))));
		c.putf(0x12c, float(x87_atan2(X(ex - tx), X(ez - tz))));
	}

	void race_camera_save_4833e0(Bytes c, std::uint16_t cx)
	{
		c.put8(0x34b, c.u8(0x34a));
		copy_words(c, 0x110, c, 0xe0, 3);
		const std::int16_t before = c.i16(0x33c);
		copy_words(c, 0x11c, c, 0xec, 3);
		c.put32(0x134, c.u32(0x130));
		c.put32(0x350, c.u32(0x34c));
		c.put32(0xa8, enhancements::camera_views_saved_fov(c.u32(0xa4),
		                                                   c.u32(0xac))); // Port: smooth_view_blend (the base FOV)
		c.put32(0xcc, c.u32(0xc4));
		c.put32(0xd0, c.u32(0xc8));
		c.put32(0x35c, c.u32(0x358));
		c.put16(0x33c, cx);
		if (before > 0)
			c.put16(0x368, std::uint16_t(c.i16(0x368) + 1));
		else
			c.put16(0x368, 0);
	}

	void race_camera_view_timers_4832f0(Bytes c, Bytes car, std::uint32_t network, std::int32_t variant)
	{
		bool forced = false;
		if (network != 0u && car.i32(0xd18) > 0)
			forced = true;
		else if ((car.u8(0x2f0) & 1u) == 0u)
			return;
		if (car.i16(0xd68) > 2)
		{
			const std::uint8_t kind = std::uint8_t((car.u32(0x2f0) >> 2) & 0xffffff1fu);
			const std::int64_t n = ftol2(X(view_time_4f6580(kind)) * X(-60.2000008f)); // 5BA958
			const std::uint16_t w = std::uint16_t(1u - std::uint32_t(n));
			c.put16(0x346, w);
			c.put16(0x348, w);
		}
		std::uint8_t kind;
		if (forced)
			kind = 0;
		else
		{
			const std::uint32_t k = (car.u32(0x2f0) >> 2) & 0x1fu;
			if (k != 1u && k != 2u && k != 5u)
				return;
			kind = std::uint8_t(k);
		}
		c.put8(0x360, kind);
		const std::int64_t n = ftol2(X(view_time_4f6580(c.u8(0x360))) * X(-60.2000008f));
		const std::uint16_t w = std::uint16_t(1u - std::uint32_t(n));
		c.put16(0x340, w);
		c.put16(0x342, w);
		c.put16(0x344, variant != 0 ? 0x5au : 0u);
	}

	void race_camera_view_switch_484a40(Bytes c, std::uint32_t mask, std::uint8_t byte_780270)
	{
		const std::int16_t t340 = c.i16(0x340);
		if (t340 != 0 && c.u8(0x360) != 0xeu)
		{
			if (t340 == c.i16(0x342))
			{
				const std::uint8_t bl = c.u8(0x34b);
				race_camera_save_4833e0(c, 0x1e);
				if (c.u8(0x34a) == 0x1du)
					c.put8(0x34b, bl);
				c.put16(0x340, std::uint16_t(c.i16(0x340) - 1));
				c.put8(0x34a, c.u8(0x360) == 1u ? 0x1cu : 0x1bu);
			}
			else if (t340 == 1)
			{
				const std::uint8_t bl = c.u8(0x34b);
				race_camera_save_4833e0(c, 0x1e);
				// 49A650(0x16A,1) / 49A650(0x16B,1): bare RET.
				if (c.i16(0x344) != 0)
				{
					c.put16(0x340, std::uint16_t(c.i16(0x340) - 1));
					c.put8(0x34b, bl);
					c.put8(0x34a, 0x1du);
				}
				else
				{
					c.put8(0x34a, bl);
					c.put16(0x340, std::uint16_t(c.i16(0x340) - 1));
				}
			}
			else
				c.put16(0x340, std::uint16_t(c.i16(0x340) - 1));
		}
		else
		{
			const std::int16_t t344 = c.i16(0x344);
			if (t344 != 0)
			{
				if (t344 == 1)
				{
					const std::uint8_t bl = c.u8(0x34b);
					race_camera_save_4833e0(c, 0x1e);
					// 49A650(0x16A,0) / 49A650(0x16B,0): bare RET.
					c.put8(0x34a, bl);
				}
				c.put16(0x344, std::uint16_t(c.i16(0x344) - 1));
			}
			else if ((mask & 0x40000u) != 0u && byte_780270 == 0u)
			{
				race_camera_save_4833e0(c, 0x1e);
				const std::int8_t v = c.i8(0x34a);
				c.put8(0x34a, v > 0 ? std::uint8_t(v - 1) : 2u);
			}
		}
		const std::int16_t t346 = c.i16(0x346);
		if (t346 > 0)
			c.put16(0x346, std::uint16_t(t346 - 1));
	}

	namespace
	{
		// 483CE0 (EDI camera, EBX car; entry): steering history +300..+33A and the
		// view-specific eye swing.
		void eye_swing_483ce0(Bytes c, Bytes car, Bytes e, Bytes live_813750)
		{
			std::int32_t sum = 0;
			for (unsigned k = 0; k < 0x1d; ++k)
			{
				const std::size_t to = 0x33a - k * 2;
				const std::int16_t w = c.i16(to - 2);
				c.put16(to, std::uint16_t(w));
				sum += w;
			}
			const std::int16_t newest = car.i16(0x1fc);
			c.put16(0x300, std::uint16_t(newest));
			sum += newest;
			const std::int8_t view = c.i8(0x34a);
			if (view < 2 || view > 0x15)
				return;
			const std::int32_t index = (view - 2) * 0x1e + car.i8(0x11);
			const Bytes t = live_813750.sub(std::size_t(index) * 0x24, 0x24);
			const float avg = float(sum) * 0.0333333351f; // 5A91BC
			const std::int32_t w = std::int32_t(avg);     // CVTTSS2SI
			float a = float((X(w) * AngleUnit) * X(t.f32(0x18)));
			const float high = t.f32(0x1c) * 0.0174532924f; // 6281C4
			if (a >= high)
				a = high;
			const float low = t.f32(0x20) * 0.0174532924f;
			if (low >= a)
				a = low;
			const float r = float(x87_abs(X(e.f32(0x14) - e.f32(0x8)))); // 449390
			const float ny = float(x87_sin(a) * X(r) + X(e.f32(4)));
			const float nz = float(x87_cos(a) * X(r));
			e.putf(4, ny);
			e.putf(8, nz); // +0 is written back unchanged
		}
	}

	namespace
	{
		// +130 view-yaw term shared by 4834A0 / 483600: x87 fild/fmul/fadd chain.
		float yaw_term(Bytes car, float base, bool quarter, bool add_2ec)
		{
			std::int16_t w = car.i16(0x200);
			if (quarter)
			{
				const std::uint16_t cx = std::uint16_t(w);
				const std::int32_t q = std::int32_t(w) / 4;
				w = std::int16_t(std::uint16_t(cx - std::uint16_t(q)));
			}
			X v = X(std::int32_t(w)) * AngleUnit;
			if (add_2ec)
				v += X(car.f32(0x2ec));
			v += X(base);
			return float(v);
		}

		// 4834A0 (EDI entry, ESI camera; car): snap to the view entry.
		void view_snap_4834a0(Bytes c, Bytes e, Bytes car, PcMatrixStack& s)
		{
			pc_matrix_push(s);
			pc_matrix_load(s, c.sub(e.u32(0x30) != 0u ? 0x200 : 0x240, 64));
			pc_matrix_get(s, c.sub(0x2c0, 64));
			c.put32(0x34c, e.u32(0x30));
			copy_words(c, 0xe0, e, 0, 3);
			copy_words(c, 0xec, e, 0xc, 3);
			put3(c, 0xf8, pc_matrix_point(s, get3(c, 0xe0)));
			put3(c, 0x104, pc_matrix_point(s, get3(c, 0xec)));
			pc_matrix_pop(s);
			c.put32(0x130, e.u32(0x20));
			const std::int8_t view = c.i8(0x34a);
			if (e.u32(0x30) != 0u)
			{
				if (view >= 0 && view <= 1)
					c.putf(0x130, yaw_term(car, c.f32(0x130), true, true));
			}
			else if ((view >= 2 && view <= 0x15) || view == 0x1b || view == 0x1c || view == 0x1d)
				c.putf(0x130, yaw_term(car, c.f32(0x130), false, false));
			c.put32(0xa4, e.u32(0x24));
			c.put32(0xac, e.u32(0x24));
			c.put32(0xc4, e.u32(0x18));
			c.put32(0xc8, e.u32(0x1c));
			c.put32(0x358, e.u32(0x28));
			c.putf(0x364, 0.f);
		}

		// 483600 (EBX camera; car, entry, t): blend from the previous view.
		void view_blend_483600(Bytes c, Bytes car, Bytes e, float t, PcMatrixStack& s)
		{
			const float u = 1.f - t;
			std::array<float, 16> a{}, b{};
			{
				const Bytes pa = c.sub(c.u32(0x350) != 0u ? 0x200 : 0x240, 64),
				            pb = c.sub(e.u32(0x30) != 0u ? 0x200 : 0x240, 64);
				for (unsigned k = 0; k < 16; ++k)
				{
					a[k] = pa.f32(k * 4);
					b[k] = pb.f32(k * 4);
				}
			}
			for (unsigned k : {0u, 1u, 2u, 4u, 5u, 6u, 8u, 9u, 10u})
			{
				float v = b[k] - a[k];
				v = v * u;
				a[k] = v + a[k];
			}
			CourseProbe cz = pc_normalize_vector_40ef00({a[8], a[9], a[10]});
			float d = a[1] * cz.y;
			d = d + a[0] * cz.x;
			d = d + a[2] * cz.z;
			a[8] = cz.x;
			a[9] = cz.y;
			a[10] = cz.z;
			CourseProbe dx{0.f - (d * cz.x - a[0]), 0.f - (d * cz.y - a[1]), 0.f - (d * cz.z - a[2])};
			dx = pc_normalize_vector_40ef00(dx);
			a[0] = dx.x;
			a[1] = dx.y;
			a[2] = dx.z;
			CourseProbe ey{float(X(dx.z) * cz.y - X(cz.z) * dx.y), float(X(cz.z) * dx.x - X(dx.z) * cz.x),
			               float(X(cz.x) * dx.y - X(dx.x) * cz.y)}; // 40EFF0
			ey = pc_normalize_vector_40ef00(ey);
			a[4] = ey.x;
			a[5] = ey.y;
			a[6] = ey.z;
			for (unsigned k : {12u, 13u, 14u})
			{
				float v = b[k] * u;
				v = v + a[k] * t;
				a[k] = v;
			}
			std::array<std::uint8_t, 64> m{};
			Bytes mb(m.data(), 64);
			for (unsigned k = 0; k < 16; ++k)
				mb.putf(k * 4, a[k]);
			pc_matrix_push_load(s, mb);
			pc_matrix_get(s, c.sub(0x2c0, 64));
			for (unsigned k = 0; k < 6; ++k)
			{
				float v = c.f32(0x110 + k * 4) * t;
				v = v + e.f32(k * 4) * u;
				c.putf(0xe0 + k * 4, v);
			}
			put3(c, 0xf8, pc_matrix_point(s, get3(c, 0xe0)));
			put3(c, 0x104, pc_matrix_point(s, get3(c, 0xec)));
			pc_matrix_pop(s);
			float r = e.f32(0x20);
			const std::int8_t view = c.i8(0x34a);
			if (e.u32(0x30) != 0u)
			{
				if (view >= 0 && view <= 1)
					c.putf(0x130, yaw_term(car, c.f32(0x130), true, true)); // overwritten below, as on PC
			}
			else if ((view >= 2 && view <= 0x15) || view == 0x1b || view == 0x1c || view == 0x1d)
				r = yaw_term(car, r, false, false);
			{
				float v = c.f32(0x134) * t;
				v = v + r * u;
				c.putf(0x130, v);
			}
			{
				float v = c.f32(0xa8) * t;
				v = v + e.f32(0x24) * u;
				c.putf(0xa4, v);
				c.putf(0xac, v);
			}
			{
				float v = c.f32(0xcc) * t;
				v = v + e.f32(0x18) * u;
				c.putf(0xc4, v);
			}
			{
				float v = c.f32(0xd0) * t;
				v = v + e.f32(0x1c) * u;
				c.putf(0xc8, v);
			}
			{
				float v = c.f32(0x35c) * t;
				v = v + e.f32(0x28) * u;
				c.putf(0x358, v);
			}
		}
	}

	void race_camera_eye_look_485590(Bytes car, Bytes c, Bytes e, std::int32_t frames, PcMatrixStack& s,
	                                 const PcRaceCameraInputs& in)
	{
		std::array<std::uint32_t, 6> saved{};
		for (unsigned k = 0; k < 6; ++k)
			saved[k] = e.u32(k * 4);
		const std::int8_t view = c.i8(0x34a); // 4855C8
		const std::int32_t model = car.i8(0x11);
		if (view == 1)
		{
			const Bytes m = in.live_818bb0.sub(std::size_t(model) * 0x24, 0x24);
			copy_words(e, 0, m, 0, 3);
			copy_words(e, 0xc, m, 0, 3);
			e.putf(0x14, e.f32(0x14) - 1.f);
		}
		else if (view >= 2 && view <= 0x15)
		{
			const Bytes m = in.live_813750.sub(std::size_t((view - 2) * 0x1e + model) * 0x24, 0x24);
			copy_words(e, 0, m, 0, 3);
			copy_words(e, 0xc, m, 0xc, 3);
			enhancements::camera_views_custom_eye(c, e, view); // Port: CUSTOM VIEW's eye / target
		}
		else if (view == 0x1b || view == 0x1c)
			e.putf(0x10, car.f32(0x2dc) + e.f32(0x10));
		e.putf(8, e.f32(8) - e.f32(0x2c));
		eye_swing_483ce0(c, car, e, in.live_813750);
		const std::int16_t n = c.i16(0x33c);
		if (n != 0)
		{
			const float f = enhancements::camera_views_blend_weight(
			    frames == 0 ? 1.f : float(std::int32_t(n)) / float(frames)); // Port: smooth_view_blend
			c.putf(0x364, f);
			view_blend_483600(c, car, e, f, s);
			c.put16(0x33c, std::uint16_t(c.i16(0x33c) - 1));
		}
		else
			view_snap_4834a0(c, e, car, s);
		if (!in.ground_43eb60)
			throw std::logic_error("485590 needs the 43EB60 course query");
		CourseProbe p = get3(c, 0xf8);
		in.ground_43eb60(p);
		const float y = p.y + 0.75f; // 6282A0
		if (y >= c.f32(0xfc))
			c.putf(0xfc, y);
		for (unsigned k = 0; k < 6; ++k)
			e.put32(k * 4, saved[k]);
	}

	void race_camera_start_485250(Bytes c, PcMatrixStack& s, PcCameraDevice& d, const PcCameraScreen& screen,
	                              const PcCameraBlend& blend, const PcRaceCameraInputs& in)
	{
		Bytes car = in.car;
		copy_words(c, 0xd4, car, 0x14, 3);
		race_camera_car_matrices_484810(c, car, s, in.live_818fe8);
		camera_fov_483c10(c, screen);
		c.put32(0x34c, 1);
		pc_matrix_push_load(s, c.sub(0x280, 64));
		put3(c, 0xf8, pc_matrix_point(s, get3(c, 0xe0)));
		put3(c, 0x104, pc_matrix_point(s, get3(c, 0xec)));
		pc_matrix_pop(s);
		race_camera_angles_484df0(c);
		camera_project_484bd0(c, s, d, screen, blend);
		if (in.timer_8367bc == 0x12bu)
			c.put8(0x34a, in.byte_7c24b8);
		else if (in.timer_8367bc == 0xb5u)
			race_camera_save_4833e0(c, 0);
	}

	void race_camera_race_4858d0(Bytes c, PcMatrixStack& s, PcCameraDevice& d, const PcCameraScreen& screen,
	                             const PcCameraBlend& blend, const PcRaceCameraInputs& in)
	{
		Bytes car = in.car;
		const enhancements::CameraZnearScope znear(false, car.size() ? car.i8(0x11) : 0); // Port: z_precision_fix
		copy_words(c, 0xd4, car, 0x14, 3);
		race_camera_car_matrices_484810(c, car, s, in.live_818fe8);
		if (c.i16(0x340) == 0)
			race_camera_view_timers_4832f0(c, car, in.network_7f9460_60, in.game_variant_780258);
		if (in.steering_82e7ec == 0u)
		{
			// Port: camera views (enhancements/camera_views.hpp): the player step of 484A40 (no crash
			// view running) goes on through the added views.
			const std::int8_t before = c.i8(0x34a);
			const bool step = (in.feature_mask_7d6778 & 0x40000u) != 0u && in.byte_780270 == 0u &&
			                  (c.i16(0x340) == 0 || c.u8(0x360) == 0xeu) && c.i16(0x344) == 0;
			race_camera_view_switch_484a40(c, in.feature_mask_7d6778, in.byte_780270);
			enhancements::camera_views_step(c, before, step);
		}
		const std::int8_t game_view = c.i8(0x34a);
		const std::int32_t view = enhancements::camera_views_frame_view(c); // Port: look-back while held
		if (view != game_view)
			c.put8(0x34a, std::uint8_t(view));
		race_camera_eye_look_485590(
		    car, c,
		    enhancements::camera_views_entry(c, in.live_818fe8.sub(std::size_t(std::int64_t(view) * 0x34), 0x34),
			                                 std::int8_t(view)),
		    0x1e, s, in);
		if (view != game_view)
			c.put8(0x34a, std::uint8_t(game_view));
		enhancements::camera_views_tv(c, car, in.ground_43eb60); // Port: the TV view
		enhancements::camera_views_orbit(c, car);                // Port: the right-stick look (camera_views.hpp)
		// Port diagnostic: OR2_CAM_TRACE, the eye / target relative to the car, the view and the blend count.
		if (static const bool trace = std::getenv("OR2_CAM_TRACE") != nullptr; trace)
			std::fprintf(stderr, "[cam] view %d blend %d eye %.3f %.3f %.3f target %.3f %.3f %.3f fov %.4f yaw %.4f\n",
			             c.i8(0x34a), c.i16(0x33c), c.f32(0xf8) - car.f32(0x14), c.f32(0xfc) - car.f32(0x18),
			             c.f32(0x100) - car.f32(0x1c), c.f32(0x104) - car.f32(0x14), c.f32(0x108) - car.f32(0x18),
			             c.f32(0x10c) - car.f32(0x1c), c.f32(0xa4), c.f32(0x130));
		if (in.network_7f9460_60 != 0u)
		{ // 55A930: LAN session
			if (c.u32(0x354) != 0u)
			{
				c.put32(0x37c, 0);
				c.put32(0x378, 0);
			}
			else
			{
				const float push = in.network_shake_800ad0; // 46C480
				if (push > 0.f)
				{
					// eye += (eye - target) * push * 0.2; eye.y -= min(push * 0.25, 0.3)
					CourseProbe back{c.f32(0xf8) - c.f32(0x104), c.f32(0xfc) - c.f32(0x108),
					                 c.f32(0x100) - c.f32(0x10c)};                                      // 40EFA0
					const float k = push * 0.200000003f;                                                // 5B0068
					back = {k * back.x, k * back.y, k * back.z};                                        // 40F050
					put3(c, 0xf8, {c.f32(0xf8) + back.x, back.y + c.f32(0xfc), back.z + c.f32(0x100)}); // 40EF10
					float drop = push * 0.25f;                                                          // 628088
					if (drop > 0.300000012f)
						drop = 0.300000012f; // 6280E4
					c.putf(0xfc, c.f32(0xfc) - drop);
				}
				if (c.u32(0x378) != 0u)
				{
					const float sign = (crt_rand(in) & 1) ? -1.f : 1.f; // 6280C4 / 62806C
					const std::int32_t n = c.i32(0x37c);
					const float amount = c.f32(0x380);
					c.putf(0x36c, float(centred_rand(in, n)) * (amount * 0.5f)); // 628064
					const float frames = float(c.i32(0x37c)) * 0.5f;
					const float r = float(crt_rand(in)) * 3.05175781e-05f;                  // 628154
					c.putf(0x370, (((r * frames) * sign) + frames) * (c.f32(0x380) * 2.f)); // 6280B0
					c.putf(0x374, float(centred_rand(in, c.i32(0x37c))) * (c.f32(0x380) * 0.5f));
					put3(c, 0xf8,
					     {c.f32(0xf8) + c.f32(0x36c), c.f32(0x370) + c.f32(0xfc),
					      c.f32(0x374) + c.f32(0x100)}); // 40EF10
					const std::int32_t left = c.i32(0x37c) - 1;
					c.put32(0x37c, std::uint32_t(left));
					if (left <= 0)
					{
						c.put32(0x37c, 0);
						c.put32(0x378, 0);
					}
				}
			}
		}
		race_camera_angles_484df0(c);
		camera_project_484bd0(c, s, d, screen, blend);
		// Port: the cockpit head turn's cabin lock (camera_views.hpp), from the view this frame ran.
		enhancements::camera_views_cockpit_lock(
		    c, car, in.live_818fe8.sub(std::size_t(std::int64_t(view) * 0x34), 0x34).f32(0x2c));
	}

	void race_camera_start_lan_485300(Bytes c, PcMatrixStack& s, PcCameraDevice& d, const PcCameraScreen& screen,
	                                  const PcCameraBlend& blend, const PcRaceCameraInputs& in)
	{
		for (unsigned o : {0xd4u, 0xd8u, 0xdcu})
			c.putf(o, 0.f);
		pc_matrix_push_unit(s);
		pc_matrix_get(s, c.sub(0x280, 64));
		pc_matrix_get(s, c.sub(0x200, 64));
		pc_matrix_get(s, c.sub(0x240, 64));
		pc_matrix_pop(s);
		camera_fov_483c10(c, screen);
		c.put32(0x34c, 1);
		pc_matrix_push_load(s, c.sub(0x280, 64));
		put3(c, 0xf8, pc_matrix_point(s, get3(c, 0xe0)));
		put3(c, 0x104, pc_matrix_point(s, get3(c, 0xec)));
		pc_matrix_pop(s);
		race_camera_angles_484df0(c);
		camera_project_484bd0(c, s, d, screen, blend);
		if (in.timer_8367bc == 0x167u)
			c.put8(0x34a, in.byte_7c24b8);
		else if (in.timer_8367bc == 0xb5u)
			race_camera_save_4833e0(c, 0);
	}

	void race_camera_demo_485b40(Bytes c, PcMatrixStack& s, PcCameraDevice& d, const PcCameraScreen& screen,
	                             const PcCameraBlend& blend, const PcRaceCameraInputs& in)
	{
		Bytes car = in.car;
		const Bytes rec = in.demo_record_4b6f40;
		if (!rec.size())
		{
			c.put8(0x34a, 2);
			copy_words(c, 0xd4, car, 0x14, 3);
			pc_matrix_push_unit(s);
			rotate_word_y(s, car, 0x2e);
			rotate_word_x(s, car, 0x2c);
			const CourseProbe back = pc_matrix_point(s, {0.f, 0.f, in.live_818fe8.f32(0x94)}); // 81907C: view 2 +2C
			pc_matrix_identity(s);
			pc_matrix_translate_vector(s, back);
			pc_matrix_translate_vector(s, get3(car, 0x14));
			rotate_word_y(s, car, 0x1fe);
			rotate_word_x(s, car, 0x1fc);
			rotate_word_z(s, car, 0x200);
			pc_matrix_get(s, c.sub(0x240, 64));
			pc_matrix_get(s, c.sub(0x200, 64));
			pc_matrix_pop(s);
			if (c.i16(0x340) == 0)
				race_camera_view_timers_4832f0(c, car, in.network_7f9460_60, in.game_variant_780258);
			race_camera_eye_look_485590(car, c, in.live_818fe8.sub(0x68, 0x34), 0x1e, s, in); // 819050: view 2
			race_camera_angles_484df0(c);
			camera_project_484bd0(c, s, d, screen, blend);
			return;
		}
		rec.check(0, 0x44);
		c.putf(0xbc, rec.f32(0x40) > 0.f ? rec.f32(0x40) : 0.100000001f); // 62813C
		if (rec.u32(4) == 1u)
		{
			copy_words(c, 0xd4, car, 0x14, 3);
			race_camera_car_matrices_484810(c, car, s, in.live_818fe8);
			if (c.i16(0x340) == 0)
				race_camera_view_timers_4832f0(c, car, in.network_7f9460_60, in.game_variant_780258);
			race_camera_view_switch_484a40(c, in.feature_mask_7d6778, in.byte_780270);
			const std::int8_t view = std::int8_t(rec.u8(0x30) - 1u);
			c.put8(0x34a, std::uint8_t(view));
			race_camera_eye_look_485590(car, c, in.live_818fe8.sub(std::size_t(std::int64_t(view) * 0x34), 0x34), 0x1e,
			                            s, in);
		}
		else if (rec.u32(4) == 0u)
		{
			const float near_fov = rec.f32(0x24) * 0.0174532924f, far_fov = rec.f32(0x28) * 0.0174532924f; // 6281C4
			const float reach = rec.f32(0x2c), jitter = rec.f32(0x20), half = jitter * 0.5f;
			pc_matrix_push_load(s, car.u32(0x5c) ? in.area_matrix_7d3190 : in.area_matrix_7d2da0);
			const CourseProbe from = pc_matrix_point(s, get3(rec, 8));
			pc_matrix_pop(s);
			pc_matrix_push_load(s, car.sub(0xb0, 64));
			put3(c, 0x104, pc_matrix_point(s, get3(rec, 0x14)));
			pc_matrix_pop(s);
			if (jitter > 0.f)
				for (unsigned o : {0x104u, 0x108u, 0x10cu})
					c.putf(o, ((float(crt_rand(in)) * 3.05175781e-05f) * jitter + c.f32(o)) + half); // 628154
			const float dz = c.f32(0x10c) - from.z, dy = c.f32(0x108) - from.y, dx = c.f32(0x104) - from.x;
			const float squared = (dz * dz + dy * dy) + dx * dx;
			const X length = x87_sqrt(X(squared)); // 449380
			float fov = near_fov;
			if (X(reach) > length)
				fov = (1.f - float(length) / reach) * (far_fov - near_fov) + near_fov;
			c.putf(0xa4, fov);
			c.putf(0xac, fov);
			put3(c, 0xf8, {rec.f32(0x34) * dx + from.x, rec.f32(0x38) * dy + from.y, rec.f32(0x3c) * dz + from.z});
		}
		race_camera_angles_484df0(c);
		camera_project_484bd0(c, s, d, screen, blend);
	}

	void race_camera_goal_4853d0(Bytes c, PcMatrixStack& s, PcCameraDevice& d, const PcCameraScreen& screen,
	                             const PcCameraBlend& blend, const PcRaceCameraInputs& in)
	{
		Bytes car = in.car;
		const enhancements::CameraZnearScope znear(true, car.size() ? car.i8(0x11) : 0); // Port: z_precision_fix
		copy_words(c, 0xd4, car, 0x14, 3);
		race_camera_car_matrices_484810(c, car, s, in.live_818fe8);
		camera_fov_483c10(c, screen);
		c.put32(0x34c, 1);
		pc_matrix_push_load(s, c.sub(0x280, 64));
		put3(c, 0xf8, pc_matrix_point(s, get3(c, 0xe0)));
		put3(c, 0x104, pc_matrix_point(s, get3(c, 0xec)));
		pc_matrix_pop(s);
		copy_words(c, 0xd4, c, 0xf8, 3);
		race_camera_angles_484df0(c);
		camera_project_484bd0(c, s, d, screen, blend);
	}

	// 485830 (modes 20/21/22, Time Over): the race camera on views 1A..1D; any
	// other view is saved (4833E0 with 0x1E frames) and view 1A taken (then
	// 49A650(0x16A, 1) and 49A650(0x16B, 1), both RET).
	void race_camera_timeover_485830(Bytes c, PcMatrixStack& s, PcCameraDevice& d, const PcCameraScreen& screen,
	                                 const PcCameraBlend& blend, const PcRaceCameraInputs& in)
	{
		Bytes car = in.car; // [799D18]
		copy_words(c, 0xd4, car, 0x14, 3);
		race_camera_car_matrices_484810(c, car, s, in.live_818fe8);
		const std::int32_t v = c.i8(0x34a);
		if (v < 0x1a || v > 0x1d)
		{
			race_camera_save_4833e0(c, 0x1e);
			c.put8(0x34a, 0x1a);
		}
		const std::int32_t view = c.i8(0x34a);
		race_camera_eye_look_485590(car, c, in.live_818fe8.sub(std::size_t(std::int64_t(view) * 0x34), 0x34), 0x1e, s,
		                            in);
		race_camera_angles_484df0(c);
		camera_project_484bd0(c, s, d, screen, blend);
	}

	void race_camera_ending_485470(Bytes c, PcMatrixStack& s, PcCameraDevice& d, const PcCameraScreen& screen,
	                               const PcCameraBlend& blend)
	{
		copy_words(c, 0xf8, c, 0xe0, 3);
		copy_words(c, 0x104, c, 0xec, 3);
		copy_words(c, 0xd4, c, 0xe0, 3);
		c.put32(0x34c, 1);
		race_camera_angles_484df0(c);
		camera_project_484bd0(c, s, d, screen, blend);
	}

	void race_camera_mode16(Bytes c, PcMatrixStack& s, PcCameraDevice& d, const PcCameraScreen& screen,
	                        const PcCameraBlend& blend, const PcRaceCameraInputs& in)
	{
		if (std::int16_t(in.timer_8367bc) > 0xb4)
		{
			enhancements::camera_views_reset(); // Port: a race starts on the game's view
			if (in.game_variant_780258 == 3 || in.game_variant_780258 == 4)
				race_camera_start_lan_485300(c, s, d, screen, blend, in);
			else
				race_camera_start_485250(c, s, d, screen, blend, in);
		}
		else
			race_camera_race_4858d0(c, s, d, screen, blend, in);
	}
}

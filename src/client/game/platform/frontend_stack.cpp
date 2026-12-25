#include "driving/service_hole.hpp"
#include "frontend_stack.hpp"
#include "frontend_welcome.hpp"
#include <initializer_list>
#include <stdexcept>

namespace outrun::platform
{
	namespace
	{
		void set_transition(driving::Bytes owner, const FrontendStackServices& services, std::uint32_t key,
		                    std::uint32_t event, const char* caller)
		{
			std::uint32_t transition = ~0u;
			if (services.ui)
				transition = services.ui(services.user, 0x4432b0u, key);
			else
				driving::service_hole(caller, "s.ui");
			owner.put32(0xce8u, transition);
			owner.put8(0xcf0u, transition != ~0u);
			owner.put8(0xcf1u, 0u);
			if (services.ui)
				services.ui(services.user, event, key);
			else
				driving::service_hole(caller, "s.ui");
		}
	}

	std::uint32_t frontend_unwind_4448c0(driving::Bytes owner, std::uint32_t target, const FrontendStackServices& s)
	{
		if (target == ~0u)
			return 0u;
		auto depth = owner.u32(0x484u);
		if (depth > 0x80u)
			throw std::out_of_range("frontend unwind depth");
		std::uint32_t selected = 0u;
		for (; selected < depth; ++selected)
		{
			if (s.key && s.key(s.user, owner.u32(0x284u + selected * 4u)) == target)
				break;
		}
		if (selected == depth)
			return 0u;
		const bool removed = selected + 1u < depth;
		while (depth > selected + 1u)
		{
			const auto handle = owner.u32(0x280u + depth * 4u);
			if (handle && s.release)
				s.release(s.user, handle);
			owner.put32(0x484u, --depth);
		}
		const auto handle = owner.u32(0x280u + depth * 4u);
		if (removed && (!s.invoke || std::uint8_t(s.invoke(s.user, handle, 4u)) == 0u))
			return 1u;
		const auto key =
		    s.key ? s.key(s.user, handle) : (outrun::driving::service_hole("frontend_unwind_4448c0", "s.key"), target);
		set_transition(owner, s, key, 0x4448c0u, __func__);
		return 0u;
	}

	void frontend_close_overlays_4430b0(driving::Bytes owner, const FrontendStackServices& s)
	{
		for (const auto offset : {0x490u, 0x488u})
		{
			if (!owner.u8(offset + 4u))
				continue;
			if (const auto handle = owner.u32(offset))
			{
				if (s.release)
					s.release(s.user, handle);
				else
					outrun::driving::service_hole("frontend_close_overlays_4430b0", "s.release");
				owner.put32(offset, 0u);
			}
			owner.put8(offset + 4u, 0u);
		}
	}

	bool frontend_open_overlay_443fa0(driving::Bytes owner, std::uint32_t key, const FrontendStackServices& s)
	{
		frontend_close_overlays_4430b0(owner, s);
		const auto created =
		    s.create ? s.create(s.user, key) : (driving::service_hole("frontend_open_overlay_443fa0", "s.create"), 0u);
		if (!created)
			return false;
		owner.put32(0x488u, created);
		if (s.invoke && std::uint8_t(s.invoke(s.user, created, 4u)) != 0u)
		{
			owner.put8(0x48cu, 1u);
			return true;
		}
		if (s.release)
			s.release(s.user, created);
		else
			driving::service_hole("frontend_open_overlay_443fa0", "s.release");
		owner.put32(0x488u, 0u);
		return false;
	}

	void frontend_reopen_overlay_445310(driving::Bytes owner, std::uint32_t kind, const FrontendStackServices& s)
	{
		auto target = [&](std::uint32_t handle)
		{
			if (s.target)
				return s.target(s.user, handle);
			driving::service_hole("frontend_reopen_overlay_445310", "s.target");
			return 0x53u;
		};
		auto release = [&](std::uint32_t handle)
		{
			if (s.release)
				s.release(s.user, handle);
			else
				driving::service_hole("frontend_reopen_overlay_445310", "s.release");
		};
		std::uint32_t key = 0x53u;
		switch (kind)
		{
		case 0u:
			key = target(owner.u32(0x280u + owner.u32(0x484u) * 4u));
			(void)frontend_pop_444f40(owner, s);
			break;
		case 1u:
			key = target(owner.u32(0x488u));
			frontend_close_overlays_4430b0(owner, s);
			break;
		case 2u:
			key = target(owner.u32(0x490u));
			release(owner.u32(0x490u));
			owner.put32(0x490u, 0u);
			owner.put8(0x494u, 0u);
			break;
		case 3u:
			if (s.key)
			{
				const auto overlay = s.key(s.user, owner.u32(0x498u));
				if (overlay >= 0x46u && overlay <= 0x48u)
					frontend_close_overlays_4430b0(owner, s);
			}
			else
				driving::service_hole("frontend_reopen_overlay_445310", "s.key");
			key = target(owner.u32(0x498u));
			release(owner.u32(0x498u));
			driving::compact_u32_list_441410(owner.sub(0x498u, 0x84u), 0);
			break;
		default:
			break;
		}
		(void)frontend_open_overlay_443fa0(owner, key, s);
	}

	bool frontend_push_444fe0(driving::Bytes owner, std::uint32_t key, const FrontendStackServices& s)
	{
		const auto depth = owner.u32(0x484u);
		if (depth == 0u || depth >= 0x80u)
			throw std::out_of_range("frontend push depth");
		frontend_close_overlays_4430b0(owner, s);
		const auto created =
		    s.create ? s.create(s.user, key) : (outrun::driving::service_hole("frontend_push_444fe0", "s.create"), 0u);
		if (!created)
			return false;
		if (s.invoke)
			s.invoke(s.user, owner.u32(0x280u + depth * 4u), 0x10u);
		else
			outrun::driving::service_hole("frontend_push_444fe0", "s.invoke");
		if (!s.invoke || std::uint8_t(s.invoke(s.user, created, 4u)) == 0u)
		{
			if (s.release)
				s.release(s.user, created);
			else
				outrun::driving::service_hole("frontend_push_444fe0", "s.release");
			return false;
		}
		owner.put32(0x284u + depth * 4u, created);
		owner.put32(0x484u, depth + 1u);
		const auto created_key =
		    s.key ? s.key(s.user, created) : (outrun::driving::service_hole("frontend_push_444fe0", "s.key"), key);
		set_transition(owner, s, created_key, 0x4447d0u, __func__);
		return true;
	}

	bool frontend_pop_444f40(driving::Bytes owner, const FrontendStackServices& s)
	{
		if (owner.u8(0x494u))
		{
			if (s.release)
				s.release(s.user, owner.u32(0x490u));
			else
				outrun::driving::service_hole("frontend_pop_444f40", "s.release");
			owner.put32(0x490u, 0u);
			owner.put8(0x494u, 0u);
			return true;
		}
		if (owner.u8(0x48cu))
		{
			frontend_close_overlays_4430b0(owner, s);
			return true;
		}
		auto depth = owner.u32(0x484u);
		if (depth == 0u || depth > 0x80u)
			throw std::out_of_range("frontend pop depth");
		if (depth > 1u)
		{
			if (s.release)
				s.release(s.user, owner.u32(0x280u + depth * 4u));
			else
				outrun::driving::service_hole("frontend_pop_444f40", "s.release");
			--depth;
			owner.put32(0x484u, depth);
			if (!s.invoke || std::uint8_t(s.invoke(s.user, owner.u32(0x280u + depth * 4u), 4u)) == 0u)
				return false;
		}
		const auto handle = owner.u32(0x280u + depth * 4u);
		if (s.ui && s.key)
			s.ui(s.user, 0x444880u, s.key(s.user, handle));
		return true;
	}

	namespace
	{
		std::uint32_t welcome_call(const FrontendWelcomeServices& s, std::uint32_t pc,
		                           std::initializer_list<std::uint32_t> args = {})
		{
			return s.call ? s.call(s.user, pc, args.begin(), args.size())
			              : (outrun::driving::service_hole("frontend_welcome", "s.call"), 0u);
		}

		void finish_welcome(driving::Bytes child, const FrontendWelcomeServices& s)
		{
			welcome_call(s, 0x4285a0u, {child.u32(0x744u)});
			welcome_call(s, 0x414790u, {~0u});
			child.put32(0x740u, 2u);
			welcome_call(s, 0x4413f0u, {1u});
		}
	}

	bool frontend_welcome_init_4c5180(driving::Bytes child, const FrontendWelcomeServices& s)
	{
		child.check(0x754u, 4u);
		child.put32(4u, 21u);
		child.put32(0x74cu, 0u);
		child.put32(0x754u, 0u);
		welcome_call(s, 0x401030u, {0u});
		welcome_call(s, 0x4afea0u, {1u});
		child.put32(0x744u, welcome_call(s, 0x428320u, {0x4400d8u, 0u, 0u}));
		child.put32(0x740u, 0u);
		child.put8(0x751u, 0u);
		welcome_call(s, 0x442f20u, {0u, 0u});
		welcome_call(s, 0x447000u, {0u, 0u});
		welcome_call(s, 0x440ea0u, {~0u, ~0u, ~0u, ~0u, ~0u, ~0u, ~0u, ~0u});
		child.put8(0x750u, 1u);
		return true;
	}

	std::uint32_t frontend_welcome_control_4c5210(driving::Bytes child, const FrontendWelcomeServices& s)
	{
		child.check(0x754u, 4u);
		switch (child.u32(0x740u))
		{
		case 0u:
			welcome_call(s, 0x414790u, {1u});
			child.put32(0x740u, 1u);
			welcome_call(s, 0x4413f0u, {0u});
			child.put32(0x754u, 0u);
			break;
		case 1u:
			if (const auto timer = child.u32(0x754u))
			{
				child.put32(0x754u, timer - 1u);
				if (timer == 1u)
				{
					child.put8(0x751u, child.u8(0x751u) == 0u);
					child.put32(0x740u, 0u);
				}
			}
			else if (welcome_call(s, 0x4536c0u, {1u}) || welcome_call(s, 0x4536c0u, {4u}))
			{
				finish_welcome(child, s);
				welcome_call(s, 0x4249f0u, {0x40u});
			}
			else if (welcome_call(s, 0x4536f0u, {2u}) || welcome_call(s, 0x4536f0u, {8u}))
			{
				const auto text = welcome_call(s, 0x465eb0u, {0x4b3u});
				welcome_call(s, 0x492690u, {0x17u, text, ~0u, 10u});
				child.put32(4u, 46u);
				welcome_call(s, 0x4249f0u, {0u});
				return 4u;
			}
			break;
		case 2u:
			child.put32(4u, welcome_call(s, 0x416380u));
			welcome_call(s, 0x4040f0u);
			return 1u;
		default:
			break;
		}
		return 0u;
	}

	void frontend_welcome_suspend_4c5350(driving::Bytes child, const FrontendWelcomeServices& s)
	{
		child.check(0x754u, 4u);
		if (child.u8(0x750u))
		{
			finish_welcome(child, s);
			welcome_call(s, 0x401000u, {0u, 30u, 1u});
			child.put8(0x750u, 0u);
		}
		welcome_call(s, 0x442f20u, {1u, 1u});
	}
}

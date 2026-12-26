// PC-derived regression for the drift-transition routines of the PC build:
//   RearGripCtrl 0x4A2FA0, rear-grip curve helper 0x4A3260,
//   SlipAngleCtrl 0x4A3310, CorneringCtrl 0x4A3950.
// Expected values come from executing the original function bytes of the
// hash-pinned PC image against the synthetic buffers built here; no retail
// code or data is stored in this repository.
#include "driving/pc_common_control.hpp"
#include <array>
#include <cstring>
#include <iostream>
#include <stdexcept>
using namespace outrun::driving;
namespace
{
unsigned checks = 0;
void require(bool b, const char *why)
{
    ++checks;
    if (!b)
        throw std::runtime_error(why);
}
std::uint32_t bits(float f)
{
    std::uint32_t u;
    std::memcpy(&u, &f, 4);
    return u;
}
std::uint16_t u16(Bytes b, std::size_t o)
{
    return std::uint16_t(b.i16(o));
}
struct Fixture
{
    std::array<std::uint8_t, 0x1000> es{}, ws{};
    std::array<std::uint8_t, 0x4000> ps{};
    Bytes e()
    {
        return {es.data(), es.size()};
    }
    Bytes w()
    {
        return {ws.data(), ws.size()};
    }
    Bytes p()
    {
        return {ps.data(), ps.size()};
    }
};
struct CurveCase
{
    const char *name;
    std::uint8_t timer;
    std::int32_t d94;
    std::int16_t d46;
    std::int32_t index;
    float base;
    float target;
    std::uint32_t expected;
};
void check_rear_grip_curve()
{
    // 0x4A3260: base = params[(index+0x32)*0x4C] + 2; timer<=0 -> base;
    // otherwise target = params[(index+0x36)*0x4C] + clamp(d94*0.110742,0,20)
    // and result = |sin(d46*unit)|*(target-base)+base.
    static const CurveCase cases[] = {
        {"base index 0", 0, 0, 0, 0, 1.5f, 5.0f, 0x3fc00000u},
        {"base index 1", 0, 0, 0, 1, 2.0f, 6.0f, 0x40000000u},
        {"base index 2", 0, 0, 0, 2, 0.5f, 4.0f, 0x3f000000u},
        {"blend sin=1 timer 0", 10, 0, 16384, 0, 1.5f, 5.0f, 0x40a00000u},
        {"blend sin=1/2", 10, 0, 8192, 0, 1.5f, 5.0f, 0x407e6455u},
        {"blend negative sin", 10, 0, -16384, 1, 2.0f, 6.0f, 0x40c00000u},
        {"timer clamp high", 10, 1000, 16384, 0, 1.5f, 5.0f, 0x41c80000u},
        {"timer clamp low", 10, -50, 16384, 0, 1.5f, 5.0f, 0x40a00000u},
        {"timer fractional", 1, 90, 4096, 1, 2.0f, 6.0f, 0x40eb090cu},
        {"timer one", 1, 1, 16384, 0, 1.5f, 5.0f, 0x40a38b33u},
    };
    for (const auto &c : cases)
    {
        Fixture f;
        auto e = f.e(), p = f.p();
        e.put8(0xd36, c.timer);
        e.puti(0xd94, c.d94);
        e.put16(0xd46, std::uint16_t(c.d46));
        p.putf(std::size_t(c.index + 0x32) * 0x4cu, c.base - 2.0f);
        p.putf(std::size_t(c.index + 0x36) * 0x4cu, c.target);
        require(bits(rear_grip_curve_4a3260(e, p, c.index)) == c.expected, c.name);
    }
    Fixture f;
    bool threw = false;
    try
    {
        (void)rear_grip_curve_4a3260(f.e(), f.p(), -1);
    }
    catch (const std::exception &)
    {
        threw = true;
    }
    require(threw, "negative curve index rejected");
}
struct RearGripCase
{
    const char *name;
    std::uint8_t timer;
    std::uint8_t gear;
    std::array<std::int32_t, 3> counters;
    std::uint32_t running;
    std::int16_t steer, product, pos202;
    float side;
    std::uint8_t work_flags;
    std::array<float, 5> params;         // 0x1d18 low, 0x1d64 high, 0x1c34, 0x1c80, 0x1ccc
    std::array<std::int32_t, 4> volumes; // volume1, volume2, old1, old2
    std::uint8_t exp_timer;
    std::array<std::int32_t, 3> exp_counters;
    std::uint32_t exp_grip;
};
void check_rear_grip_ctrl()
{
    // 0x4A2FA0: timer decrement, analogue-volume edge arming (40), manual-gear
    // counter decrement, steering-assist span subtraction, work bit 3 blend,
    // high-steer side override and final [0,1] clamp on event+0xD38.
    static const RearGripCase cases[] = {
        {"timer decrement",
         5,
         0,
         {0, 0, 0},
         0x00000000u,
         0,
         0,
         0,
         0.0f,
         0,
         {0.25f, 0.5f, 0.1f, 0.2f, 0.3f},
         {100, 5, 100, 5},
         4,
         {0, 0, 0},
         0x3f800000u},
        {"timer floor",
         0,
         0,
         {0, 0, 0},
         0x00000000u,
         0,
         0,
         0,
         0.0f,
         0,
         {0.25f, 0.5f, 0.1f, 0.2f, 0.3f},
         {100, 5, 100, 5},
         0,
         {0, 0, 0},
         0x3f800000u},
        {"volume2 rising edge",
         0,
         0,
         {0, 0, 0},
         0x00000000u,
         0,
         0,
         0,
         0.0f,
         0,
         {0.25f, 0.5f, 0.1f, 0.2f, 0.3f},
         {100, 11, 100, 10},
         40,
         {0, 0, 0},
         0x3f800000u},
        {"volume2 edge blocked v1",
         0,
         0,
         {0, 0, 0},
         0x00000000u,
         0,
         0,
         0,
         0.0f,
         0,
         {0.25f, 0.5f, 0.1f, 0.2f, 0.3f},
         {250, 11, 100, 10},
         0,
         {0, 0, 0},
         0x3f800000u},
        {"volume1 falling edge",
         0,
         0,
         {0, 0, 0},
         0x00000000u,
         0,
         0,
         0,
         0.0f,
         0,
         {0.25f, 0.5f, 0.1f, 0.2f, 0.3f},
         {100, 11, 250, 11},
         40,
         {0, 0, 0},
         0x3f800000u},
        {"manual counters",
         0,
         1,
         {3, 0, 1},
         0x00000000u,
         0,
         0,
         0,
         0.0f,
         0,
         {0.25f, 0.5f, 0.1f, 0.2f, 0.3f},
         {100, 5, 100, 5},
         0,
         {2, 0, 0},
         0x3f800000u},
        {"stationary",
         0,
         0,
         {0, 0, 0},
         0x00000000u,
         0,
         0,
         0,
         0.0f,
         0,
         {0.25f, 0.5f, 0.1f, 0.2f, 0.3f},
         {100, 5, 100, 5},
         0,
         {0, 0, 0},
         0x3f800000u},
        {"assist negative product",
         2,
         0,
         {0, 0, 0},
         0x00000064u,
         1024,
         -1,
         32512,
         0.0f,
         0,
         {0.25f, 0.5f, 0.1f, 0.2f, 0.3f},
         {100, 5, 100, 5},
         1,
         {0, 0, 0},
         0x00000000u},
        {"assist zero product",
         2,
         0,
         {0, 0, 0},
         0x00000064u,
         1024,
         0,
         32512,
         0.0f,
         0,
         {0.25f, 0.5f, 0.1f, 0.2f, 0.3f},
         {100, 5, 100, 5},
         1,
         {0, 0, 0},
         0x00000000u},
        {"assist positive product",
         2,
         0,
         {0, 0, 0},
         0x00000064u,
         1024,
         1,
         32512,
         0.0f,
         0,
         {0.25f, 0.5f, 0.1f, 0.2f, 0.3f},
         {100, 5, 100, 5},
         1,
         {0, 0, 0},
         0x00000000u},
        {"assist steer clamp 0x600",
         2,
         0,
         {0, 0, 0},
         0x00000064u,
         1792,
         1,
         32512,
         0.0f,
         0,
         {0.25f, 0.5f, 0.1f, 0.2f, 0.3f},
         {100, 5, 100, 5},
         12,
         {0, 0, 0},
         0x00000000u},
        {"assist x one",
         2,
         0,
         {0, 0, 0},
         0x00000064u,
         1024,
         1,
         32512,
         0.0f,
         0,
         {0.25f, 0.5f, 0.1f, 0.2f, 0.3f},
         {100, 5, 100, 5},
         1,
         {0, 0, 0},
         0x00000000u},
        {"assist x zero",
         2,
         0,
         {0, 0, 0},
         0x00000064u,
         1024,
         1,
         16384,
         0.0f,
         0,
         {0.25f, 0.5f, 0.1f, 0.2f, 0.3f},
         {100, 5, 100, 5},
         1,
         {0, 0, 0},
         0x00000000u},
        {"assist negative steer",
         2,
         0,
         {0, 0, 0},
         0x00000064u,
         -1024,
         1,
         -32512,
         0.0f,
         0,
         {0.25f, 0.5f, 0.1f, 0.2f, 0.3f},
         {100, 5, 100, 5},
         1,
         {0, 0, 0},
         0x00000000u},
        {"work bit3 blend",
         2,
         0,
         {0, 0, 0},
         0x00000064u,
         16384,
         1,
         32512,
         0.0f,
         8,
         {0.25f, 0.5f, 0.1f, 0.2f, 0.3f},
         {100, 5, 100, 5},
         12,
         {0, 0, 0},
         0x3f800000u},
        {"high steer side",
         2,
         0,
         {0, 0, 0},
         0x00000064u,
         14592,
         0,
         0,
         1.0f,
         0,
         {0.25f, 0.5f, 0.1f, 0.2f, 0.3f},
         {100, 5, 100, 5},
         12,
         {0, 0, 0},
         0x3f800000u},
        {"high steer side mismatch",
         2,
         0,
         {0, 0, 0},
         0x00000064u,
         14592,
         0,
         0,
         -1.0f,
         0,
         {0.25f, 0.5f, 0.1f, 0.2f, 0.3f},
         {100, 5, 100, 5},
         12,
         {0, 0, 0},
         0x00000000u},
        {"high steer negative",
         2,
         0,
         {0, 0, 0},
         0x00000064u,
         -14592,
         0,
         0,
         -1.0f,
         0,
         {0.25f, 0.5f, 0.1f, 0.2f, 0.3f},
         {100, 5, 100, 5},
         12,
         {0, 0, 0},
         0x3f800000u},
        {"clamp upper",
         2,
         0,
         {0, 0, 0},
         0x00000064u,
         1024,
         0,
         32512,
         0.0f,
         0,
         {5.0f, -3.0f, 5.0f, 5.0f, 5.0f},
         {100, 5, 100, 5},
         1,
         {0, 0, 0},
         0x3f800000u},
        {"clamp lower",
         2,
         0,
         {0, 0, 0},
         0x00000064u,
         1024,
         0,
         32512,
         0.0f,
         0,
         {0.25f, 0.5f, -5.0f, -5.0f, -5.0f},
         {100, 5, 100, 5},
         1,
         {0, 0, 0},
         0x00000000u},
        {"steer below threshold",
         2,
         0,
         {0, 0, 0},
         0x00000064u,
         767,
         1,
         32512,
         0.0f,
         0,
         {0.25f, 0.5f, 0.1f, 0.2f, 0.3f},
         {100, 5, 100, 5},
         1,
         {0, 0, 0},
         0x3f800000u},
        {"steer threshold",
         2,
         0,
         {0, 0, 0},
         0x00000064u,
         768,
         1,
         32512,
         0.0f,
         0,
         {0.25f, 0.5f, 0.1f, 0.2f, 0.3f},
         {100, 5, 100, 5},
         1,
         {0, 0, 0},
         0x00000000u},
    };
    for (const auto &c : cases)
    {
        Fixture f;
        auto e = f.e(), w = f.w(), p = f.p();
        e.put8(0xd36, c.timer);
        e.put8(0x13, c.gear);
        e.puti(0xd94, c.counters[0]);
        e.puti(0xd98, c.counters[1]);
        e.puti(0xd9c, c.counters[2]);
        e.put32(0x1f4, c.running);
        e.put16(0x4e, std::uint16_t(c.steer));
        e.put16(0x16a, std::uint16_t(c.product));
        e.put16(0x202, std::uint16_t(c.pos202));
        e.putf(0x26c, c.side);
        w.put8(0x244, c.work_flags);
        p.putf(0x1d18, c.params[0]);
        p.putf(0x1d64, c.params[1]);
        p.putf(0x1c34, c.params[2]);
        p.putf(0x1c80, c.params[3]);
        p.putf(0x1ccc, c.params[4]);
        const RearGripInputs in{c.volumes[0], c.volumes[1], c.volumes[2], c.volumes[3]};
        rear_grip_ctrl(e, w, p, in);
        require(e.u8(0xd36) == c.exp_timer, c.name);
        require(e.i32(0xd94) == c.exp_counters[0] && e.i32(0xd98) == c.exp_counters[1] &&
                    e.i32(0xd9c) == c.exp_counters[2],
                c.name);
        require(e.u32(0xd38) == c.exp_grip, c.name);
    }
}
struct SlipCase
{
    const char *name;
    std::uint8_t timer;
    std::int16_t d46, d48, d4a, input, pos202;
    float d3c, speed, grip;
    std::int16_t steer;
    std::uint8_t blocked, disabled;
    std::uint32_t assist_gate;
    float assist_state, dot, p0;
    std::uint16_t exp_d44, exp_d46, exp_d48;
    std::uint32_t exp_d3c;
};
void check_slip_angle_ctrl()
{
    // 0x4A3310: speed-interpolated coefficient table (timer>=12 selects the
    // 0x1DB0 set), d4A-dependent adjust, grip clamp, assist force scaling,
    // rate-limited angle integration (+/-0x3400), opposite-steer d3C blend,
    // d48/angle mix into d44 and the event+0x283 disable reset.
    static const SlipCase cases[] = {
        {"timer 0 straight",
         0,
         0,
         0,
         0,
         0,
         0,
         0.0f,
         1.0f,
         0.0f,
         0,
         0,
         0,
         0,
         0.0f,
         0.0f,
         1.0f,
         0x0000,
         0x0000,
         0x0000,
         0x00000000u},
        {"timer 11 table B",
         11,
         0,
         0,
         0,
         1024,
         8192,
         0.0f,
         1.0f,
         0.5f,
         1024,
         0,
         0,
         0,
         0.0f,
         0.0f,
         1.0f,
         0xfc36,
         0x0000,
         0x0000,
         0x00000000u},
        {"timer 12 table A",
         12,
         0,
         0,
         0,
         1024,
         8192,
         0.0f,
         1.0f,
         0.5f,
         1024,
         0,
         0,
         0,
         0.0f,
         0.0f,
         1.0f,
         0xfc35,
         0x0000,
         0x0000,
         0x00000000u},
        {"speed low clamp",
         12,
         0,
         0,
         0,
         1024,
         8192,
         0.0f,
         0.5f,
         0.5f,
         1024,
         0,
         0,
         0,
         0.0f,
         0.0f,
         1.0f,
         0xfcdc,
         0x0000,
         0x0000,
         0x00000000u},
        {"speed high clamp",
         12,
         0,
         0,
         0,
         1024,
         8192,
         0.0f,
         2.5f,
         0.5f,
         1024,
         0,
         0,
         0,
         0.0f,
         0.0f,
         1.0f,
         0xfc08,
         0x0000,
         0x0000,
         0x00000000u},
        {"d4a negative d46 below",
         12,
         -4096,
         10,
         -2048,
         1024,
         8192,
         0.0f,
         1.0f,
         0.5f,
         1024,
         0,
         0,
         0,
         0.0f,
         0.0f,
         1.0f,
         0xec43,
         0xf015,
         0x0015,
         0x00000000u},
        {"d4a negative d46 positive",
         12,
         1280,
         10,
         -2048,
         1024,
         8192,
         0.0f,
         1.0f,
         0.5f,
         1024,
         0,
         0,
         0,
         0.0f,
         0.0f,
         1.0f,
         0x00c7,
         0x04fc,
         0xfffc,
         0x3cce69a0u},
        {"d4a negative d46 zero",
         12,
         0,
         10,
         -2048,
         1024,
         8192,
         0.0f,
         1.0f,
         0.5f,
         1024,
         0,
         0,
         0,
         0.0f,
         0.0f,
         1.0f,
         0xfc3d,
         0x0008,
         0x0008,
         0x00000000u},
        {"d4a positive d46 above",
         12,
         8192,
         10,
         2048,
         1024,
         8192,
         0.0f,
         1.0f,
         0.5f,
         1024,
         0,
         0,
         0,
         0.0f,
         0.0f,
         1.0f,
         0x1bd0,
         0x1ff1,
         0xfff1,
         0x3cce69a0u},
        {"d4a positive d46 negative",
         12,
         -1280,
         10,
         2048,
         1024,
         8192,
         0.0f,
         1.0f,
         0.5f,
         1024,
         0,
         0,
         0,
         0.0f,
         0.0f,
         1.0f,
         0xf748,
         0xfb13,
         0x0013,
         0x00000000u},
        {"opposite flag active",
         12,
         1536,
         10,
         0,
         1024,
         16384,
         0.2f,
         1.0f,
         0.5f,
         1024,
         0,
         0,
         0,
         0.0f,
         0.0f,
         1.0f,
         0x01d6,
         0x05fd,
         0xfffd,
         0x3e6bec54u},
        {"opposite flag inactive",
         12,
         1536,
         10,
         0,
         1024,
         0,
         0.2f,
         1.0f,
         0.5f,
         1024,
         0,
         0,
         0,
         0.0f,
         0.0f,
         1.0f,
         0x01d6,
         0x05fd,
         0xfffd,
         0x3e3851ecu},
        {"disabled resets",
         12,
         1024,
         10,
         0,
         1024,
         8192,
         0.0f,
         1.0f,
         0.5f,
         1024,
         0,
         1,
         0,
         0.0f,
         0.0f,
         1.0f,
         0x0000,
         0x0000,
         0xfffe,
         0x00000000u},
        {"assist gate on",
         12,
         256,
         0,
         0,
         1024,
         8192,
         0.0f,
         1.0f,
         1.0f,
         1024,
         0,
         0,
         1,
         0.5f,
         0.0f,
         4.0f,
         0xfd35,
         0x0100,
         0x0000,
         0x00000000u},
        {"assist gate off state high",
         12,
         256,
         0,
         0,
         1024,
         8192,
         0.0f,
         1.0f,
         1.0f,
         1024,
         0,
         0,
         1,
         1.0f,
         0.0f,
         4.0f,
         0xfd27,
         0x00f2,
         0xfff2,
         0x00000000u},
        {"assist blocked flag",
         12,
         256,
         0,
         0,
         1024,
         8192,
         0.0f,
         1.0f,
         1.0f,
         1024,
         2,
         0,
         1,
         0.5f,
         0.0f,
         4.0f,
         0xfd27,
         0x00f2,
         0xfff2,
         0x00000000u},
        {"assist steer clamp",
         12,
         256,
         0,
         0,
         1024,
         8192,
         0.0f,
         1.0f,
         1.0f,
         32767,
         0,
         0,
         1,
         0.5f,
         0.0f,
         4.0f,
         0xfd34,
         0x00ff,
         0xffff,
         0x00000000u},
        {"work dot drives cos",
         12,
         4096,
         20,
         0,
         1024,
         8192,
         0.0f,
         1.5f,
         0.8f,
         256,
         0,
         0,
         0,
         0.0f,
         0.75f,
         1.0f,
         0x0bd4,
         0x0fe9,
         0xffe9,
         0x3cce69a0u},
        {"max delta clamp",
         12,
         0,
         0,
         0,
         16384,
         32512,
         0.0f,
         1.5f,
         1.0f,
         256,
         0,
         0,
         0,
         0.0f,
         0.0f,
         1.0f,
         0xc017,
         0x0000,
         0x0000,
         0x00000000u},
        {"angle upper saturation",
         12,
         13296,
         0,
         0,
         32767,
         32512,
         0.0f,
         1.5f,
         1.0f,
         256,
         0,
         0,
         0,
         0.0f,
         0.0f,
         1.0f,
         0xb3eb,
         0x33e4,
         0xfff4,
         0x00000000u},
        {"angle lower saturation",
         12,
         -13296,
         0,
         0,
         -32767,
         -32512,
         0.0f,
         1.5f,
         1.0f,
         256,
         0,
         0,
         0,
         0.0f,
         0.0f,
         1.0f,
         0x4c15,
         0xcc1c,
         0x000c,
         0x00000000u},
        {"grip clamp negative",
         12,
         768,
         50,
         0,
         1024,
         8192,
         0.0f,
         1.0f,
         -1.0f,
         1024,
         0,
         0,
         0,
         0.0f,
         0.0f,
         1.0f,
         0xff5b,
         0x0326,
         0x0026,
         0x00000000u},
        {"grip clamp high",
         12,
         768,
         50,
         0,
         1024,
         8192,
         0.0f,
         1.0f,
         2.0f,
         1024,
         0,
         0,
         0,
         0.0f,
         0.0f,
         1.0f,
         0xff4c,
         0x0317,
         0x0017,
         0x00000000u},
    };
    for (const auto &c : cases)
    {
        Fixture f;
        auto e = f.e(), w = f.w(), p = f.p();
        e.put8(0xd36, c.timer);
        e.put16(0xd46, std::uint16_t(c.d46));
        e.put16(0xd48, std::uint16_t(c.d48));
        e.put16(0xd4a, std::uint16_t(c.d4a));
        e.put16(0x32, std::uint16_t(c.input));
        e.put16(0x202, std::uint16_t(c.pos202));
        e.putf(0xd3c, c.d3c);
        e.putf(0x1c4, c.speed);
        e.putf(0xd38, c.grip);
        e.put16(0x4e, std::uint16_t(c.steer));
        e.put8(0x2f0, c.blocked);
        e.put8(0x283, c.disabled);
        p.putf(0x000, c.p0);
        p.putf(0x130, 1.0f);
        p.putf(0x214, 1.0f);
        p.putf(0x2010, 1.0f);
        p.putf(0x205c, 100.0f);
        p.putf(0x2308, 1.0f);
        p.putf(0x22bc, 0.1f);
        p.putf(0x2354, 0.2f);
        p.putf(0x23a0, 1.0f);
        p.putf(0x23ec, 0.05f);
        p.putf(0xed8, 0.0f);
        p.putf(0xf24, 0.0f);
        p.putf(0x1008, 2.0f);
        p.putf(0x1054, 4.0f);
        p.putf(0x1db0, 0.1f);
        p.putf(0x1e48, 0.7f);
        p.putf(0x1dfc, 0.2f);
        p.putf(0x1e94, 1.4f);
        p.putf(0x1ee0, 0.3f);
        p.putf(0x1f78, 0.9f);
        p.putf(0x1f2c, 0.4f);
        p.putf(0x1fc4, 1.8f);
        w.putf(0x50, c.dot);
        w.putf(0x628, 1.0f);
        const SlipAngleInputs in{c.assist_gate, c.assist_state};
        slip_angle_ctrl(e, w, p, in);
        require(u16(e, 0xd44) == c.exp_d44 && u16(e, 0xd46) == c.exp_d46 && u16(e, 0xd48) == c.exp_d48, c.name);
        require(e.u32(0xd3c) == c.exp_d3c, c.name);
        require(w.u32(0x50) == bits(c.dot) && w.u32(0x628) == 0x3f800000u, "slip work inputs untouched");
    }
}
struct CornerCase
{
    const char *name;
    std::int16_t steer, d44, d32, d46;
    std::uint32_t running;
    float d40;
    std::array<float, 3> velocity;
    float yaw;
    std::array<float, 3> axis;
    float p130, p214;
    std::uint32_t exp_d40, exp_cc, exp_d0, exp_d4, exp_c0, exp_c4, exp_c8;
};
void check_cornering_ctrl()
{
    // 0x4A3950: guard on steer range and running counter, then the A==B and
    // general circular-motion solution for the angle (event+0xD40) and yaw
    // velocity (work+0xD0), matrix push/rotate/multiply/vector/pop sequence.
    static const CornerCase cases[] = {
        {"steer above range",
         16385,
         256,
         512,
         768,
         0x00000064u,
         0.1f,
         {1.0f, 2.0f, 3.0f},
         0.05f,
         {0.0f, 1.0f, 0.0f},
         1.0f,
         1.0f,
         0x3dcccccdu,
         0x00000000u,
         0x00000000u,
         0x00000000u,
         0x00000000u,
         0x00000000u,
         0x00000000u},
        {"steer below range",
         -16385,
         256,
         512,
         768,
         0x00000064u,
         0.1f,
         {1.0f, 2.0f, 3.0f},
         0.05f,
         {0.0f, 1.0f, 0.0f},
         1.0f,
         1.0f,
         0x3dcccccdu,
         0x00000000u,
         0x00000000u,
         0x00000000u,
         0x00000000u,
         0x00000000u,
         0x00000000u},
        {"steer min allowed",
         -16384,
         256,
         512,
         768,
         0x00000064u,
         0.1f,
         {1.0f, 2.0f, 3.0f},
         0.05f,
         {0.0f, 1.0f, 0.0f},
         1.0f,
         1.0f,
         0x3d96cbe0u,
         0x00000000u,
         0x42b91ab3u,
         0x00000000u,
         0xc5988729u,
         0x00000000u,
         0xc5aa1a20u},
        {"steer max allowed",
         16384,
         256,
         512,
         768,
         0x00000064u,
         0.1f,
         {1.0f, 2.0f, 3.0f},
         0.05f,
         {0.0f, 1.0f, 0.0f},
         1.0f,
         1.0f,
         0x3d96cbe0u,
         0x00000000u,
         0x42b91ab3u,
         0x00000000u,
         0xc5988729u,
         0x00000000u,
         0xc5aa1a20u},
        {"not running",
         0,
         256,
         512,
         768,
         0x00000000u,
         0.1f,
         {1.0f, 2.0f, 3.0f},
         0.05f,
         {0.0f, 1.0f, 0.0f},
         1.0f,
         1.0f,
         0x3dcccccdu,
         0x00000000u,
         0x00000000u,
         0x00000000u,
         0x00000000u,
         0x00000000u,
         0x00000000u},
        {"equal angles",
         256,
         0,
         256,
         256,
         0x00000064u,
         0.0245f,
         {1.0f, 2.0f, 3.0f},
         0.25f,
         {0.0f, 1.0f, 0.0f},
         1.0f,
         1.0f,
         0x3cc90fc0u,
         0x00000000u,
         0xc17354a6u,
         0x00000000u,
         0xc59046e4u,
         0x00000000u,
         0xc5b14bbcu},
        {"equal angles nonzero yaw",
         256,
         0,
         256,
         256,
         0x00000064u,
         0.0f,
         {1.0f, 2.0f, 3.0f},
         0.25f,
         {0.0f, 1.0f, 0.0f},
         1.0f,
         1.0f,
         0x3cc90fc0u,
         0x00000000u,
         0xc2cffe8au,
         0x00000000u,
         0xc59046e4u,
         0x00000000u,
         0xc5b14bbcu},
        {"general small steer",
         512,
         256,
         128,
         384,
         0x00000064u,
         0.0f,
         {3.0f, 1.0f, -2.0f},
         0.1f,
         {0.0f, 1.0f, 0.0f},
         1.2f,
         2.0f,
         0x3d16cbe0u,
         0x00000000u,
         0xc30b70e1u,
         0x00000000u,
         0xc5962299u,
         0x00000000u,
         0xc5a62117u},
        {"general large theta1",
         1024,
         512,
         768,
         20480,
         0x00000064u,
         0.2f,
         {-5.0f, 2.0f, 4.0f},
         -0.3f,
         {0.2f, 0.9f, -0.1f},
         0.8f,
         1.5f,
         0xbf3a6b5cu,
         0x00000000u,
         0x45878fa0u,
         0x00000000u,
         0x452b9eadu,
         0xc54f3a62u,
         0xc63e545bu},
        {"general theta0 gt theta1",
         768,
         768,
         1024,
         256,
         0x00000064u,
         -0.5f,
         {2.0f, -2.0f, 1.0f},
         0.4f,
         {0.0f, 0.0f, 1.0f},
         1.5f,
         0.7f,
         0x3daf77f0u,
         0x00000000u,
         0xc5050bb1u,
         0x00000000u,
         0xc54ebcfbu,
         0xc582d40bu,
         0x00000000u},
        {"general negative theta1",
         -512,
         -256,
         -128,
         -384,
         0x00000064u,
         0.3f,
         {1.0f, 0.0f, 0.0f},
         -0.2f,
         {0.0f, 1.0f, 0.0f},
         2.0f,
         1.0f,
         0xbd16cbe0u,
         0x00000000u,
         0x449a1589u,
         0x00000000u,
         0xc494369eu,
         0x00000000u,
         0xc4c07e40u},
        {"general negative steer",
         -256,
         128,
         -64,
         96,
         0x00000064u,
         0.0f,
         {0.5f, 0.5f, 0.5f},
         0.0f,
         {0.3f, 0.4f, 0.5f},
         1.0f,
         3.0f,
         0x3be23200u,
         0x00000000u,
         0xc1c96964u,
         0x00000000u,
         0xc419ffb8u,
         0xc4184646u,
         0xc415a730u},
    };
    static const std::uint32_t initial[16] = {
        0x3dcccccdu, 0x3e4ccccdu, 0x3e99999au, 0x3ecccccdu, 0x3f000000u, 0x3f19999au, 0x3f333333u, 0x3f4ccccdu,
        0x3f666666u, 0x3f800000u, 0x3f8ccccdu, 0x3f99999au, 0x3fa66666u, 0x3fb33333u, 0x3fc00000u, 0x3fcccccdu,
    };
    static const std::uint32_t slot1[16] = {
        0x40bbf9c3u, 0x40c80000u, 0x40d539c3u, 0x40f00000u, 0x41533650u, 0x41640000u, 0x41766491u, 0x418c0000u,
        0x41a437e0u, 0x41b20000u, 0x41c11620u, 0x41dc0000u, 0x41ded496u, 0x41f20000u, 0x42037cfcu, 0x42160000u,
    };
    for (const auto &c : cases)
    {
        Fixture f;
        auto e = f.e(), w = f.w(), p = f.p();
        e.put16(0x4e, std::uint16_t(c.steer));
        e.put16(0xd44, std::uint16_t(c.d44));
        e.put16(0x32, std::uint16_t(c.d32));
        e.put16(0xd46, std::uint16_t(c.d46));
        e.put32(0x1f4, c.running);
        e.putf(0xd40, c.d40);
        w.putf(0x14c, c.velocity[0]);
        w.putf(0x150, c.velocity[1]);
        w.putf(0x154, c.velocity[2]);
        w.putf(0x144, c.yaw);
        w.putf(0x628, c.axis[0]);
        w.putf(0x62c, c.axis[1]);
        w.putf(0x630, c.axis[2]);
        for (std::size_t base : {0x100u, 0x1e0u})
            for (unsigned k = 0; k < 16; ++k)
                w.putf(base + k * 4, 0.25f * float(k + 1));
        p.putf(0x130, c.p130);
        p.putf(0x214, c.p214);
        std::array<std::uint8_t, 64 * 4> arena{};
        {
            Bytes ab{arena.data(), arena.size()};
            for (unsigned k = 0; k < 16; ++k)
                ab.put32(k * 4, initial[k]);
            PcMatrixStack ms{ab, 0, 0, 4};
            cornering_ctrl(e, w, p, ms);
            require(ms.depth == 0 && ms.current_offset == 0, "matrix stack restored");
        }
        Bytes ab{arena.data(), arena.size()};
        for (unsigned k = 0; k < 16; ++k)
            require(ab.u32(k * 4) == initial[k], "current matrix slot unchanged");
        require(e.u32(0xd40) == c.exp_d40, c.name);
        require(w.u32(0xcc) == c.exp_cc && w.u32(0xd0) == c.exp_d0 && w.u32(0xd4) == c.exp_d4, c.name);
        require(w.u32(0xc0) == c.exp_c0 && w.u32(0xc4) == c.exp_c4 && w.u32(0xc8) == c.exp_c8, c.name);
        if (std::strcmp(c.name, "general small steer") == 0)
            for (unsigned k = 0; k < 16; ++k)
                require(ab.u32(64 + k * 4) == slot1[k], "pushed matrix result");
    }
    // Negative zero/edge: steer bounds are inclusive, running is unsigned.
    {
        Fixture f;
        auto e = f.e(), w = f.w(), p = f.p();
        e.put16(0x4e, 0x4000);
        e.put32(0x1f4, 0xffffffffu);
        e.put16(0x32, 0x100);
        e.put16(0xd46, 0x100);
        e.put16(0xd44, 0);
        p.putf(0x130, 1.0f);
        p.putf(0x214, 1.0f);
        std::array<std::uint8_t, 64 * 4> arena{};
        PcMatrixStack ms{Bytes(arena.data(), arena.size()), 0, 0, 4};
        cornering_ctrl(e, w, p, ms);
        require(ms.depth == 0 && ms.current_offset == 0, "inclusive steer bound and unsigned running");
    }
}
} // namespace
int main()
{
    try
    {
        check_rear_grip_curve();
        check_rear_grip_ctrl();
        check_slip_angle_ctrl();
        check_cornering_ctrl();
        std::cout << "drift transitions: " << checks << " checks passed\n";
        return 0;
    }
    catch (const std::exception &ex)
    {
        std::cerr << "FAIL after " << checks << " checks: " << ex.what() << "\n";
        return 1;
    }
}

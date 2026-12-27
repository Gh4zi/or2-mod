#pragma once

#include <cstdint>
#include <cstdlib>

namespace outrun::system {

// Development: OR2_INSTANCE=<n> (1..254) runs copy n of the game on one PC for online tests. Its
// sockets bind to 127.0.0.<n>, so every copy keeps the game's fixed ports and the server sees each
// as its own address; copy 2 and up skip the one-instance check and save to savegame_<n>/.
// Unset or invalid: 0, the normal game.
inline unsigned instance_number(){
    static const unsigned n=[]{
        const char* v=std::getenv("OR2_INSTANCE");
        if(!v||!*v)return 0u;
        const long k=std::strtol(v,nullptr,10);
        return k>=1&&k<=254?unsigned(k):0u;}();
    return n;
}

// The address copy n binds to (network order), 0 (any) for the normal game.
inline std::uint32_t instance_address(){
    const unsigned n=instance_number();
    return n?std::uint32_t(127u|(n<<24)):0u;
}

}

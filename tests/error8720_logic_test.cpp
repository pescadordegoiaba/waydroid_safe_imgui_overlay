#include <cassert>
#include <cstdint>
#include <iostream>

static bool appstate_throws_8720(std::uint8_t state, bool global_error_nonnull) {
    return global_error_nonnull && state == 2;
}
static bool allow_ray(std::uint32_t mode) { return mode == 0u || mode == 2u; }
static bool allow_threshold(std::uint32_t mode) { return mode == 0u || mode == 3u; }

int main() {
    for (unsigned state=0; state<256; ++state) {
        const bool expected=(state==2);
        assert(appstate_throws_8720(static_cast<std::uint8_t>(state),true)==expected);
        assert(!appstate_throws_8720(static_cast<std::uint8_t>(state),false));
    }
    assert(allow_ray(0) && allow_threshold(0));
    assert(!allow_ray(1) && !allow_threshold(1));
    assert(allow_ray(2) && !allow_threshold(2));
    assert(!allow_ray(3) && allow_threshold(3));
    std::cout << "ERROR8720_LOGIC_TEST=PASS\n";
}

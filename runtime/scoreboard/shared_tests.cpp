#include "shared.hpp"
#include <cstdio>
#include <cstdlib>

namespace {
using namespace scoreboard;
constexpr Occupant me{76561198000000001ULL, 10};
constexpr Occupant peer{76561198000000002ULL, 20};
constexpr Occupant other{76561198000000003ULL, 30};
constexpr auto self_only = "{enabled:true,badges:{u76561198000000001:'NL'}}";
constexpr auto with_peer = "{enabled:true,badges:{u76561198000000001:'NL',u76561198000000002:'NL'}}";
constexpr auto off = "{enabled:false}";
int checks{};

void check(bool ok, const char* reason) {
    if (!ok) {
        std::fprintf(stderr, "Shared Features: %s\n", reason);
        std::exit(1);
    }
    ++checks;
}

Occupant lookup(void* context, int index) noexcept {
    if (!context || index < 1 || index > 64) std::abort();
    return (*static_cast<const Markers*>(context))[index];
}
}

int main() {
    SharedBadges badges;
    Markers roster{}, fresh{};
    std::string data;
    auto frame = [&](const char* reason, const char* expected, int self = 1) {
        check(badges.Frame(data, true, self, fresh, &roster, lookup) && data == expected, reason);
        fresh = {};
    };

    roster[1] = me;
    roster[2] = peer;
    roster[64] = other;
    frame("a populated roster alone does not mark peers", self_only);
    fresh[0] = other;
    fresh[1] = me;
    fresh[2] = peer;
    frame("self appears once and adjacent 64-bit accounts stay distinct", with_peer);
    frame("silence did not retain the match", with_peer);
    roster[2] = {};
    frame("a missing remote row leaked a slot badge", self_only);
    roster[2] = peer;
    frame("a temporary roster gap lost a confirmed match", with_peer);
    roster[2].user++;
    fresh[2] = peer;
    frame("a late event marked a reconnected account", self_only);
    roster[2] = peer;
    frame("rejected identity was resurrected", self_only);
    fresh[2] = peer;
    frame("fresh event after reconnect", with_peer);
    roster[2].account = other.account;
    frame("a new account using the same user ID retained the badge", self_only);
    roster[2] = peer;
    fresh[2] = peer;
    frame("fresh identity after replacement", with_peer);
    roster[2] = {};
    roster[64] = peer;
    frame("a different slot inherited the previous slot's badge", self_only);
    fresh[64] = peer;
    frame("the last player slot was dropped or aliased", with_peer);
    roster[1] = {};
    frame("local slot fallback lost a confirmed remote row",
          "{enabled:true,badges:{s1:'NL',u76561198000000002:'NL'}}");
    roster[1] = {me.account, 11};
    frame("changed local connection retained old matches", self_only);

    roster[64] = {};
    fresh[64] = peer;
    frame("unconfirmed positive appeared before roster lookup", self_only);
    roster[64] = peer;
    frame("pending match lost when roster became available", with_peer);
    fresh[64] = peer;
    check(!badges.Frame(data, false, 1, fresh, nullptr, lookup) && data == off,
          "switch off failed to request cleanup or read the roster");
    fresh = {};
    frame("off/on retained stale events", self_only);
    roster[2] = {me.account, peer.user};
    fresh[2] = roster[2];
    frame("duplicate local account emitted twice", self_only);
    for (const Occupant invalid : {Occupant{0, 20}, Occupant{peer.account, 0}, Occupant{peer.account, -1}}) {
        roster[2] = fresh[2] = invalid;
        frame("an incomplete identity created a match", self_only);
    }
    roster[2] = peer;
    roster[64] = {};
    fresh[2] = peer;
    frame("slot 64 as local fallback must not alias slot zero",
          "{enabled:true,badges:{s64:'NL',u76561198000000002:'NL'}}", 64);
    for (const int invalid : {-1, 0, 65}) {
        check(!badges.Frame(data, true, invalid, fresh, nullptr, lookup) && data == off,
              "invalid local slot exposed badges");
    }
    frame("invalid local slot failed to invalidate cached matches", self_only);
    fresh[2] = peer;
    frame("valid lookup failed after invalid input", with_peer);
    check(!badges.Frame(data, true, 1, fresh, &roster, nullptr) && data == off,
          "missing roster provider exposed badges");
    frame("lookup failure retained old matches", self_only);
    std::printf("Passed %d native Shared Features checks\n", checks);
}

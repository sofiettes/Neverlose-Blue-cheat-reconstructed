#include "shared.hpp"

namespace scoreboard {
bool SharedBadges::Frame(std::string& data, bool enabled, int self, const Markers& fresh,
                         void* context, Lookup lookup) {
    if (!enabled || !ValidSlot(self) || !lookup) {
        known_ = {};
        local_ = {};
        data = "{enabled:false}";
        return false;
    }

    const Occupant me = lookup(context, self);
    if (me && local_ && me != local_) known_ = {};
    if (me) local_ = me;
    data = "{enabled:true,badges:{";
    data += me ? "u" + std::to_string(me.account) : "s" + std::to_string(self);
    data += ":'NL'";
    known_[self] = {};
    for (int slot = 1; slot <= 64; ++slot) {
        if (slot == self) continue;
        auto& marked = known_[slot];
        if (!marked && !fresh[slot]) continue;
        const auto current = lookup(context, slot);
        // A temporary roster lookup failure is not proof of a disconnect.
        // Retain the identity but hide the badge until it matches again.
        if (!current) {
            if (fresh[slot]) marked = fresh[slot];
            continue;
        }
        if (fresh[slot] == current) marked = current;
        if (marked != current || current.account == me.account) {
            marked = {};
            continue;
        }
        data += ",u";
        data += std::to_string(current.account);
        data += ":'NL'";
    }
    data += "}}";
    return true;
}
}

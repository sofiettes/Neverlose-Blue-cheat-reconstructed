#include "fc/resolver_studio.hpp"
#include "resolver_image.hpp"

#include <algorithm>
#include <numeric>
#include <string>

namespace fc {
namespace {
using namespace resolver_image;
using I = std::int32_t;
using Ref = ResolverStudioIndex;

I integer(View v, std::size_t offset) {
    return std::bit_cast<I>(get(v, offset));
}

float scalar(View v, std::size_t offset) {
    return std::bit_cast<float>(get(v, offset));
}

Word table(View h, Word count_field, Word stride, Word limit = 0x7FFF) {
    const auto count = get(h, count_field);
    if (count > limit)
        throw std::out_of_range("resolver studio table count");
    if (count)
        require_size(h, get(h, count_field + 4), count * stride);
    return count;
}

std::string name(View h, Word row, Word field) {
    const auto relative = integer(h, row + field);
    const auto start = row + relative;
    require_size(h, start, 1);
    std::string result;
    for (auto c : h.subspan(start)) {
        const auto v = std::to_integer<unsigned char>(c);
        if (!v)
            return result;
        result += static_cast<char>(v >= 'A' && v <= 'Z' ? v + 32 : v);
    }
    throw std::invalid_argument("unterminated resolver studio name");
}

void append(View root, View v, Word group, Word count_field, Word stride, Word field,
            std::vector<I>& map, std::vector<Ref>& master) {
    const auto n = table(v, count_field, stride);
    const auto prior = master.size();
    const auto rows = get(v, count_field + 4);
    for (Word i = 0; i < n; ++i) {
        std::size_t index = 0;
        if (prior) {
            const auto key = name(v, rows + i * stride, field);
            const auto first = get(root, count_field + 4);
            while (index < prior && key != name(root, first + static_cast<Word>(index) * stride, field))
                ++index;
        }
        // Only earlier groups participate in the lookup. Distinct local
        // clips with a shared name stay distinct within this group.
        if (index == prior) {
            index = master.size();
            master.push_back({group, static_cast<I>(i)});
        }
        map.push_back(static_cast<I>(index));
    }
}
} // namespace

ResolverStudioStorage::ResolverStudioStorage(View root, View included) : included_(!included.empty()) {
    if (root.empty() && !included_)
        return;
    if (get(root, 0x150) > 1 || (included_ && (get(root, 0x150) != 1 || get(included, 0x150) != 0)))
        throw std::invalid_argument("expected legacy resolver model layout");
    const auto count = table(root, 0x9C, 216, 128);
    std::vector<std::string> names;
    for (Word i = 0; i < count; ++i) {
        const auto row = get(root, 0xA0) + 216 * i;
        const I parent = integer(root, row + 4);
        if (parent < -1 || parent >= static_cast<I>(i))
            throw std::invalid_argument("invalid player bone order");
        parents_.push_back(parent);
        flags_.push_back(get(root, row + 0xA0));
        if (included_)
            names.push_back(name(root, row, 0));
    }
    for (Word group = 0; group <= static_cast<Word>(included_); ++group) {
        const View h = group ? included : root;
        auto& t = tables_[group];
        append(root, h, group, 0xBC, 212, 4, t.sequences, sequences_);
        append(root, h, group, 0xB4, 100, 4, t.clips, clips_);
        append(root, h, group, 0x12C, 20, 0, t.poses, poses_);
        t.bones.resize(count, -1);
        if (!group) {
            std::iota(t.bones.begin(), t.bones.end(), 0);
            t.masters = t.bones;
        } else {
            // 1001C2E7 writes every forward entry. 1001C2F4 overwrites
            // the inverse entry for each subsequent matching local bone.
            const auto children = table(h, 0x9C, 216, 128);
            t.masters.resize(children, -1);
            for (Word i = 0; i < children; ++i) {
                const auto row = get(h, 0xA0) + 216 * i;
                const auto it = std::find(names.begin(), names.end(), name(h, row, 0));
                if (it == names.end())
                    continue;
                I j = static_cast<I>(it - names.begin());
                t.masters[i] = j;
                t.bones[j] = static_cast<I>(i);
                const Word usage = (flags_[j] | get(h, row + 0xA0)) & 0xFFF00;
                while (j != -1 && flags_[j] != usage) {
                    flags_[j] |= usage;
                    j = parents_[j];
                }
            }
        }
        local_[group] = t.bones;
        master_[group] = t.masters;
        groups_[group] = {h, t.sequences, t.clips, t.poses};
    }
    for (Word i = 0; i < sequences_.size(); ++i) {
        const auto ref = sequences_[i];
        const auto h = groups_[ref.group].studio;
        if (get(h, get(h, 0xC0) + ref.index * 212 + 12) & 8)
            autoplay_.push_back(static_cast<std::uint16_t>(i));
    }
}

ResolverMatrixModel ResolverStudioStorage::view(bool triangular) const {
    ResolverStudioModel out{groups_[0].studio};
    if (included_)
        out = {out.studio, groups_, sequences_, clips_, poses_};
    return {out, flags_, parents_, local_, triangular, master_};
}

Word run_resolver_matrix_jobs(Image owner, View record, Image actor, const ResolverMatrixScene& scene) {
    auto m = scene.player.view(scene.triangular);
    const auto queue = resolver_matrix_jobs(owner);
    Word completed = 0;
    for (Word i = 0; i < queue.count; ++i) {
        const auto slot = queue.slots[i];
        require_size(owner, jobs[slot], 0xFC);
        const auto job = owner.subspan(jobs[slot], 0xFC);
        const auto token = get(actor, 0x2950);
        prepare_resolver_matrix_job(job, get(owner, 0), token);
        if (!token || m.model.studio.empty() || (get(m.model.studio, 0x150) && m.model.groups.empty()))
            continue;
        const auto mask = get(job, 0x2C);
        ResolverIKContext ik{mask};
        std::array<std::array<float, 3>, 128> p{};
        std::array<std::array<float, 4>, 128> q{};
        std::array<float, 4> controllers{};
        require_size(actor, 0xA54, sizeof(controllers));
        require_size(actor, 0xA6C, sizeof(p));
        require_size(actor, 0x1670, sizeof(q));
        std::memcpy(controllers.data(), actor.data() + 0xA54, sizeof(controllers));
        std::memcpy(p.data(), actor.data() + 0xA6C, sizeof(p));
        std::memcpy(q.data(), actor.data() + 0x1670, sizeof(q));
        const ResolverBonePose pose{p, q};
        require_size(record, 0xB0, 13 * 0x38);
        const ResolverMatrixAnimation animation{
            integer(actor, 0x28C0),  scalar(actor, 0xA14), record.subspan(0xB0, 13 * 0x38),
            scene.player.autoplay(), controllers,          get(actor, 0x2670) ? &ik : nullptr};
        ResolverMergeCache cache{};
        auto active = m;
        if (resolver_matrix_merge_available(actor, scene.entities, scene.weapon, scene.world_model)) {
            if (!scene.secondary)
                throw std::invalid_argument("missing merged resolver model");
            const auto secondary = scene.secondary->view(scene.triangular);
            cache = build_resolver_merge_cache(m, secondary);
            active = cache.primary(m);
            animate_resolver_merged_bones_ordinary(job, active, animation, cache.view(secondary), pose);
        } else
            animate_resolver_bones_ordinary(job, active, animation, pose);
        if (animation.ik)
            solve_resolver_ik_ordinary(ik, active, pose, job);
        store(actor, 0xA6C, p.data(), sizeof(p));
        store(actor, 0x1670, q.data(), sizeof(q));
        require_size(owner, banks[slot], 0x1800);
        build_resolver_matrices_ordinary(job, active, pose, owner.subspan(banks[slot], 0x1800));

        ResolverMatrixCache fields{scalar(actor, 0x2928), get(actor, 0x26AC), get(actor, 0x26B0),
                                   get(actor, 0x2690)};
        finish_resolver_matrix_job(job, fields, scene.counter);
        put(actor, 0x2928, std::bit_cast<Word>(fields.time));
        put(actor, 0x26AC, fields.readable);
        put(actor, 0x26B0, fields.writable);
        put(actor, 0x2690, fields.counter);
        ++completed;
    }
    if (get(owner, jobs[0] + 0x1C) && !scene.actor_bank.empty()) {
        const auto bytes = get(m.model.studio, 0x9C) * 48;
        require_size(owner, banks[0], bytes);
        store(scene.actor_bank, 0, owner.data() + banks[0], bytes);
    }
    return completed;
}

} // namespace fc

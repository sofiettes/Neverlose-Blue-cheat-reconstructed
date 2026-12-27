#include "fc/resolver_ik.hpp"
#include "resolver_image.hpp"
#include "resolver_studio_math.hpp"

#include <algorithm>
#include <limits>

namespace fc {
namespace {
using namespace resolver_image;
using namespace resolver_studio_math;
using Bones = std::array<Word, 3>;
using Model = ResolverMatrixModel;
using Pose = ResolverBonePose;
using Index = std::int32_t;

struct Frame {
    Vec p{};
    Quat q{0, 0, 0, 1};
};

template <class T> T read(View v, std::size_t offset) {
    require_size(v, offset, sizeof(T));
    T r;
    std::memcpy(&r, v.data() + offset, sizeof(T));
    return r;
}

template <std::size_t N> using F = std::array<float, N>;

template <std::size_t N> F<N> add(F<N> a, const F<N>& b) {
    for (std::size_t i = 0; i < N; ++i)
        a[i] += b[i];
    return a;
}

template <std::size_t N> F<N> mul(F<N> a, float s) {
    for (auto& f : a)
        f *= s;
    return a;
}

template <std::size_t N> float dot(const F<N>& a, const F<N>& b) {
    float x = 0;
    for (std::size_t i = 0; i < N; ++i)
        x += a[i] * b[i];
    return x;
}

Vec sub(Vec a, Vec b) {
    return add(a, mul(b, -1));
}

float length(Vec v) {
    return std::sqrt(dot(v, v));
}

Vec unit(Vec v) {
    return mul(v, 1.0f / (length(v) + std::numeric_limits<float>::epsilon()));
}

Vec cross(Vec a, Vec b) {
    return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
}

Vec mix(Vec a, Vec b, float t) {
    return add(mul(a, 1 - t), mul(b, t));
}

Quat normal(Quat q) {
    const float d = std::sqrt(dot(q, q));
    return d == 0 ? q : mul(q, 1.0f / d);
}

Vec position(const Matrix& m) {
    return {m[0][3], m[1][3], m[2][3]};
}

Frame extract(const Matrix& m) {
    return {position(m), matrix_rotation(m)};
}

void check(const Model& m, Pose pose, Word b) {
    if (b >= m.parents.size() || b >= pose.positions.size() || b >= pose.rotations.size())
        throw std::out_of_range("resolver IK link outside pose");
}

// 107DA110 caches a matrix for each parent before concatenating the
// child's unnormalized rotation. Preserve those matrices across chains.
struct World {
    const Model& model;
    Pose pose;
    Matrix root = studio_root({}, {});
    std::array<Matrix, 128> rows{};
    std::array<bool, 128> built{};

    Matrix& at(Index bone, Word depth = 0) {
        if (bone == -1)
            return root;
        if (depth >= rows.size())
            throw std::invalid_argument("resolver cyclic bone hierarchy");
        check(model, pose, bone);
        const auto i = static_cast<Word>(bone);
        if (i >= rows.size())
            throw std::out_of_range("resolver IK link outside matrix bank");
        if (!built[i]) {
            const auto& parent = at(model.parents[i], depth + 1);
            rows[i] = studio_concat(parent, studio_transform(pose.positions[i], pose.rotations[i]));
            built[i] = true;
        }
        return rows[i];
    }
};

void align_axis(Matrix& m, Vec axis) {
    const Vec x = unit(axis), y = unit(cross({m[0][2], m[1][2], m[2][2]}, x)), z = cross(x, y);
    for (Word j = 0; j < 3; ++j) {
        m[j][0] = x[j];
        m[j][1] = y[j];
        m[j][2] = z[j];
    }
}

// 107E7560 and 107E7780. A supplied lock guide bypasses the initial
// straight-limb rejection. Reach is clamped before solving the triangle.
bool reposition(Matrix& a, Matrix& b, Matrix& c, Vec target, Vec middle, Vec bend) {
    const Vec origin = position(a), first = sub(position(b), origin), full = sub(position(c), origin);
    const float l = length(first), r = length(sub(position(c), position(b))), d = length(full);
    const double limit = (l + r) * 0.9998;
    if (dot(bend, bend) <= 0) {
        if (d > limit || d <= 0 || l <= 0 || r <= 0)
            return false;
        bend = unit(sub(first, mul(full, l / d)));
        middle = position(b);
    }
    Vec q = sub(target, origin);
    const float distance = length(q), shortest = std::min(l, r);
    const Vec guide = add(sub(middle, origin), mul(bend, 100 * std::max(distance - shortest, l + r)));
    const float low = static_cast<float>(std::max(std::abs(l - r) * 1.15, shortest * 0.15));
    if (distance > limit)
        q = mul(unit(q), static_cast<float>(limit));
    // ECX at 107E7AC7 is the tip's byte offset saved at 107E77DC.
    if (length(q) < low)
        q = mul(unit(full), low);
    // 107E73A0 uses exact division here. Axis realignment later uses
    // epsilon. The length is taken after projection into this basis.
    if (length(q) <= 0)
        return false;
    const Vec x = mul(q, 1 / length(q));
    const Vec transverse = sub(guide, mul(x, dot(x, guide)));
    if (length(transverse) <= 0)
        return false;
    const Vec y = mul(transverse, 1 / length(transverse));
    const float reach = length({dot(x, q), dot(y, q), dot(cross(x, y), q)});
    if (reach <= 0)
        return false;
    const float along = ((l * l - r * r) / reach + reach) * 0.5f;
    if (along <= reach - r || along >= l || along < -l)
        return false;
    const Vec offset = add(mul(x, along), mul(y, std::sqrt(l * l - along * along)));
    align_axis(a, offset);
    align_axis(b, sub(q, offset));
    for (Word j = 0; j < 3; ++j) {
        b[j][3] = origin[j] + offset[j];
        c[j][3] = origin[j] + q[j];
    }
    return true;
}

void solve(World& world, Bones bones, Frame goal, const ResolverIKLock* lock) {
    const auto pose = world.pose;
    for (Word i : bones)
        check(world.model, pose, i);
    const auto [base, mid, tip] = bones;
    auto& c = world.at(tip);
    auto& b = world.at(mid);
    auto& a = world.at(base);
    if (lock)
        goal.p = mix(position(c), goal.p, lock->position_weight);
    if (!reposition(a, b, c, goal.p, lock ? lock->middle : Vec{}, lock ? lock->bend : Vec{}) && !lock)
        return;
    c = studio_transform(position(c), goal.q);
    // 107EC905..CA07 and 107EC13E..C255. Convert the solved matrices
    // to local space in tip-to-base order, retaining the solved basis.
    const auto save = [&](Word i, const Matrix& child) {
        const auto& parent = world.at(world.model.parents[i]);
        const auto local = extract(studio_concat(inverse(parent), child));
        pose.positions[i] = local.p;
        pose.rotations[i] = local.q;
    };
    const Quat local = pose.rotations[tip];
    save(tip, c);
    if (lock)
        pose.rotations[tip] = slerp(pose.rotations[tip], local, lock->local_rotation_weight);
    save(mid, b);
    save(base, a);
}

std::size_t links(View v, Word chain) {
    if (chain >= get(v, 0x11C))
        throw std::out_of_range("resolver IK chain missing");
    const std::size_t row = get(v, 0x120) + 16u * chain;
    if (get(v, row + 8) != 3)
        throw std::invalid_argument("resolver IK link count");
    return row + get(v, row + 12);
}

Bones indices(View v, std::size_t pos) {
    return {get(v, pos), get(v, pos + 28), get(v, pos + 56)};
}

bool enabled(const Model& m, Word index, Word mask) {
    if (index >= m.flags.size())
        throw std::out_of_range("resolver IK bone flags missing");
    return (m.flags[index] & mask) != 0;
}

// 107E8060 -> 107E1780: one-frame self errors in the player aim clips.
// Offsets address run headers relative to the error, not the rule or clip.
Frame error_frame(View v, std::size_t rule) {
    const auto displacement = get(v, rule + 0x3C);
    if (!displacement)
        throw std::invalid_argument("resolver IK self error missing");
    const auto err = rule + displacement;
    const auto channel = [&](Word i) {
        const auto delta = read<std::uint16_t>(v, err + 24 + i * 2);
        if (!delta)
            return 0.0f;
        const auto p = err + delta;
        if (read<std::uint16_t>(v, p) != 0x0101)
            throw std::invalid_argument("expected single-frame resolver IK error");
        return read<float>(v, err + i * 4) * read<std::int16_t>(v, p + 2);
    };
    return {{channel(0), channel(1), channel(2)}, euler({channel(3), channel(4), channel(5)})};
}
} // namespace

void adjust_resolver_chain_ordinary(Image bank, Bones bones, Vec target) {
    std::array<Matrix, 3> rows;
    for (Word i = 0; i < 3; ++i) {
        if (bones[i] >= 128)
            throw std::out_of_range("resolver chain outside matrix bank");
        rows[i] = read<Matrix>(bank, bones[i] * 48);
    }
    if (!reposition(rows[0], rows[1], rows[2], target, {}, {}))
        return;
    for (Word i = 0; i < 3; ++i)
        store(bank, bones[i] * 48, &rows[i], sizeof(Matrix));
}

ResolverSequenceLocks capture_resolver_locks(const Model& m, Pose pose, const ResolverStudioRef& seq,
                                             Word mask) {
    ResolverSequenceLocks locks;
    const auto v = seq.studio;
    const auto count = get(v, seq.offset + 0xA4);
    if (!count)
        return locks;
    World world{m, pose};
    const std::size_t table = seq.offset + get(v, seq.offset + 0xA8);
    for (Word i = 0; i < count; ++i) {
        const auto row = table + 32u * i;
        const auto link = links(m.model.studio, get(v, row));
        const auto b = indices(m.model.studio, link);
        if (!enabled(m, b[2], mask))
            continue;
        const Frame tip = extract(world.at(b[2]));
        const Vec dir = read<Vec>(m.model.studio, link + 4);
        Vec bend{};
        if (dot(dir, dir) > 0) {
            const auto& base = world.at(b[0]);
            for (Word j = 0; j < 3; ++j)
                bend[j] = base[j][1] * dir[1] + base[j][0] * dir[0] + base[j][2] * dir[2];
        }
        // 107E9748 clears each record. Capture writes +70 but leaves +80 zero.
        locks.push_back({b,
                         tip.p,
                         {},
                         bend,
                         tip.q,
                         read<float>(v, row + 4),
                         read<float>(v, row + 8),
                         get(v, row + 12)});
    }
    return locks;
}

void restore_resolver_locks(const Model& m, Pose pose, const ResolverSequenceLocks& locks) {
    if (locks.empty())
        return;
    World world{m, pose};
    for (const auto& lock : locks)
        solve(world, lock.bones, {lock.position, lock.rotation}, &lock);
}

void add_resolver_ik_rules(ResolverIKContext& context, const Model& m, ResolverStudioPose parameters,
                           Index sequence, float cycle, float weight, float time) {
    if (!get(m.model.studio, 0x11C))
        return;
    const auto seq = resolver_sequence_ordinary(m.model, sequence);
    const Word count = get(seq.studio, seq.offset + 0x90);
    if (!count)
        return;
    const auto flags = get(seq.studio, seq.offset + 12);
    if (flags & 0x100) {
        const float phase = time * resolver_sequence_rate_ordinary(m.model, sequence, parameters);
        cycle = phase - std::trunc(phase);
    } else if (cycle < 0 || cycle >= 1) {
        cycle = flags & 1 ? cycle - std::floor(cycle) : std::clamp(cycle, 0.0f, 0.9999f);
    }
    const auto clips = resolver_sequence_blend_ordinary(m.model, sequence, parameters);
    for (Word i = 0; i < count; ++i) {
        ResolverIKRule entry{};
        float sum = 0;
        std::array<float, 4> envelope{};
        for (const auto& clip : clips) {
            if (clip.weight == 0)
                continue;
            const auto v = clip.studio;
            const std::size_t base = clip.offset;
            if (i >= get(v, base + 0x3C))
                continue;
            const auto row = base + get(v, base + 0x40) + 0x98u * i;
            const Word type = get(v, row + 4);
            if (type != 1 && type != 4)
                throw std::invalid_argument("unexpected player IK type");
            entry.release = type == 4;
            entry.chain = get(v, row + 8);
            entry.relative_bone = read<Index>(v, row + 12);
            envelope = add(envelope, mul(read<Quat>(v, row + 0x4C), clip.weight));
            if (type == 1) {
                Frame error = error_frame(v, row);
                error.q = align(entry.rotation, error.q);
                entry.rotation = add(entry.rotation, mul(error.q, clip.weight));
                entry.offset = add(entry.offset, mul(error.p, clip.weight));
            }
            sum += clip.weight;
        }
        if (sum <= 0.0001f)
            continue;
        const auto [start, peak, tail, end] = envelope;
        if (cycle < start || cycle >= end)
            continue;
        float amount = 1;
        if (cycle < peak)
            amount = (cycle - start) / (peak - start);
        else if (cycle >= tail)
            amount = 1 - (cycle - tail) / (end - tail);
        amount = 3 * amount * amount - 2 * amount * amount * amount;
        if (amount <= 0.001f)
            continue;
        entry.weight = std::clamp(weight, 0.0f, 1.0f) * amount;
        if (!entry.release && entry.relative_bone != -1) {
            entry.relative_bone = m.master_bone(seq.group, entry.relative_bone);
            if (entry.relative_bone == -1)
                continue;
        }
        const auto tip = get(m.model.studio, links(m.model.studio, entry.chain) + 56);
        if (!enabled(m, tip, context.mask) ||
            (entry.relative_bone >= 0 && !enabled(m, entry.relative_bone, context.mask)))
            continue;
        entry.rotation = normal(entry.rotation);
        if (entry.weight > 0.999) {
            std::erase_if(context.rules, [&](const auto& r) { return r.chain == entry.chain; });
            if (entry.release)
                continue;
        }
        context.rules.push_back(entry);
    }
}

void solve_resolver_ik_ordinary(const ResolverIKContext& context, const Model& m, Pose pose, View job) {
    if (context.rules.empty())
        return;
    World world{m, pose, studio_root(read<Vec>(job, 4), read<Vec>(job, 0x10))};
    const auto v = m.model.studio;
    const auto count = get(v, 0x11C);
    if (count > 128)
        throw std::out_of_range("resolver IK chain count");

    // All targets use the input pose, even for a hand relative to a
    // different chain that will itself be solved in the second loop.
    struct Request {
        Bones bones;
        Frame target;
    };

    std::vector<Request> requests;
    for (Word i = 0; i < count; ++i) {
        const auto b = indices(v, links(v, i));
        if (!enabled(m, b[2], context.mask))
            continue;
        const Frame current = extract(world.at(b[2]));
        Frame goal = current;
        float active = 0;
        for (const auto& r : context.rules) {
            if (r.chain != i)
                continue;
            Frame target = current;
            if (!r.release) {
                target = extract(
                    studio_concat(world.at(r.relative_bone), studio_transform(r.offset, r.rotation)));
                active = (1 - r.weight) * active + r.weight;
            }
            goal.p = mix(goal.p, target.p, r.weight);
            goal.q = slerp(goal.q, target.q, r.weight);
        }
        if (active > 0)
            requests.push_back({b, goal});
    }
    for (const auto& r : requests)
        solve(world, r.bones, r.target, nullptr);
}

} // namespace fc

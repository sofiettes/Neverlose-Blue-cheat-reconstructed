// Standalone Win32 menu test. Native operations are replaced with test doubles.
#include "auto_throw_controls.cpp"
#include <array>
#include <cstdio>
#include <cstdlib>

namespace {
using namespace nl_supertoss;
using nl_menu::Node;
int checks{}, live{}, fail_after = -1, draws{};
bool dragging{}, eager{};
int requested_damage = 30, requested_radius = 120;

void check(bool ok, const char* message) {
    if (!ok) {
        std::fprintf(stderr, "%s\n", message);
        std::exit(1);
    }
    ++checks;
}

struct Parent {
    Node group{};
    std::array<Node*, 4> rows{};
    Parent() {
        group.children_begin = group.children_end = rows.data();
        group.children_capacity = rows.data() + rows.size();
    }
};

void append(Node& owner, Node& row, uint32_t hash) {
    check(owner.children_end < owner.children_capacity, "fixture overflow");
    row.hash = hash;
    row.parent = &owner;
    *owner.children_end++ = &row;
}
void* __cdecl allocate(size_t size) {
    if (!fail_after) return nullptr;
    if (fail_after > 0) --fail_after;
    ++live;
    return std::calloc(1, size);
}
void __cdecl release(void* object) { --live; std::free(object); }
bool __fastcall yes(Node*, void*) { return true; }
bool __fastcall no(Node*, void*) { return false; }

Node* add_options(Node* toggle) {
    auto* options = &(new Parent)->group;
    std::memcpy(reinterpret_cast<nl_controls::Bool*>(toggle)->bytes + 0x78, &options, sizeof(options));
    return options;
}
nl_controls::Bool* __fastcall make_bool(nl_controls::Bool* self, void*, nl_controls::BoolArguments args) {
    auto* parent = args.parent;
    auto* row = reinterpret_cast<Node*>(self);
    check(!args.default_value, "switch must default off");
    if (args.label == Title) {
        check(parent->hash == 0xB1411E07u && args.tooltip == Tip, "wrong target card or tooltip");
        if (eager) add_options(row);
    } else {
        check(args.label == Seed && parent->hash == Title, "unexpected seed");
        parent = add_options(parent);
    }
    append(*parent, *row, args.label);
    return self;
}
void __fastcall free_bool(nl_controls::Bool* self, void*) {
    auto* row = reinterpret_cast<Node*>(self);
    check(!row->parent, "destroyed attached switch");
    if (auto* options = nl_controls::ChildContainer(row)) {
        check(nl_menu::ChildCount(options) == 0, "orphaned option");
        delete reinterpret_cast<Parent*>(options);
    }
}
Node* __fastcall make_row(Node* row, void*, uint32_t hash, Node* parent, int column) {
    check(column == -1 && parent && parent->hash != 0xB1411E07u, "inline slider");
    append(*parent, *row, hash);
    return row;
}
void __fastcall free_row(Node* row, void*) { check(!row->parent, "orphaned slider"); }
bool edit(const char* label, int* value, int lo, int hi, const char* format, int flags) {
    ++draws;
    const bool he = !std::strcmp(label, "HE damage##AutoThrow");
    check((he || !std::strcmp(label, "Fire radius##AutoThrow")) &&
          !lo && hi == (he ? 100 : 175) && !flags && !std::strcmp(format, he ? "%d" : "%d u"),
          "wrong slider bounds, label or unit");
    const int next = he ? requested_damage : requested_radius;
    if (next == *value) return false;
    *value = next;
    return true;
}
bool mouse(int button) { check(!button, "wrong button"); return dragging; }
bool invoke(Node* row, unsigned offset) {
    auto* table = reinterpret_cast<uintptr_t*>(row->vtable);
    return reinterpret_cast<nl_menu::RenderFn>(table[offset / sizeof(uintptr_t)])(row, nullptr);
}
bool visible(Node* row) { return invoke(row, 0x24); }
bool draw(Node* row) { return invoke(row, 0x14); }

struct Fixture {
    std::array<uintptr_t, 0x48 / 4> bool_table{}, group_table{};
    std::array<uintptr_t, nl_menu::VtableEntries + 1> row_table{};
    Parent root, misc, main, card;
    Node original{};
    Fixture() {
        bool_table[0x10 / 4] = reinterpret_cast<uintptr_t>(&no);
        bool_table[0x44 / 4] = reinterpret_cast<uintptr_t>(&yes);
        group_table[0x10 / 4] = reinterpret_cast<uintptr_t>(&yes);
        group_table[0x44 / 4] = reinterpret_cast<uintptr_t>(&no);
        nl_controls::NativeRuntime() = {&allocate, &release,
            reinterpret_cast<nl_controls::ConstructBoolFn>(&make_bool),
            reinterpret_cast<nl_controls::DestroyBoolFn>(&free_bool),
            reinterpret_cast<uintptr_t>(bool_table.data())};
        auto& menu = nl_menu::NativeRuntime();
        menu.allocate = &allocate;
        menu.free = &release;
        menu.construct_group = reinterpret_cast<nl_menu::ConstructGroupFn>(&make_row);
        menu.destroy = reinterpret_cast<nl_menu::DestroyFn>(&free_row);
        menu.generic_vtable = reinterpret_cast<uintptr_t>(row_table.data() + 1);
        root.group.vtable = nl_menu::SidebarVtable;
        card.group.vtable = reinterpret_cast<uintptr_t>(group_table.data());
        append(root.group, misc.group, 0xC9B375F9u);
        append(misc.group, main.group, 0x7C9A7F6Au);
        append(main.group, card.group, 0xB1411E07u);
        append(card.group, original, 71);
    }
    void clean() {
        check(nl_menu::ChildCount(&card.group) == 1 && card.rows[0] == &original &&
              original.parent == &card.group && live == 0, "menu leak or mutation of adjacent controls");
    }
};
}

int main() {
    Fixture fixture, temporary;
    AutoThrowControls controls, other;
    auto* root = &fixture.root.group;
    auto& ui = preferences();
    ui.slider = &edit;
    ui.mouse_down = &mouse;
    wchar_t directory[MAX_PATH]{};
    check(GetTempPathW(MAX_PATH, directory) && GetTempFileNameW(directory, L"atc", 0, ui.file),
          "isolated settings path unavailable");
    check(!controls.Register(nullptr) && !controls.Read(root).enabled, "null registration");
    check(!std::strcmp(controls.Text(Title), "Auto Throw") &&
          !std::strcmp(controls.Text(Damage), "HE damage") && !std::strcmp(controls.Text(Radius), "Fire radius") &&
          std::strstr(controls.Text(Tip), "pin manually") && std::strstr(controls.Text(Tip), "0") &&
          !controls.Text(0), "menu localization");
    for (int i = 0; i < 4; ++i) {
        fail_after = i;
        check(!controls.Register(root), "partial menu registered");
        fixture.clean();
    }
    fail_after = -1;
    check(controls.Register(root) && controls.Register(root) && !other.Register(root), "ownership failure");
    auto* toggle = nl_menu::FindChild(&fixture.card.group, Title);
    auto* group = nl_controls::ChildContainer(toggle);
    auto* he = nl_menu::FindChild(group, Damage);
    auto* fire = nl_menu::FindChild(group, Radius);
    check(nl_menu::ChildCount(&fixture.card.group) == 2 && nl_menu::ChildCount(group) == 2 &&
          he && fire && group->children_begin[0] == he && group->children_begin[1] == fire,
          "missing or misplaced options");
    const auto initial = controls.Read(root);
    check(!initial.enabled && initial.damage == 30 && initial.radius == 120, "unexpected defaults");
    check(!visible(he) && !visible(fire) && !draw(he) && !draw(fire) && !draws, "disabled gear visible");
    auto* bytes = reinterpret_cast<nl_controls::Bool*>(toggle)->bytes;
    bytes[0xBC] = 1;
    check(visible(he) && visible(fire) && controls.Read(root).enabled, "enabled gear missing");
    dragging = true;
    requested_damage = 0;
    check(draw(he) && ui.pending && controls.Read(root).damage == 0 && controls.Read(root).radius == 120,
          "damage zero did not apply independently");
    eager = true;
    check(controls.Register(&temporary.root.group), "eager profile options failed");
    auto* alternate = nl_controls::ChildContainer(nl_menu::FindChild(&temporary.card.group, Title));
    check(!visible(nl_menu::FindChild(alternate, Damage)) && visible(he), "profile switch leaked");
    controls.Destroy(&temporary.root.group);
    check(ui.pending, "temporary sidebar flushed the active drag");
    dragging = false;
    check(!draw(he) && !ui.pending, "release did not flush slider");
    requested_radius = 175;
    dragging = true;
    check(draw(fire) && ui.pending && controls.Read(root).radius == 175, "radius limit lost");
    bytes[0xBE] = 1;
    check(!visible(he) && !visible(fire) && !ui.pending && !controls.Read(root).enabled,
          "override did not hide both sliders and save the pending change");
    ui.loaded = false;
    ui.Load();
    check(controls.Read(root).damage == 0 && controls.Read(root).radius == 175, "disabled save failed");
    bytes[0xBE] = 0;
    requested_damage = 100;
    requested_radius = 0;
    check(draw(he) && draw(fire) && ui.pending, "pending slider values missing");
    controls.Destroy(root);
    controls.Destroy(root);
    fixture.clean();
    check(!ui.pending && !controls.Read(root).enabled, "teardown failed");
    ui.loaded = false;
    ui.Load();
    check(ui.damage == 100 && ui.radius == 0, "teardown failed to save both slider endpoints");
    check(WritePrivateProfileStringW(Section, L"HEDamage", L"-1", ui.file) &&
          WritePrivateProfileStringW(Section, L"FireRadius", L"176", ui.file), "bad test profile");
    ui.loaded = false;
    ui.Load();
    check(ui.damage == 30 && ui.radius == 120, "invalid preferences replaced defaults");
    check(DeleteFileW(ui.file) != 0, "temporary settings cleanup failed");
    std::printf("Passed %d native Auto Throw menu checks\n", checks);
}

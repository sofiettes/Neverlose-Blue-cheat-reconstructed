// Standalone x86 test translation unit. All native calls use local test doubles.
#include "menu.cpp"
#include <array>
#include <cstdio>
#include <cstdlib>

namespace {
using namespace scoreboard;
using nl_menu::Node;
int checks{}, live{}, fail_after = -1;
bool held{}, edit_tint{};
int requested = 50;

void check(bool ok, const char* reason) {
    if (!ok) {
        std::fprintf(stderr, "%s\n", reason);
        std::exit(1);
    }
    ++checks;
}

bool __fastcall yes(Node*, void*) { return true; }
bool __fastcall no(Node*, void*) { return false; }
struct Parent {
    Node group{};
    std::array<Node*, 6> rows{};
    Parent() {
        group.children_begin = group.children_end = rows.data();
        group.children_capacity = rows.data() + rows.size();
    }
};
void append(Node& parent, Node& item, uint32_t hash) {
    check(parent.children_end < parent.children_capacity, "fixture overflow");
    item.parent = &parent;
    item.hash = hash;
    *parent.children_end++ = &item;
}
void* __cdecl allocate(size_t size) {
    if (!fail_after) return nullptr;
    if (fail_after > 0) --fail_after;
    ++live;
    return std::calloc(1, size);
}
void __cdecl release(void* object) { --live; std::free(object); }
nl_controls::Bool* __fastcall make_bool(nl_controls::Bool* self, void*, nl_controls::BoolArguments args) {
    auto* entry = reinterpret_cast<Node*>(self);
    auto* parent = args.parent;
    if (args.label == Title) {
        check(parent->hash == Group && !args.default_value && args.tooltip == Tip, "wrong main switch");
    } else {
        check(parent->hash == Title && args.label == Seed && !args.default_value && !args.tooltip,
              "unexpected options switch");
        auto* options = nl_controls::ChildContainer(parent);
        if (!options) {
            options = &(new Parent)->group;
            std::memcpy(reinterpret_cast<nl_controls::Bool*>(parent)->bytes + 0x78, &options, sizeof(options));
        }
        parent = options;
    }
    append(*parent, *entry, args.label);
    self->bytes[0xBC] = static_cast<unsigned char>(args.default_value);
    return self;
}
void __fastcall free_bool(nl_controls::Bool* self, void*) {
    auto* node = reinterpret_cast<Node*>(self);
    check(!node->parent, "destroyed native child before detaching");
    auto* options = nl_controls::ChildContainer(node);
    if (options) {
        check(nl_menu::ChildCount(options) == 0, "orphaned option");
        delete reinterpret_cast<Parent*>(options);
    }
}
Node* __fastcall make_row(Node* row, void*, uint32_t hash, Node* parent, int column) {
    check(column == -1 && parent && parent->hash != Group, "custom option in root group");
    append(*parent, *row, hash);
    return row;
}
void __fastcall free_row(Node* row, void*) { check(!row->parent, "orphaned row"); }
bool expanded{}, inside{};
unsigned row_count{}, marked{};
char preview[32]{};
const char* pick{};
bool begin_select(const char* label, const char* text, int flags) {
    check(!inside && !flags && !std::strcmp(label, "Show##ScoreboardEquipment"), "unexpected combo");
    strcpy_s(preview, text);
    row_count = marked = 0;
    inside = expanded;
    return expanded;
}
bool select_item(const char* name, bool selected, int flags, nl_imgui::Vec2 size, const char* icon) {
    check(inside && flags == 1 && !size.x && !size.y && !icon, "selection should keep the native popup open");
    check(row_count <= std::size(choices) &&
          !std::strcmp(name, row_count ? choices[row_count - 1].label : "All"), "wrong item order");
    if (selected) marked |= row_count ? choices[row_count - 1].bit : 128u;
    ++row_count;
    if (!pick || std::strcmp(name, pick)) return false;
    pick = nullptr;
    return true;
}
void end_select() {
    check(inside && row_count == std::size(choices) + 1, "unbalanced or incomplete combo");
    inside = false;
}
bool edit_scale(const char* label, int* value, int lo, int hi, const char* fmt, int flags) {
    check(std::strstr(label, "Scale") && lo == 10 && hi == 100 &&
          !std::strcmp(fmt, "%d%%") && !flags, "wrong slider bounds");
    const bool changed = *value != requested;
    *value = requested;
    return changed;
}
int visible_color_labels{};
void label_color() { ++visible_color_labels; }
bool edit_color(const char* label, float* value, int flags) {
    check(!std::strcmp(label, "Color##ScoreboardEquipment") && visible_color_labels == 1,
          "swatch must have a single separate label and retain the saved widget ID");
    check(flags == ((1 << 5) | (1 << 7) | (1 << 16)), "swatch should open a picker without inline RGBA inputs");
    visible_color_labels = 0;
    if (!edit_tint) return false;
    value[0] = 0.1f;
    value[1] = 0.5f;
    value[2] = 1.f;
    value[3] = 0.8f;
    return true;
}
bool dragging(int button) { check(button == 0, "unexpected button"); return held; }
bool draw(Node* row) {
    const auto* table = reinterpret_cast<uintptr_t*>(row->vtable);
    return reinterpret_cast<nl_menu::RenderFn>(table[0x14 / sizeof(uintptr_t)])(row, nullptr);
}
struct Fixture {
    std::array<uintptr_t, 0x48 / 4> bool_table{}, group_table{};
    std::array<uintptr_t, nl_menu::VtableEntries + 1> row_table{};
    Parent root, category, section, card;
    Node original{};
    Fixture() {
        group_table[0x10 / 4] = reinterpret_cast<uintptr_t>(&yes);
        group_table[0x44 / 4] = reinterpret_cast<uintptr_t>(&no);
        bool_table[0x10 / 4] = reinterpret_cast<uintptr_t>(&no);
        bool_table[0x44 / 4] = reinterpret_cast<uintptr_t>(&yes);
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
        append(root.group, category.group, Category);
        append(category.group, section.group, Section);
        append(section.group, card.group, Group);
        append(card.group, original, 71);
    }
    void clean() {
        check(nl_menu::ChildCount(&card.group) == 1 && card.rows[0] == &original &&
              original.parent == &card.group && live == 0, "leak or mutation of adjacent controls");
    }
};
} // namespace

int main() {
    Fixture fixture;
    Controls controls;
    auto* root = &fixture.root.group;
    auto& ui = appearance();
    ui.begin_combo = &begin_select;
    ui.end_combo = &end_select;
    ui.selectable = &select_item;
    ui.slider = &edit_scale;
    ui.label = &label_color;
    ui.color = &edit_color;
    ui.mouse_down = &dragging;
    for (const float dpi : {0.75f, 1.f, 1.25f, 1.5f, 2.f}) {
        const auto gap = swatch_gap(245.f*dpi, 31.f*dpi, 20.f*dpi, 4.f*dpi);
        check(std::abs(31.f*dpi + gap + 20.f*dpi - 245.f*dpi) < 0.01f, "swatch is off the control edge");
        check(swatch_gap(50.f*dpi, 31.f*dpi, 20.f*dpi, 4.f*dpi) == 4.f*dpi, "swatch overlapped label");
    }
    check(!std::strcmp(Controls::Text(Show), "Show"), "missing Show label");
    wchar_t directory[MAX_PATH]{};
    check(GetTempPathW(MAX_PATH, directory) && GetTempFileNameW(directory, L"scb", 0, ui.file),
          "isolated test settings unavailable");
    check(!controls.Register(nullptr) && !controls.Read(root).enabled, "invalid registration");
    for (int i = 0; i < 5; ++i) {
        fail_after = i;
        check(!controls.Register(root), "partial registration succeeded");
        fixture.clean();
    }
    fail_after = -1;
    check(controls.Register(root) && controls.Register(root), "failed valid registration");
    Controls other;
    check(!other.Register(root), "adopted another owner's controls");
    auto* setting = nl_menu::FindChild(&fixture.card.group, Title);
    auto* options = nl_controls::ChildContainer(setting);
    check(nl_menu::ChildCount(&fixture.card.group) == 2 && nl_menu::ChildCount(options) == 3 &&
          options->children_begin[0]->hash == Show && options->children_begin[1]->hash == Scale &&
          options->children_begin[2]->hash == Tint && !nl_menu::FindChild(options, Seed),
          "wrong number of native options");
    const auto initial = controls.Read(root);
    check(!initial.enabled && !initial.shared && initial.show == AllItems && initial.scale == 50 &&
          initial.rgba[0] == 255 && initial.rgba[3] == 140, "wrong defaults");
    reinterpret_cast<nl_controls::Bool*>(setting)->bytes[0xBC] = 1;
    auto* show = nl_menu::FindChild(options, Show);
    check(!draw(show) && !inside && !row_count && !std::strcmp(preview, "All"), "closed Show menu");
    expanded = true;
    held = true;
    auto choose = [&](const char* name, unsigned expected, const char* summary) {
        pick = name;
        const auto before = controls.Read(root).show;
        check(draw(show) == (before != expected) && !pick && !inside && !ui.pending, "selection not saved");
        const auto current = controls.Read(root);
        check(current.enabled && current.show == expected && current.scale == 50, "wrong selected categories");
        check(!draw(show) && !std::strcmp(preview, summary) && marked == (expected == AllItems ? 128u : expected),
              "preview or selection highlights out of sync");
    };
    choose("All", AllItems, "All");
    for (const auto& choice : choices) {
        choose(choice.label, choice.bit, choice.label);
        choose(choice.label, AllItems, "All");
    }
    choose("Primary", Primary, "Primary");
    choose("Pistol", Primary | Pistol, "2 selected");
    choose("Grenades", Primary | Pistol | Grenades, "3 selected");
    choose("All", AllItems, "All");
    choose("Grenades", Grenades, "Grenades");
    choose("Primary", Primary | Grenades, "2 selected");
    expanded = false;
    check(!draw(show) && !inside && !row_count && !std::strcmp(preview, "2 selected"), "collapsed summary");
    auto* scale = nl_menu::FindChild(options, Scale);
    auto* color = nl_menu::FindChild(options, Tint);
    held = true;
    requested = 76;
    check(draw(scale) && ui.pending == scale && controls.Read(root).scale == 76, "drag failed");
    held = false;
    check(!draw(scale) && !ui.pending, "drag did not save");
    held = edit_tint = true;
    check(draw(color) && ui.pending == color, "color update failed");
    controls.Destroy(root);
    controls.Destroy(root);
    check(!ui.pending, "teardown lost the last color");
    fixture.clean();
    ui.loaded = false;
    ui.show = AllItems;
    ui.scale = 50;
    ui.tint = 0u;
    check(controls.Register(root), "reload failed");
    const auto saved = controls.Read(root);
    check(!saved.enabled && saved.show == (Primary | Grenades) && saved.scale == 76 && saved.rgba[0] == 26 &&
          saved.rgba[1] == 128 && saved.rgba[2] == 255 && saved.rgba[3] == 204, "persistence failed");
    controls.Destroy(root);
    fixture.clean();
    check(WritePrivateProfileStringW(SectionName, L"Show", nullptr, ui.file), "could not restore legacy settings");
    ui.loaded = false;
    ui.Load();
    check(ui.show == AllItems && ui.scale == 76 && ui.tint == 0x1a80ffccu, "older appearance lost");
    check(WritePrivateProfileStringW(SectionName, L"Scale", L"100", ui.file) &&
          WritePrivateProfileStringW(SectionName, L"RGBA", L"FFFFFF8C", ui.file), "legacy fixture failed");
    ui.loaded = false;
    ui.Load();
    check(ui.show == AllItems && ui.scale == 100 && ui.tint == 0xffffff8cu, "legacy maximum scale lost");
    check(WritePrivateProfileStringW(SectionName, L"Show", L"999", ui.file) &&
          WritePrivateProfileStringW(SectionName, L"Scale", L"123", ui.file) &&
          WritePrivateProfileStringW(SectionName, L"RGBA", L"- bad -", ui.file), "bad test data");
    ui.loaded = false;
    ui.Load();
    check(ui.show == AllItems && ui.scale == 50 && ui.tint == 0xffffff8cu, "malformed settings loaded");
    check(DeleteFileW(ui.file) != 0, "cannot release test data");
    check(!Controls::Text(0) && !std::strcmp(Controls::Text(Title), "Scoreboard Equipment"),
          "title lookup failed");
    // A native checkbox already present on a hidden card belongs to the host.
    nl_controls::Bool shared{};
    auto* row = reinterpret_cast<Node*>(&shared);
    row->vtable = nl_controls::NativeRuntime().bool_vtable;
    append(fixture.card.group, *row, 0x498BC79Bu);
    shared.bytes[0xBC] = 1;
    const auto snapshot = shared;
    check(controls.Register(root), "registration with Shared Features failed");
    check(controls.Read(root).shared && !controls.Read(root).enabled,
          "shared badges required equipment or an open menu");
    auto* equipment = reinterpret_cast<nl_controls::Bool*>(nl_menu::FindChild(&fixture.card.group, Title));
    equipment->bytes[0xBC] = 1;
    shared.bytes[0xBC] = 0;
    check(!controls.Read(root).shared && controls.Read(root).enabled, "equipment forced sharing on");
    shared.bytes[0xBE] = 1;
    shared.bytes[0xBD] = 1;
    check(controls.Read(root).shared && shared.bytes[0xBC] == 0, "true override changed saved sharing");
    shared.bytes[0xBC] = 1;
    shared.bytes[0xBD] = 0;
    check(!controls.Read(root).shared, "false override ignored");
    shared.bytes[0xBE] = 0;
    check(controls.Read(root).shared, "saved sharing did not return");
    controls.Destroy(root);
    check(!controls.Read(root).shared && !std::memcmp(&shared, &snapshot, sizeof(shared)) &&
          nl_menu::ChildCount(&fixture.card.group) == 2 && fixture.card.rows[1] == row && live == 0,
          "teardown damaged the host checkbox or retained its value");
    row->vtable = nl_menu::GenericVtable;
    check(controls.Register(root) && !controls.Read(root).shared, "untyped label treated as a switch");
    controls.Destroy(root);
    nl_menu::RemoveChild(&fixture.card.group, row);
    fixture.clean();
    std::printf("Passed %d native Scoreboard Equipment menu checks\n", checks);
}

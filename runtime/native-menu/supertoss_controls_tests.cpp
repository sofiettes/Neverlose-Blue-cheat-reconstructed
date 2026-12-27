// The playable host owns this global class name.
class neverlose;
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include "supertoss_controls.hpp"
#include "fc/straight_throw.hpp"
#include "strength_ui.hpp"
#include <array>
#include <cmath>
#include <cstdlib>
#include <iostream>
#include <stdexcept>

namespace {
using nl_supertoss::SuperTossControls;
namespace strength = nl_supertoss::correction;
int checks{};
int allocations{}, destructions{}, frees{};
bool fail_allocation{}, skip_registration{};
nl_menu::Node* expected_container{};
bool eager_options{}, options_disabled{}, fail_row{};
int created_options{};
struct TestOptions {
    nl_menu::Node group{};
    std::array<nl_menu::Node*,4> rows{};
    TestOptions() {
        group.children_begin = group.children_end = rows.data();
        group.children_capacity = rows.data() + rows.size();
        ++created_options;
    }
};
nl_menu::Node* add_options(nl_menu::Node* owner) {
    auto* storage = new TestOptions;
    auto* options = &storage->group;
    std::memcpy(reinterpret_cast<nl_controls::Bool*>(owner)->bytes + 0x78, &options, sizeof(options));
    return options;
}
bool dragging{};
int requested = 100, draws{};

void check(bool value, const char* message) {
    ++checks;
    if (!value) throw std::runtime_error(message);
}
bool __fastcall group(nl_menu::Node*, void*) { return true; }
bool __fastcall not_group(nl_menu::Node*, void*) { return false; }
bool __fastcall has_options(nl_menu::Node*, void*) { return !options_disabled; }
bool drag(int) { return dragging; }
bool edit(const char* label, int* value, int lo, int hi, const char* format, int flags) {
    ++draws;
    check(std::strstr(label, "Correction strength") && lo == 0 && hi == 100 &&
          !std::strcmp(format, "%d%%") && !flags, "wrong slider format");
    if (*value == requested) return false;
    *value = requested;
    return true;
}
void* __cdecl allocate(size_t size) {
    if (fail_allocation) return nullptr;
    ++allocations;
    return std::calloc(1, size);
}
void __cdecl release(void* memory) {
    ++frees;
    std::free(memory);
}
nl_controls::Bool* __fastcall construct(nl_controls::Bool* self, void*, nl_controls::BoolArguments arguments) {
    auto* node = reinterpret_cast<nl_menu::Node*>(self);
    node->hash = arguments.label;
    const bool main = node->hash == SuperTossControls::LabelHash;
    node->parent = arguments.parent;
    if (main) {
        check(arguments.parent && arguments.parent->hash == SuperTossControls::MovementHash,
              "native toggle was outside Movement");
        if (eager_options) add_options(node);
    } else {
        check(arguments.parent && arguments.parent->hash == SuperTossControls::LabelHash,
              "typed option was not registered under SuperToss");
        auto* options = nl_controls::ChildContainer(arguments.parent);
        if (!options) options = add_options(arguments.parent);
        node->parent = options;
    }
    self->bytes[0xBC] = static_cast<unsigned char>(arguments.default_value);
    check(arguments.default_value == 0 &&
          arguments.tooltip == (main ? SuperTossControls::TooltipHash : 0u),
          "incorrect native default or tooltip");
    for (auto item : arguments.visibility_callable) check(item == 0, "unexpected custom visibility callback");
    for (auto item : arguments.change_callable) check(item == 0, "unexpected custom change callback");
    if (!skip_registration) *node->parent->children_end++ = node;
    return self;
}
void __fastcall destroy(nl_controls::Bool* self, void*) {
    ++destructions;
    auto* node = reinterpret_cast<nl_menu::Node*>(self);
    check(!node->parent, "native bool destroyed before detaching its parent");
    nl_menu::Node* options{};
    std::memcpy(&options, self->bytes + 0x78, sizeof(options));
    if (options) {
        check(nl_menu::ChildCount(options) == 0, "native options destroyed before child cleanup");
        delete reinterpret_cast<TestOptions*>(options);
    }
    check(!expected_container || !nl_menu::Contains(expected_container, node),
          "native parent retains a destroyed bool");
}

nl_menu::Node* __fastcall construct_row(nl_menu::Node* row, void*, uint32_t hash,
                                         nl_menu::Node* parent, int column) {
    check(column == -1 && parent && hash == SuperTossControls::StrengthHash, "bad slider registration");
    check(parent->hash != SuperTossControls::MovementHash, "slider was placed in Movement");
    if (fail_row) return row;
    row->hash = hash;
    row->parent = parent;
    *parent->children_end++ = row;
    return row;
}
void __fastcall destroy_row(nl_menu::Node* row, void*) {
    check(row && !row->parent, "slider still attached");
    ++destructions;
}
struct RuntimeFixture {
    nl_controls::Runtime saved = nl_controls::NativeRuntime();
    nl_menu::Runtime menu_saved = nl_menu::NativeRuntime();
    std::array<uintptr_t, 0xB0 / 4> bool_table{};
    std::array<uintptr_t, nl_menu::VtableEntries + 1> row_table{};
    RuntimeFixture() {
        auto& api = nl_controls::NativeRuntime();
        api.allocate = &allocate;
        api.free = &release;
        // __fastcall's unused EDX argument adapts the existing __thiscall ABI.
        api.construct = reinterpret_cast<nl_controls::ConstructBoolFn>(&construct);
        api.destroy = reinterpret_cast<nl_controls::DestroyBoolFn>(&destroy);
        bool_table[0x10 / 4] = reinterpret_cast<uintptr_t>(&not_group);
        bool_table[0x44 / 4] = reinterpret_cast<uintptr_t>(&has_options);
        api.bool_vtable = reinterpret_cast<uintptr_t>(bool_table.data());
        auto& menu = nl_menu::NativeRuntime();
        menu.allocate = &allocate;
        menu.free = &release;
        menu.construct_group = reinterpret_cast<nl_menu::ConstructGroupFn>(&construct_row);
        menu.destroy = reinterpret_cast<nl_menu::DestroyFn>(&destroy_row);
        menu.generic_vtable = reinterpret_cast<uintptr_t>(row_table.data() + 1);
        auto& ui = strength::Menu();
        ui.loaded = true;
        ui.slider = &edit;
        ui.mouse_down = &drag;
    }
    ~RuntimeFixture() { nl_controls::NativeRuntime() = saved; nl_menu::NativeRuntime() = menu_saved; }
};

struct Tree {
    nl_menu::Node root{}, miscellaneous{}, main{}, movement{}, bunny{}, quick_stop{};
    std::array<nl_menu::Node*, 8> root_children{}, miscellaneous_children{}, main_children{}, movement_children{};
    std::array<uintptr_t, 0x48 / 4> group_table{};
    template<size_t N> static void children(nl_menu::Node& node, std::array<nl_menu::Node*, N>& buffer) {
        node.children_begin = node.children_end = buffer.data();
        node.children_capacity = buffer.data() + N;
    }
    static void append(nl_menu::Node& parent, nl_menu::Node& node, uint32_t hash) {
        node.hash = hash;
        node.parent = &parent;
        *parent.children_end++ = &node;
    }
    Tree() {
        root.vtable = nl_menu::SidebarVtable;
        group_table[0x10 / 4] = reinterpret_cast<uintptr_t>(&group);
        group_table[0x44 / 4] = reinterpret_cast<uintptr_t>(&not_group);
        movement.vtable = reinterpret_cast<uintptr_t>(group_table.data());
        children(root, root_children);
        children(miscellaneous, miscellaneous_children);
        children(main, main_children);
        children(movement, movement_children);
        append(root, miscellaneous, SuperTossControls::MiscellaneousHash);
        append(miscellaneous, main, SuperTossControls::MainHash);
        append(main, movement, SuperTossControls::MovementHash);
        append(movement, bunny, 0xC32687E5);
        append(movement, quick_stop, 0x57EA25B5);
    }
    nl_controls::Bool* setting() {
        return reinterpret_cast<nl_controls::Bool*>(nl_menu::FindChild(&movement, SuperTossControls::LabelHash));
    }
    void unchanged() {
        check(nl_menu::ChildCount(&movement) == 2, "unrelated movement items changed");
        check(movement.children_begin[0] == &bunny && movement.children_begin[1] == &quick_stop,
              "movement order changed");
        check(bunny.parent == &movement && quick_stop.parent == &movement, "existing child ownership changed");
    }
};

void lifetime() {
    Tree live, temporary;
    SuperTossControls controls;
    check(!controls.Enabled(&live.root) && !controls.Enabled(nullptr), "unregistered sidebar enabled SuperToss");
    check(controls.Register(&live.root), "live sidebar registration failed");
    auto* setting = live.setting();
    check(setting && !controls.Enabled(&live.root), "SuperToss did not default off");
    check(nl_menu::ChildCount(&live.movement) == 3 && live.movement.children_begin[2] == reinterpret_cast<nl_menu::Node*>(setting),
          "native setting was not appended");
    check(controls.Register(&live.root) && live.setting() == setting && nl_menu::ChildCount(&live.movement) == 3,
          "repeated registration created duplicate settings");

    setting->bytes[0xBC] = 1;
    check(controls.Enabled(&live.root), "stored native value was ignored");
    check(controls.Register(&temporary.root) && !controls.Enabled(&temporary.root), "temporary config inherited live value");
    temporary.setting()->bytes[0xBC] = 1;
    setting->bytes[0xBC] = 0;
    check(!controls.Enabled(&live.root) && controls.Enabled(&temporary.root), "native sidebars share a bool");
    setting->bytes[0xBE] = 1;
    setting->bytes[0xBD] = 1;
    check(controls.Enabled(&live.root), "native override value was ignored");
    check(!controls.OverriddenOff(&live.root), "positive override blocked Auto Throw");
    setting->bytes[0xBD] = 0;
    check(controls.OverriddenOff(&live.root) && !controls.OverriddenOff(&temporary.root),
          "helper exclusion did not follow the active sidebar");
    setting->bytes[0xBE] = 0;
    check(!controls.OverriddenOff(&live.root), "normal off switch blocked Auto Throw");
    check(!controls.Enabled(&live.root), "expired native override leaked");

    expected_container = &temporary.movement;
    controls.Destroy(&temporary.root);
    temporary.unchanged();
    check(!controls.Enabled(&temporary.root) && !controls.Enabled(&live.root), "temporary teardown changed published state");
    expected_container = &live.movement;
    controls.Destroy(&live.root);
    controls.Destroy(&live.root);
    controls.Destroy(nullptr);
    live.unchanged();
    check(!controls.Enabled(&live.root), "destroyed live sidebar retained state");
    check(controls.Register(&live.root) && !controls.Enabled(&live.root), "reused sidebar inherited stale state");
    controls.Destroy(&live.root);
    expected_container = nullptr;
}

void invalid_and_rollback() {
    Tree tree;
    SuperTossControls controls, other;
    check(!controls.Register(nullptr), "accepted missing sidebar");
    tree.root.vtable = 0;
    check(!controls.Register(&tree.root), "accepted wrong sidebar type");
    tree.root.vtable = nl_menu::SidebarVtable;
    tree.movement.hash = 0;
    check(!controls.Register(&tree.root), "accepted missing Movement group");
    tree.movement.hash = SuperTossControls::MovementHash;
    tree.movement.parent = &tree.root;
    check(!controls.Register(&tree.root), "accepted wrong Movement ownership");
    tree.movement.parent = &tree.main;

    fail_allocation = true;
    check(!controls.Register(&tree.root), "native allocation failure succeeded");
    fail_allocation = false;
    tree.unchanged();
    skip_registration = true;
    expected_container = &tree.movement;
    const int old_destructions = destructions;
    check(!controls.Register(&tree.root), "unregistered native bool succeeded");
    check(destructions == old_destructions + 1, "failed native bool leaked");
    skip_registration = false;
    tree.unchanged();

    check(controls.Register(&tree.root), "registration did not recover after failure");
    auto* setting = tree.setting();
    setting->bytes[0xBC] = 1;
    check(!other.Register(&tree.root) && !other.Enabled(&tree.root), "second owner adopted an existing native setting");
    other.Destroy(&tree.root);
    check(tree.setting() == setting && controls.Enabled(&tree.root), "second owner destroyed another owner's native setting");
    controls.Destroy(&tree.root);
    tree.unchanged();
    expected_container = nullptr;
}

nl_menu::Node* option(Tree& tree) {
    auto* owner = reinterpret_cast<nl_menu::Node*>(tree.setting());
    return nl_menu::FindChild(nl_controls::ChildContainer(owner), SuperTossControls::StrengthHash);
}
bool visible(nl_menu::Node* row) {
    auto fn = reinterpret_cast<nl_menu::RenderFn>(reinterpret_cast<uintptr_t*>(row->vtable)[0x24 / 4]);
    return fn(row, nullptr);
}
bool draw(nl_menu::Node* row) {
    auto fn = reinterpret_cast<nl_menu::RenderFn>(reinterpret_cast<uintptr_t*>(row->vtable)[0x14 / 4]);
    return fn(row, nullptr);
}
void slider_lifetime() {
    auto& ui = strength::Menu();
    wchar_t directory[MAX_PATH]{};
    check(GetTempPathW(MAX_PATH, directory) && GetTempFileNameW(directory, L"stc", 0, ui.file),
          "temporary settings path unavailable");
    for (const bool eager : {false,true}) {
        Tree tree;
        SuperTossControls controls;
        eager_options = eager;
        ui.loaded = false;
        int previous = created_options;
        check(controls.Register(&tree.root), "strength menu failed");
        auto* toggle = tree.setting();
        auto* group = nl_controls::ChildContainer(reinterpret_cast<nl_menu::Node*>(toggle));
        auto* row = option(tree);
        check(created_options == previous + 1 && group && row && row->parent == group &&
              nl_menu::ChildCount(group) == 1, "native gear group missing or contains an extra control");
        check(nl_menu::ChildCount(&tree.movement) == 3 &&
              !nl_menu::FindChild(&tree.movement, SuperTossControls::StrengthHash),
              "sibling control leaked into Movement");
        check(controls.Register(&tree.root) && option(tree) == row && nl_menu::ChildCount(group) == 1,
              "duplicate registration added an option");
        const int before = draws;
        check(!visible(row) && !draw(row) && draws == before, "disabled slider rendered");
        toggle->bytes[0xBC] = 1;
        check(visible(row) && draws == before, "checking gear visibility drew the slider");
        requested = strength::Get();
        check(!draw(row) && draws == before + 1, "options renderer did not draw the native slider");
        auto reload = [&] {
            strength::Set(0);
            ui.loaded = false;
            ui.Load();
            check(strength::Get() == requested, "slider reload failed");
        };
        dragging = true;
        requested = eager ? 50 : 95;
        check(draw(row) && strength::Get() == requested && ui.pending == row, "drag not applied");
        dragging = false;
        check(!draw(row) && !ui.pending, "slider edit never persisted");
        reload();
        dragging = true;
        requested = eager ? 35 : 75;
        check(draw(row) && ui.pending == row, "second drag did not queue save");
        toggle->bytes[0xBD] = 0;
        toggle->bytes[0xBE] = 1;
        check(!visible(row) && !ui.pending && !draw(row), "helper override left an active slider");
        reload();
        toggle->bytes[0xBE] = 0;
        check(visible(row) && !draw(row), "reopening the options lost the saved value");
        requested = eager ? 0 : 100;
        check(draw(row) && ui.pending == row, "slider endpoint not applied");
        toggle->bytes[0xBC] = 0;
        check(!visible(row) && !ui.pending, "toggle did not flush pending slider edit");
        reload();
        toggle->bytes[0xBC] = 1;
        requested = eager ? 80 : 30;
        check(draw(row) && ui.pending == row, "last drag did not queue save");
        Tree temp;
        check(controls.Register(&temp.root) && option(temp) != row && !visible(option(temp)),
              "temporary config inherited gear state");
        controls.Destroy(&temp.root);
        check(ui.pending == row && visible(row), "temporary config affected live drag");
        controls.Destroy(&tree.root);
        check(!ui.pending, "menu teardown lost outstanding change");
        dragging = false;
        reload();
        tree.unchanged();
    }
    eager_options = false;
    for (const bool unsupported : {false, true}) {
        Tree tree;
        SuperTossControls controls;
        options_disabled = unsupported;
        fail_row = !unsupported;
        check(controls.Register(&tree.root) && tree.setting() && !option(tree) &&
              nl_menu::ChildCount(&tree.movement) == 3, "failed option left a fake gear or inline slider");
        controls.Destroy(&tree.root);
        tree.unchanged();
        options_disabled = fail_row = false;
    }
    check(WritePrivateProfileStringW(L"SuperToss", L"CorrectionPercent", L"invalid", ui.file) != 0,
          "failed to set invalid fixture value");
    ui.loaded = false;
    ui.Load();
    check(strength::Get() == 100, "malformed value did not restore full correction");
    check(DeleteFileW(ui.file) != 0, "temporary profile still in use");
    ui.file[0] = 0;
}

void real_solver() {
    Tree tree;
    SuperTossControls controls;
    check(controls.Register(&tree.root), "solver menu registration failed");
    fc::StraightThrowInput input{};
    input.alive = input.holding_grenade = true;
    input.strength = 1;
    input.throw_velocity = 750;
    input.velocity = {0, 150, 0};
    input.camera = {7, 45, -1};
    auto release = [&]() -> std::optional<fc::StraightThrowResult> {
        if (!controls.Enabled(&tree.root)) return std::nullopt;
        return fc::calculate_straight_throw(input);
    };
    check(!release(), "default-off menu ran the release solver");
    tree.setting()->bytes[0xBC] = 1;
    auto result = release();
    check(result && std::abs(result->command.yaw + 16.363198) < 0.0001 && result->override_view == input.camera,
          "native bool did not gate the real release solver");
    input.velocity = {};
    result = release();
    check(result && result->command == input.command, "stationary lineup changed");
    tree.setting()->bytes[0xBC] = 0;
    check(!release(), "disabled native bool left release solver enabled");
    controls.Destroy(&tree.root);
    tree.unchanged();
}
}

int main() {
    try {
        RuntimeFixture runtime;
        lifetime();
        invalid_and_rollback();
        slider_lifetime();
        real_solver();
        check(allocations == destructions && allocations == frees, "native bool allocation leak");
        check(std::strcmp(SuperTossControls::Text(SuperTossControls::LabelHash), "SuperToss") == 0,
              "wrong menu label");
        check(SuperTossControls::Text(SuperTossControls::TooltipHash) && !SuperTossControls::Text(0),
              "localization intercepted unrelated text");
        std::cout << "Passed " << checks << " native menu checks\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}

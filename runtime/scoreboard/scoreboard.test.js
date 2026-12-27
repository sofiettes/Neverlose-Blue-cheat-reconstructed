"use strict";
const test = require("node:test");
const assert = require("node:assert/strict");
const fs = require("node:fs");
const path = require("node:path");
const vm = require("node:vm");
const source = fs.readFileSync(path.join(__dirname, "scoreboard.js"), "utf8");
const prefix = "nl_scoreboard_equipment_";

function fixture() {
    const ids = ["0", "76561198000000001", "76561198000000002", "76561198000000003"];
    const calls = { created: 0, deleted: 0, styled: 0, moved: 0 };
    const pending = [];
    const xml = [];
    function row(index) {
        const owner = { m_xuid: ids[index] };
        const name = { GetParent: () => owner };
        const children = [{id: "nvl_ak47"}, {id: "friendIcon"}];
        return {
            id: "id-sb-name__nameicons", owner, children,
            GetParent: () => name,
            Children: () => children.slice(),
            FindChild: id => children.find(item => item.id === id),
            weapons: () => children.slice(2).map(item => item.id.slice(prefix.length)),
            style: weapon => children.find(item => item.id === prefix + weapon).style,
            BCreateChildren(markup) {
                xml.push(markup);
                const id = markup.match(/^<ItemImage id="([^"]+)"/)[1];
                assert.equal(this.FindChild(id), undefined);
                ++calls.created;
                const icon = {
                    id,
                    style: new Proxy({}, {
                        set(target, property, value) {
                            ++calls.styled;
                            target[property] = value;
                            return true;
                        }
                    }),
                    DeleteAsync(delay) {
                        assert.equal(delay, 0);
                        ++calls.deleted;
                        pending.push(() => children.splice(children.indexOf(icon), 1));
                    }
                };
                children.push(icon);
            },
            MoveChildBefore(icon, before) {
                assert.ok(children.includes(icon) && children.includes(before));
                children.splice(children.indexOf(icon), 1);
                children.splice(children.indexOf(before), 0, icon);
                ++calls.moved;
            }
        };
    }
    const rows = [row(1), row(2), row(3)];
    const board = {
        FindChildrenWithClassTraverse(name) {
            assert.equal(name, "spectator-hidden");
            return rows.concat({ id: "other-row" });
        }
    };
    const hud = { FindChild: key => key === "ScoreboardContainer" ? board : null };
    const context = { FindChild: key => key === "Hud" ? hud : null };
    const globals = {
        $: { GetContextPanel: () => context },
        GameStateAPI: {
            GetPlayerXuidStringFromEntIndex: index => ids[index]
        }
    };
    const update = vm.runInNewContext(source, globals);
    const data = {
        enabled: true, color: "ffffff", scale: 50, alpha: 0.75,
        players: [
            { index: 1, weapons: ["armor", "awp"], active: "awp" },
            { index: 2, weapons: ["flashbang"], active: "flashbang" },
            { index: 3, weapons: ["defuser", "glock", "ak47"], active: "glock" }
        ]
    };
    const flush = () => pending.splice(0).forEach(f => f());
    function paint(value = data) {
        assert.equal(update(value), true);
        flush();
        return rows.map(p => p.weapons());
    }
    return { rows, row, calls, xml, ids, globals, board, hud, data, update, paint, flush };
}

if (process.env.SCOREBOARD_FRAME_TEST) test("native categories refresh all players and clear on disable", () => {
    const f = fixture();
    const exe = process.env.SCOREBOARD_FRAME_TEST;
    const lines = require("node:child_process").execFileSync(exe, ["--frames"], {encoding:"utf8"})
        .trim().split(/\r?\n/);
    assert.equal(lines.length, 12);
    for (const line of lines) assert.doesNotMatch(line, /\b(?:team|local):/);
    const [defaults, primary, pistol, grenades, zeus, bomb, armor, kit, mixed, none, all, disabled] = lines;
    const context = vm.createContext(f.globals);
    const run = text => {
        vm.runInContext(text.replace("RENDERER_EXPRESSION", () => source), context);
        f.flush();
        return f.rows.map(panel => panel.weapons());
    };
    const original = f.globals.$.GetContextPanel;
    f.globals.$.GetContextPanel = () => null;
    run(defaults);
    assert.equal(f.calls.created, 0);
    f.globals.$.GetContextPanel = original;
    const full = [
        ["m4a1_silencer", "ak47", "hegrenade", "defuser", "armor_helmet"],
        ["revolver", "usp_silencer", "armor"],
        ["awp", "glock", "taser", "c4", "flashbang"]
    ];
    assert.deepEqual(run(defaults), full);
    assert.equal(f.rows[0].style("ak47")["ui-scale"], "50%");
    assert.equal(f.rows[0].style("m4a1_silencer").opacity, 140/255);
    assert.deepEqual(run(primary), [["m4a1_silencer", "ak47"], [], ["awp"]]);
    assert.equal(f.rows[0].style("ak47")["ui-scale"], "75%");
    assert.deepEqual(run(pistol), [[], ["revolver", "usp_silencer"], ["glock"]]);
    assert.deepEqual(run(grenades), [["hegrenade"], [], ["flashbang"]]);
    assert.deepEqual(run(zeus), [[], [], ["taser"]]);
    assert.deepEqual(run(bomb), [[], [], ["c4"]]);
    assert.deepEqual(run(armor), [["armor_helmet"], ["armor"], []]);
    assert.deepEqual(run(kit), [["defuser"], [], []]);
    assert.deepEqual(run(mixed), [
        ["hegrenade", "armor_helmet"], ["revolver", "usp_silencer", "armor"], ["glock", "flashbang"]
    ]);
    // Both the local active rifle and the opponent's active Zeus are hidden.
    for (const panel of [f.rows[0], f.rows[2]]) {
        for (const weapon of panel.weapons()) assert.equal(panel.style(weapon).opacity, 140/255);
    }
    assert.equal(f.rows[1].style("armor").opacity, 140/255 * 0.62);
    assert.deepEqual(run(none), [[], [], []]);
    assert.equal(typeof original().nlEquipmentRender, "function");
    assert.deepEqual(run(all), full);
    assert.equal(f.rows[2].style("glock").opacity, 140/255 * 0.62);
    const find = f.hud.FindChild;
    f.hud.FindChild = () => null;
    run(disabled);
    assert.equal(typeof original().nlEquipmentRender, "function");
    f.hud.FindChild = find;
    assert.deepEqual(run(disabled), [[], [], []]);
    assert.equal(f.globals.$.GetContextPanel().nlEquipmentRender, undefined);
});

test("stable row order, active item, default styling and no repeat writes", () => {
    const f = fixture();
    const expected = [["awp", "armor"], ["flashbang"], ["ak47", "glock", "defuser"]];
    assert.deepEqual(f.paint(), expected);
    assert.equal(f.rows[0].style("awp").opacity, 0.75);
    assert.equal(f.rows[0].style("armor").opacity, 0.75 * 0.62);
    assert.equal(f.rows[0].style("armor").washColor, "#ffffff");
    assert.equal(f.rows[0].style("armor")["ui-scale"], "50%");
    const first = { ...f.calls };
    for (let i = 0; i < 50; ++i) assert.deepEqual(f.paint(), expected);
    assert.deepEqual(f.calls, first);
    assert.deepEqual(Object.keys(f.globals).sort(), ["$", "GameStateAPI"]);
    assert.ok(f.xml.every(x => /src="file:\/\/{images}\/icons\/equipment\/[a-z0-9_]+\.svg"/.test(x)));
});

test("the full kit remains legible with a knife or missing active item", () => {
    const f = fixture();
    for (const alpha of [140/255, 0.15, 1]) {
        f.data.alpha = alpha;
        const player = f.data.players[0];
        player.active = "awp";
        f.paint();
        assert.equal(f.rows[0].style("awp").opacity, alpha);
        assert.equal(f.rows[0].style("armor").opacity, alpha * 0.62);
        for (const active of ["knife", "", "ak47", undefined]) {
            player.active = active;
            f.paint();
            assert.equal(f.rows[0].style("awp").opacity, alpha);
            assert.equal(f.rows[0].style("armor").opacity, alpha);
        }
    }
});

test("a full equipment row uses bounded space and lets clicks reach the player", () => {
    const f = fixture();
    f.data.players = [{index: 1, active: "ak47", weapons: [
        "ak47","usp_silencer","taser","c4","hegrenade","flashbang","smokegrenade","molotov","armor_helmet","defuser"
    ]}];
    f.data.scale = 100;
    assert.equal(f.paint()[0].length, 10);
    let width = 0;
    for (const xml of f.xml) {
        assert.match(xml, /hittest="false" hittestchildren="false"/);
        const max = +xml.match(/max-width: (\d+)px/)[1];
        const scale = +xml.match(/ui-scale: (\d+)%/)[1];
        width += (max+2) * scale / 100;
        assert.ok(scale >= 50 && scale < 100);
        assert.match(xml, /max-height: 24px/);
    }
    assert.ok(width <= 180);
    f.data.players[0].weapons = ["ak47", "armor_helmet"];
    f.paint();
    assert.equal(f.rows[0].style("ak47")["ui-scale"], "100%");
    assert.equal(f.calls.created, 10);
    assert.equal(f.calls.deleted, 8);
});

test("all rows update without team lookups, even with old player preferences", () => {
    const f = fixture();
    const everyone = [["awp", "armor"], ["flashbang"], ["ak47", "glock", "defuser"]];
    assert.deepEqual(f.paint(), everyone);
    Object.assign(f.data, { team: false, local: false, scale: 85, color: "aacc22", alpha: 0.6 });
    f.data.players[2].active = "ak47";
    assert.deepEqual(f.paint(), everyone);
    assert.equal(f.rows[0].style("awp")["ui-scale"], "85%");
    assert.equal(f.rows[1].style("flashbang").washColor, "#aacc22");
    assert.equal(f.rows[2].style("ak47").opacity, 0.6);
    assert.equal(f.rows[2].style("ak47").washColor, "#aacc22");
    assert.equal(f.rows[2].style("ak47")["ui-scale"], "85%");
    assert.equal(f.calls.deleted, 0);
});

test("a missing or rebuilt board is retried and a recycled row drops stale weapons", () => {
    const f = fixture();
    const original = f.globals.$.GetContextPanel;
    f.globals.$.GetContextPanel = () => null;
    assert.equal(f.update(f.data), false);
    f.globals.$.GetContextPanel = original;
    const find = f.hud.FindChild;
    f.hud.FindChild = () => null;
    assert.equal(f.update(f.data), false);
    f.hud.FindChild = find;
    f.paint();
    f.rows[0] = f.row(1);
    f.rows[1].owner.m_xuid = f.ids[3];
    f.rows[2].owner.m_xuid = "0";
    assert.deepEqual(f.paint(), [["awp", "armor"], ["ak47", "glock", "defuser"], []]);
    f.data.players = [];
    assert.deepEqual(f.paint(), [[], [], []]);
    f.rows.forEach(panel => assert.deepEqual(panel.children, [{id: "nvl_ak47"}, {id: "friendIcon"}]));
});

test("one-based tables, duplicate items, invalid identities, icon whitelist and untrusted markup", () => {
    const f = fixture();
    f.ids[4] = "0";
    f.ids[5] = "-1";
    f.ids[6] = "unknown";
    f.rows[1].owner.m_xuid = "0";
    f.rows[2].owner.m_xuid = "-1";
    f.data.players = {
        1: { index: 1, weapons: { 1: "armor_helmet", 2: "m4a1_silencer", 3: "m4a1_silencer",
            4: 'awp"/><Evil/>', 5: "__proto__", 6: "constructor", 7: "no", 8: ["ak47"] } },
        2: { index: 4, weapons: ["ak47"] }, 3: { index: 5, weapons: ["glock"] },
        4: { index: 6, weapons: ["aug"] }, 5: null, 6: { index: -1 }, 7: { index: 1.5 }
    };
    f.data.color = '"/><Evil/>';
    f.data.scale = 900;
    assert.deepEqual(f.paint(), [["m4a1_silencer", "armor_helmet"], [], []]);
    assert.equal(f.rows[0].style("armor_helmet").washColor, "#ffffff");
    assert.equal(f.rows[0].style("armor_helmet")["ui-scale"], "100%");
    assert.ok(f.xml.every(x => !x.includes("Evil")));
    f.data.scale = -10;
    f.paint();
    assert.equal(f.rows[0].style("armor_helmet")["ui-scale"], "10%");
});

test("incremental reordering, disable and re-enable while deletion is pending", () => {
    const f = fixture();
    f.paint();
    f.data.players[2].weapons.push("awp", "c4", "revolver");
    assert.deepEqual(f.paint()[2], ["awp", "ak47", "revolver", "glock", "c4", "defuser"]);
    const stable = { ...f.calls };
    f.paint();
    assert.deepEqual(f.calls, stable);
    assert.equal(f.update({ enabled: false }), true);
    assert.equal(f.update({ enabled: false }), true);
    assert.equal(f.calls.deleted, f.calls.created);
    assert.equal(f.update(f.data), true);
    assert.equal(f.calls.created, stable.created);
    f.flush();
    assert.deepEqual(f.paint()[0], ["awp", "armor"]);
    f.data.alpha = 0;
    assert.deepEqual(f.paint(), [[], [], []]);
});

test("invalid individual players and panels leave remaining rows operational", () => {
    const f = fixture();
    f.paint();
    f.globals.GameStateAPI.GetPlayerXuidStringFromEntIndex = n => {
        if (n === 1) throw Error("player gone");
        return f.ids[n];
    };
    assert.deepEqual(f.paint()[0], []);
    f.rows[1].Children = () => { throw Error("row gone"); };
    f.data.players[2].weapons = ["armor"];
    assert.equal(f.update(f.data), false);
    f.flush();
    assert.deepEqual(f.rows[2].weapons(), ["armor"]);
});

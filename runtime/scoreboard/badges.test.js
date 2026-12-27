"use strict";
const test = require("node:test");
const assert = require("node:assert/strict");
const fs = require("node:fs");
const path = require("node:path");
const vm = require("node:vm");
const source = fs.readFileSync(path.join(__dirname, "badges.js"), "utf8");
const equipment = fs.readFileSync(path.join(__dirname, "scoreboard.js"), "utf8");
const badgeId = "nl_player_client_hint";
const first = "76561198000000001", second = "76561198000000002", third = "76561198000000003";
const marked = {enabled: true, badges: {["u" + first]: "NL", s2: "NL"}};

function fixture(...ids) {
    const pending = [], markup = [], requested = [];
    function panel(id, type = "Panel", stat = "") {
        const children = [];
        return {
            id, paneltype: type, children, visible: true, style: {},
            actuallayoutwidth: 24, actuallayoutheight: 24,
            GetParent() { return this.parent; },
            GetAttributeString(key, fallback) { return key === "data-stat" ? stat : fallback; },
            Children: () => children.slice(),
            FindChild: key => children.find(item => item.id === key),
            FindChildTraverse(key) {
                return this.FindChild(key) || children.map(c => c.FindChildTraverse(key)).find(Boolean);
            },
            add(child) { children.push(child); child.parent = this; return child; },
            MoveChildBefore(child, before) {
                assert.ok(child !== before && children.includes(child) && children.includes(before));
                children.splice(children.indexOf(child), 1);
                children.splice(children.indexOf(before), 0, child);
            },
            DeleteAsync(delay) {
                assert.equal(delay, 0);
                const list = this.parent.children;
                pending.push(() => list.splice(list.indexOf(this), 1));
            },
            BCreateChildren(xml) {
                markup.push(xml);
                const [,kind,childId] = xml.match(/^<(Panel|Label|ItemImage|Image) id="([^"]+)"/);
                const child = this.add(panel(childId, kind));
                if (kind === "Panel" && xml.includes('<Label id="initials"'))
                    child.add(panel("initials", "Label"));
                child.xml = xml;
                return true;
            }
        };
    }
    function player(id) {
        const row = panel("");
        row.m_xuid = id;
        const ping = row.add(panel("", "Panel", "ping"));
        ping.add(panel("label", "Label")).text = "12";
        const rank = row.add(panel("", "Panel", "rank"));
        const xp = rank.add(panel("image", "Image"));
        xp.src = "level6.png";
        const avatar = row.add(panel("", "Panel", "avatar"));
        avatar.add(panel("image", "CSGOAvatarImage"));
        const name = row.add(panel("", "Panel", "name"));
        const strip = name.add(panel("id-sb-name__nameicons"));
        strip.add(panel("friendIcon", "Image"));
        return {row, ping, rank, xp, avatar, name, strip, badge: () => rank.FindChild(badgeId)};
    }
    const rows = ids.map(player), slots = [null, ...ids];
    const board = {
        FindChildrenWithClassTraverse(cls) {
            if (cls === "sb-row") return rows.map(p => p.row);
            if (cls === "spectator-hidden") return rows.flatMap(p => [p.rank, p.strip]);
            return [];
        }
    };
    const hud = {FindChild: id => id === "ScoreboardContainer" ? board : null};
    const root = {FindChild: id => id === "Hud" ? hud : null};
    const globals = {
        $: {GetContextPanel: () => root},
        GameStateAPI: {GetPlayerXuidStringFromEntIndex(i) { requested.push(i); return slots[i]; }}
    };
    const render = vm.runInNewContext(source, globals);
    const flush = () => pending.splice(0).forEach(fn => fn());
    function paint(data) {
        assert.equal(render(data), true);
        flush();
        return rows.map(p => !!p.badge()?.visible);
    }
    return {rows, slots, requested, markup, pending, globals, root, hud, player, panel, render, paint, flush};
}

if (process.env.SHARED_FRAME_TEST) test("native shared frames keep equipment independent and restore XP on cleanup", () => {
    const lines = require("node:child_process").execFileSync(process.env.SHARED_FRAME_TEST,
        ["--frames"], {encoding:"utf8"}).trim().split(/\r?\n/);
    const masks = [[1,0,0], [1,1,0], [1,1,0], [1,0,0], [0,0,0]];
    assert.equal(lines.length, masks.length);
    const f = fixture(first, second, third);
    const context = vm.createContext(f.globals);
    const renderEquipment = f.root.nlEquipmentRender = vm.runInContext(equipment, context);
    assert.equal(renderEquipment({enabled:true, players:[{index:1, weapons:["ak47"]}]}), true);
    const rifle = f.rows[0].strip.FindChild("nl_scoreboard_equipment_ak47");
    assert.ok(rifle);
    lines.forEach((line, i) => {
        assert.equal(line.includes("RENDERER_EXPRESSION"), i === 0);
        vm.runInContext(line.replace("RENDERER_EXPRESSION", () => source), context);
        f.flush();
        assert.deepEqual(f.rows.map(p => Number(!!p.badge()?.visible)), masks[i]);
        assert.deepEqual(f.rows.map(p => Number(!p.xp.visible)), masks[i]);
        assert.equal(f.root.nlEquipmentRender, renderEquipment);
        assert.equal(f.rows[0].strip.FindChild(rifle.id), rifle);
        if (i < lines.length - 1) assert.equal(typeof f.root.nlSharedRender, "function");
    });
    assert.equal(Object.hasOwn(f.root, "nlSharedRender"), false);
    assert.ok(f.rows.every(p => !p.badge() && p.xp.visible));
    assert.ok(rifle.style.opacity > 0);
});

test("exact player and local slot share the same 24px icon between ping and avatar", () => {
    const f = fixture(first, second, third);
    const [a,b,c] = f.rows;
    b.xp.visible = false;
    assert.deepEqual(f.paint(marked), [true,true,false]);
    for (const p of [a,b]) {
        assert.deepEqual(p.row.Children(), [p.ping, p.rank, p.avatar, p.name]);
        assert.equal(p.ping.FindChild("label").text, "12");
        assert.equal(p.avatar.FindChild("image").visible, true);
        assert.equal(p.xp.visible, false);
        assert.equal(p.strip.FindChild(badgeId), undefined);
        const badge = p.badge(), initials = badge.FindChild("initials");
        assert.equal(initials.text, "NL");
        assert.equal(initials.style.fontSize, "11px");
        assert.match(badge.xml, /hittest="false" hittestchildren="false"/);
        const logo = badge.FindChild("logo_NL");
        assert.match(logo.xml, /width: 24px; height: 24px/);
        assert.ok(logo.xml.includes('src="file://{images}/nl_client_icons/neverlose.png"'));
    }
    assert.equal(c.xp.visible, true);
    a.xp.src = "level7.png";
    for (let i=0; i<30; ++i) f.paint(marked);
    assert.equal(f.markup.length, 4);
    assert.ok(f.markup.every(text => !text.includes(first) && !text.includes(second)));
    assert.deepEqual(f.paint({enabled:false,badges:marked.badges}), [false,false,false]);
    assert.equal(a.xp.visible, true);
    assert.equal(a.xp.src, "level7.png");
    assert.equal(b.xp.visible, false);
    assert.deepEqual(a.rank.Children(), [a.xp]);
});

test("empty, absent and disabled frames clear the prior badges without a slot lookup", () => {
    const f = fixture(first, second);
    for (const data of [null, undefined, {}, {enabled:true}, {enabled:true,badges:{}},
                        {enabled:1,badges:marked.badges}, {enabled:false,badges:marked.badges}]) {
        assert.deepEqual(f.paint(marked), [true,true]);
        f.requested.length = 0;
        assert.deepEqual(f.paint(data), [false,false]);
        assert.deepEqual(f.requested, []);
        assert.ok(f.rows.every(p => p.xp.visible));
    }
});

test("only literal NL markers with exact u-prefixed identities or slots 1 through 64 are accepted", () => {
    const f = fixture(first,second,third);
    const invalid = Object.assign(Object.create({["u"+first]:"NL"}), {
        [second]:"NL", ["u0"+second]:"NL", ["u"+third]:"tag:NL", u0:"NL", s0:"NL",
        s01:"NL", s65:"NL", s2:"tag:GS", s3:"NL ", s4:true, s5:["NL"], s6:new String("NL")
    });
    assert.deepEqual(f.paint({enabled:true,badges:invalid}), [false,false,false]);
    assert.deepEqual(f.requested, []);
    assert.equal(f.markup.length, 0);
    f.slots[64] = new String(second);
    const data = {enabled:true,badges:{s1:"NL",s64:"NL",["u"+second]:"NL"}};
    assert.deepEqual(f.paint(data), [true,true,false]);
    assert.deepEqual(f.requested, [1,64]);
    f.slots[1] = third;
    f.slots[64] = Number(first);
    assert.deepEqual(f.paint(data), [false,true,true]);
    f.rows[0].row.m_xuid = Number(first);
    f.rows[1].row.m_xuid = "18446744073709551616";
    const unsafe = {["u"+Number(first)]:"NL", u18446744073709551616:"NL", s64:"NL"};
    assert.deepEqual(f.paint({enabled:true,badges:unsafe}), [false,false,false]);
    delete f.globals.GameStateAPI;
    f.rows[0].row.m_xuid = first;
    assert.deepEqual(f.paint(marked), [true,false,false]);
});

test("script handover shares the same badge and cleans up old name-strip copies", () => {
    const f = fixture(first);
    const {rank, xp, strip, badge} = f.rows[0];
    const old = rank.add(f.panel(badgeId));
    old.nlHintText = "NL";
    old.add(f.panel("initials","Label")).text = "NL";
    const logo = old.add(f.panel("logo_NL","Image"));
    xp.visible = false;
    xp.nlHintCovered = true;
    const obsolete = strip.add(f.panel(badgeId));
    f.paint(marked);
    assert.equal(checkedBadge(), old);
    assert.equal(old.FindChild("logo_NL"), logo);
    assert.equal(obsolete.visible, false);
    assert.equal(strip.FindChild(badgeId), undefined);
    assert.equal(f.markup.length, 0);
    assert.equal(f.render({enabled:false}), true);
    assert.equal(f.render({enabled:false}), true);
    assert.equal(f.pending.length, 1);
    assert.equal(xp.visible, true);
    f.render(marked);
    f.flush();
    f.paint(marked);
    assert.notEqual(checkedBadge(), old);
    function checkedBadge() {
        assert.equal(rank.Children().filter(c => c.id === badgeId).length, 1);
        return badge();
    }
});

test("duplicates and recycled rows reveal the current XP image when inactive", () => {
    const f = fixture(first,first);
    const [a,b] = f.rows;
    b.row.visible = false;
    const data = {enabled:true,badges:{["u"+first]:"NL"}};
    assert.deepEqual(f.paint(data), [true,false]);
    b.row.visible = true;
    a.row.visible = false;
    assert.deepEqual(f.paint(data), [false,true]);
    assert.equal(a.xp.visible,true);
    assert.equal(b.xp.visible,false);
    b.rank.children.shift();
    const replacement = b.rank.add(f.panel("image","Image"));
    f.paint(data);
    assert.equal(replacement.visible,false);
    a.row.visible = true;
    b.row.m_xuid = third;
    assert.deepEqual(f.paint(data), [true,false]);
    assert.equal(replacement.visible,true);
    assert.equal(b.badge(),undefined);
});

test("missing and collapsed XP slots temporarily place the badge immediately before the avatar", () => {
    for (const missing of [true,false]) {
        const f = fixture(first);
        const {row, ping, rank, xp, avatar, name} = f.rows[0];
        if (missing) row.children.splice(1,1);
        else rank.actuallayoutwidth = 0;
        f.paint(marked);
        const temporary = row.FindChild(badgeId);
        assert.ok(temporary);
        assert.equal(row.children[row.children.indexOf(avatar)-1], temporary);
        assert.equal(xp.visible, true);
        if (missing) row.children.splice(1,0,rank);
        else rank.actuallayoutwidth = 24;
        assert.deepEqual(f.paint(marked), [true]);
        assert.equal(temporary.visible, false);
        assert.deepEqual(row.Children(), [ping,rank,avatar,name]);
        assert.equal(xp.visible, false);
    }
});

test("native equipment and badges independently update and clean up", () => {
    const f = fixture(first,second);
    const renderEquipment = vm.runInNewContext(equipment, f.globals);
    const data = {enabled:true,players:[{index:1, active:"ak47", weapons:["armor","ak47"]}]};
    const p = f.rows[0];
    assert.equal(renderEquipment(data), true);
    const icons = p.strip.Children();
    assert.equal(icons.length, 3);
    f.paint(marked);
    assert.equal(renderEquipment(data), true);
    assert.deepEqual(p.strip.Children(), icons);
    assert.ok(p.badge().visible);
    f.paint({enabled:false});
    assert.deepEqual(p.strip.Children(), icons);
    f.paint(marked);
    assert.equal(renderEquipment({enabled:false}), true);
    f.flush();
    assert.deepEqual(p.strip.Children().map(c => c.id), ["friendIcon"]);
    assert.ok(p.badge().visible);
    assert.equal(p.xp.visible, false);
    f.paint({});
    assert.equal(p.xp.visible, true);
});

test("a missing board retries and bad panels cannot block healthy rows", () => {
    const f = fixture(first,second);
    const context = f.globals.$.GetContextPanel;
    f.globals.$.GetContextPanel = () => null;
    assert.equal(f.render(marked), false);
    f.globals.$.GetContextPanel = context;
    const lookup = f.hud.FindChild;
    f.hud.FindChild = () => null;
    assert.equal(f.render(marked), false);
    f.hud.FindChild = lookup;
    const [a,b] = f.rows;
    a.rank.BCreateChildren = () => false;
    assert.equal(f.render(marked), false);
    assert.equal(a.xp.visible, true);
    assert.ok(b.badge().visible);
    f.rows[0] = f.player(first);
    assert.deepEqual(f.paint(marked), [true,true]);
    f.globals.GameStateAPI.GetPlayerXuidStringFromEntIndex = () => { throw Error("missing player"); };
    assert.equal(f.render(marked), false);
    f.flush();
    assert.ok(f.rows[0].badge().visible);
    assert.equal(b.xp.visible, true);
});

test("the readable NL fallback remains if image creation fails", () => {
    const f = fixture(first);
    const {rank,badge} = f.rows[0];
    const create = rank.BCreateChildren.bind(rank);
    let attempts = 0;
    rank.BCreateChildren = xml => {
        create(xml);
        badge().BCreateChildren = () => { ++attempts; throw Error("missing asset"); };
    };
    for (let i=0; i<10; ++i) f.paint(marked);
    assert.equal(attempts,3);
    assert.equal(badge().FindChild("initials").text,"NL");
    assert.equal(badge().FindChild("initials").visible,true);
    assert.equal(rank.FindChild("image").visible,false);
});

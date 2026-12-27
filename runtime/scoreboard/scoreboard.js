(function (data) {
    // One HUD update. No panel references survive a scoreboard rebuild.
    var prefix = "nl_scoreboard_equipment_";
    var order = [
        "m4a1_silencer", "m4a1", "ssg08", "sg556", "scar20", "nova", "mp9", "mp7",
        "sawedoff", "negev", "mag7", "bizon", "xm1014", "ump45", "mp5sd", "p90",
        "mac10", "m249", "galilar", "g3sg1", "famas", "awp", "aug", "ak47",
        "revolver", "cz75a", "usp_silencer", "p250", "hkp2000", "tec9", "glock",
        "fiveseven", "elite", "deagle", "taser", "c4", "frag_grenade", "incgrenade",
        "decoy", "molotov", "smokegrenade", "hegrenade", "flashbang", "defuser",
        "armor", "armor_helmet"
    ];
    var priority = Object.create(null);
    for (var i = 0; i < order.length; ++i) priority[order[i]] = i;

    function number(value, min, max, fallback) {
        return typeof value === "number" && isFinite(value)
            ? Math.max(min, Math.min(max, value)) : fallback;
    }

    // XUIDs must stay strings, since they can exceed JavaScript integer precision.
    function xuid(value) {
        return value != null && /^[1-9][0-9]*$/.test(String(value)) ? String(value) : "";
    }

    function eachEntry(array, visit) {
        if (!array || typeof array !== "object") return;
        // A Lua table can arrive as an object with one-based numeric keys.
        Object.keys(array).forEach(function (key) {
            if (/^[0-9]+$/.test(key)) visit(array[key]);
        });
    }

    var board;
    try {
        var context = $.GetContextPanel();
        var hud = context && context.FindChild("Hud");
        board = hud && hud.FindChild("ScoreboardContainer");
    } catch (missingContext) {
        return false;
    }
    if (!board) return false;
    data = data || {};
    var players = Object.create(null);
    var requestedScale = Math.round(number(data.scale, 10, 100, 50));
    var alpha = number(data.alpha, 0, 1, 140 / 255);
    var color = "#" + (typeof data.color === "string" && /^[a-f0-9]{6}$/i.test(data.color)
        ? data.color : "ffffff");

    // Keep the original SVG proportions and reserve space for the name and
    // built-in row badges. The dimensions are in Panorama layout pixels.
    function iconWidth(weapon) {
        return priority[weapon] <= priority.ak47 ? 58 :
               priority[weapon] <= priority.deagle ? 34 : 22;
    }

    function inventory(player) {
        if (!player || typeof player.index !== "number" ||
            player.index < 1 || player.index > 64 || player.index % 1 !== 0) return;
        var id = xuid(GameStateAPI.GetPlayerXuidStringFromEntIndex(player.index));
        if (!id) return;
        var found = Object.create(null);
        var weapons = [];
        eachEntry(player.weapons, function (weapon) {
            if (typeof weapon !== "string" || priority[weapon] === undefined || found[weapon]) return;
            found[weapon] = true;
            weapons.push(weapon);
        });
        weapons.sort(function (a, b) { return priority[a] - priority[b]; });
        players[id] = { weapons: weapons, found: found, active: player.active };
    }

    if (data.enabled === true && alpha > 0) {
        try {
            eachEntry(data.players, function (player) {
                try { inventory(player); } catch (gonePlayer) { /* Roster changed mid-update. */ }
            });
        } catch (missingRoster) {
            // Still clear any icons left in the outgoing HUD.
        }
    }

    function rowInventory(panel) {
        var name = panel.GetParent();
        var row = name && name.GetParent();
        var id = row && xuid(row.m_xuid);
        return (id && players[id]) || null;
    }

    function render(panel) {
        if (!panel || panel.id !== "id-sb-name__nameicons") return;
        var player;
        try { player = rowInventory(panel); } catch (goneRow) { player = null; }
        var icons = Object.create(null);
        var actual = [];
        panel.Children().forEach(function (child) {
            if (typeof child.id !== "string" || child.id.indexOf(prefix) !== 0) return;
            var weapon = child.id.slice(prefix.length);
            if (priority[weapon] === undefined) return;
            if (child.nlEquipmentRemoving) {
                icons[weapon] = null;
            } else if (!player || !player.found[weapon]) {
                child.style.opacity = 0;
                child.nlEquipmentRemoving = true;
                child.DeleteAsync(0);
            } else {
                icons[weapon] = child;
                actual.push(weapon);
            }
        });
        if (!player) return;
        var position = 0, nominalWidth = 0;
        player.weapons.forEach(function (weapon) { nominalWidth += iconWidth(weapon) + 2; });
        var scale = Math.min(requestedScale, Math.floor(18000 / Math.max(1, nominalWidth))) + "%";
        var highlighted = typeof player.active === "string" && player.found[player.active];
        player.weapons.forEach(function (weapon) {
            var icon = icons[weapon];
            if (icon === null) return;
            if (!icon) {
                // Only names from the fixed icon list enter the XML.
                var id = prefix + weapon;
                panel.BCreateChildren('<ItemImage id="' + id + '" hittest="false" hittestchildren="false" registerforreadyevents="true" ' +
                    'readyfordisplay="false" src="file://{images}/icons/equipment/' + weapon +
                    '.svg" scaling="stretch-to-fit-preserve-aspect" style="transition-property: opacity; ' +
                    'transition-duration: 0.1s; transition-timing-function: ease-in-out; ' +
                    'max-width: ' + iconWidth(weapon) + 'px; max-height: 24px; ui-scale: ' + scale + '; ' +
                    'margin-left: 1px; margin-right: 1px; vertical-align: middle; opacity: 0;"/>');
                icon = panel.FindChild(id);
                if (!icon) return;
                icons[weapon] = icon;
                actual.push(weapon);
            }
            // A knife or an unrecognized weapon has no matching icon. In that
            // case keep all owned items legible at the selected opacity.
            var opacity = highlighted && weapon !== player.active ? alpha * 0.62 : alpha;
            var appearance = color + "/" + scale + "/" + opacity;
            if (icon.nlEquipmentAppearance !== appearance) {
                icon.style.opacity = opacity;
                icon.style.washColor = color;
                icon.style["ui-scale"] = scale;
                icon.nlEquipmentAppearance = appearance;
            }
            if (actual[position] !== weapon) {
                panel.MoveChildBefore(icon, icons[actual[position]]);
                actual.splice(actual.indexOf(weapon), 1);
                actual.splice(position, 0, weapon);
            }
            ++position;
        });
    }

    try {
        var complete = true;
        board.FindChildrenWithClassTraverse("spectator-hidden").forEach(function (panel) {
            try { render(panel); } catch (gonePanel) { complete = false; }
        });
        return complete;
    } catch (goneBoard) {
        return false;
    }
})

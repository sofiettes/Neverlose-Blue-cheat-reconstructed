(function (data) {
    // The legacy Lua used these same panel IDs and visibility flags. Reuse an
    // existing badge during handover and never change the game's XP texture.
    var badgeId = "nl_player_client_hint";
    var iconsId = "id-sb-name__nameicons";
    var complete = true;
    var labelStyle = 'font-size: 11px; font-weight: bold; width: 22px; margin: 0px; opacity: 1; text-align: center; ' +
        'text-overflow: shrink; horizontal-align: center; vertical-align: middle; color: #91c7ff;';
    function labelXml(id) {
        return '<Label id="' + id + '" hittest="false" html="false" style="' + labelStyle + '"/>';
    }
    var xml = '<Panel id="nl_player_client_hint" hittest="false" hittestchildren="false" ' +
        'style="width: 24px; height: 24px; vertical-align: middle; horizontal-align: center; margin: 0px;">' +
        labelXml("initials") + '</Panel>';

    function makeLabel(parent, id) {
        // Both IDs are fixed. No player content is used as markup.
        if ($.CreatePanel) {
            try {
                var label = $.CreatePanel("Label", parent, id, { hittest: false, html: false, style: labelStyle });
                if (label) return label;
            } catch (unavailable) {}
        }
        if (!parent.FindChild(id)) parent.BCreateChildren(labelXml(id));
        return parent.FindChild(id);
    }

    function showBadge(badge) {
        var plain = badge.paneltype === "Label";
        var initials = plain ? badge : badge.FindChild("initials") || makeLabel(badge, "initials");
        if (!initials) return false;
        if (badge.visible === false) badge.visible = true;
        if (initials.visible === false) initials.visible = true;
        if (initials.text !== "NL") {
            initials.text = "NL";
            initials.style.fontSize = "11px";
        }
        if (plain) return true;
        if (badge.nlHintText !== "NL") {
            var old = badge.nlHintText && badge.FindChild("logo_" + badge.nlHintText);
            if (old) old.visible = false;
            badge.nlHintText = "NL";
            badge.nlLogoMisses = 0;
        }
        // Keep readable initials beneath the optional PNG.
        var id = "logo_NL";
        var logo = badge.FindChild(id);
        if (logo) {
            if (logo.visible === false) logo.visible = true;
            if (badge.nlLogoMisses) badge.nlLogoMisses = 0;
        } else if (badge.nlLogoMisses < 3) {
            // The row may still be under construction. Give the image two more
            // HUD updates before settling on initials for this asset.
            try {
                badge.BCreateChildren('<Image id="' + id + '" hittest="false" hittestchildren="false" ' +
                    'src="file://{images}/nl_client_icons/neverlose.png" ' +
                    'scaling="stretch-to-fit-preserve-aspect" style="width: 24px; height: 24px; margin: 0px; opacity: 1; z-index: 1;"/>');
            } catch (imageUnavailable) {}
            if (!badge.FindChild(id)) ++badge.nlLogoMisses;
        }
        return true;
    }

    // Keep 64-bit identifiers as exact decimal strings throughout.
    function xuid(value) {
        if (value == null || Array.isArray(value)) return "";
        try {
            // Panorama can expose a boxed string. Converting a rounded JS number
            // back to a string could incorrectly attribute a neighboring account.
            if (typeof value === "number" || Object.prototype.toString.call(value) === "[object Number]") {
                var n = Number(value);
                if (!(n > 0 && n <= 9007199254740991 && n % 1 === 0)) return "";
            }
            var id = String(value);
            return /^[1-9][0-9]{0,19}$/.test(id) &&
                (id.length < 20 || id <= "18446744073709551615") ? id : "";
        } catch (missingIdentity) { return ""; }
    }

    function collapsed(panel) {
        return panel && (panel.visible === false || panel.actuallayoutwidth === 0 || panel.actuallayoutheight === 0);
    }

    function rowInfo(panel, owner) {
        var id = owner && xuid(owner.m_xuid), hidden = collapsed(owner);
        for (var depth = 0; panel && depth < 12; ++depth) {
            hidden = hidden || collapsed(panel);
            var current = xuid(panel.m_xuid);
            if (current || (id && panel === owner)) return {id: id || current, hidden: hidden};
            panel = panel.GetParent && panel.GetParent();
        }
        return {id: id || "", hidden: hidden};
    }

    // Project the current frame onto exact row identifiers. Resolve a fallback
    // slot on each pass so an old occupant can never be cached by the renderer.
    function markers() {
        var active = Object.create(null);
        if (!data || data.enabled !== true || !data.badges || typeof data.badges !== "object")
            return active;
        Object.keys(data.badges).forEach(function (key) {
            if (data.badges[key] !== "NL") return;
            var id;
            if (key.charAt(0) === "u") {
                id = xuid(key.slice(1));
            } else if (/^s[1-9][0-9]?$/.test(key) && Number(key.slice(1)) <= 64 &&
                       typeof GameStateAPI !== "undefined" && GameStateAPI &&
                       GameStateAPI.GetPlayerXuidStringFromEntIndex) {
                try { id = xuid(GameStateAPI.GetPlayerXuidStringFromEntIndex(Number(key.slice(1)))); }
                catch (missingPlayer) { complete = false; }
            }
            if (id) active[id] = true;
        });
        return active;
    }

    // The game continues updating the XP texture underneath our badge. Only undo
    // visibility changes made by the badge, including after a row is recycled.
    function coverRank(panel, active) {
        var xp = panel.FindChild("image");
        if (!xp) return;
        if (active && xp.visible !== false) {
            xp.nlHintCovered = true;
            xp.visible = false;
        } else if (!active && xp.nlHintCovered) {
            xp.visible = true;
            xp.nlHintCovered = false;
        }
    }

    function paint(panel, active, duplicate, before) {
        var badge = panel.FindChild(badgeId);
        if (badge && badge.nlHintRemoving) return;
        if (!active) {
            if (badge) {
                badge.visible = false;
                badge.nlHintRemoving = true;
                badge.DeleteAsync(0);
            }
            return;
        }
        if (duplicate) {
            // Keep the panel available if the two row copies swap visibility.
            if (badge && badge.visible !== false) badge.visible = false;
            return;
        }
        if (!badge) {
            try { panel.BCreateChildren(xml); } catch (unsupportedLayout) {}
            badge = panel.FindChild(badgeId) || makeLabel(panel, badgeId);
            if (!badge) { complete = false; return; }
            // Older custom layouts without an avatar may only expose a name strip.
            if (!before && panel.id === iconsId && panel.Children && panel.MoveChildBefore) {
                var children = panel.Children();
                for (var i = 0; i < children.length; i++) {
                    if (children[i] === badge) break;
                    if ((children[i].id || "").indexOf("nl_scoreboard_equipment_") === 0) {
                        panel.MoveChildBefore(badge, children[i]);
                        break;
                    }
                }
            }
        }
        if (before) {
            var cells = panel.Children();
            if (cells[cells.indexOf(before) - 1] !== badge)
                panel.MoveChildBefore(badge, before);
        }
        if (showBadge(badge)) return true;
        badge.visible = false;
        complete = false;
        return false;
    }

    function rowCells(row) {
        var found = {};
        if (!row.Children) return found;
        var cells = row.Children();
        for (var i = 0; i < cells.length; ++i) {
            var cell = cells[i];
            if (!cell.GetAttributeString) continue;
            var stat = cell.GetAttributeString("data-stat", "");
            if (stat === "rank" || stat === "avatar" || stat === "name") found[stat] = cell;
        }
        return found;
    }

    function update() {
        var context = $.GetContextPanel();
        var hud = context && context.FindChild && context.FindChild("Hud");
        var board = hud && hud.FindChild("ScoreboardContainer");
        if (!board && context && context.FindChildTraverse)
            board = context.FindChildTraverse("ScoreboardContainer") ||
                    context.FindChildTraverse("id-eom-scoreboard-container");
        if (!board) return false;
        var active = markers();
        var visited = [], panes = [], preferred = Object.create(null);
        function visit(panel, owner, kind, before) {
            if (!panel || visited.indexOf(panel) !== -1) return;
            visited.push(panel);
            var info = rowInfo(panel, owner);
            // Visibility breaks ties between duplicated rows. Closing Tab must
            // not migrate a badge to another column while the board is hidden.
            var priority = kind === "rank" ? 3 : kind === "before" ? 2 : kind === "strip" ? 1 : 0;
            var rank = (info.hidden ? 0 : 4) + priority;
            var pane = {panel: panel, id: info.id, rank: rank, kind: kind, before: before};
            panes.push(pane);
            if (!info.id) return;
            var current = preferred[info.id];
            if (!current || rank > current.rank) preferred[info.id] = pane;
        }
        function each(className, draw) {
            try {
                board.FindChildrenWithClassTraverse(className).forEach(function (panel) {
                    try { draw(panel); } catch (gonePane) { complete = false; }
                });
            } catch (goneBoard) { complete = false; }
        }
        // Visit explicit owners first. A transient icon panel or an extra wrapper
        // must not suppress valid sb-row panels elsewhere in the same board.
        each("sb-row", function (row) {
            var cells = rowCells(row), cell = cells.name;
            // All stock Legacy layouts use ping | XP rank | avatar | name.
            // Tournament layouts can collapse rank. Insert before the avatar
            // only in that case, without changing any existing column widths.
            if (cells.rank) visit(cells.rank, row, "rank");
            var useRow = cells.avatar && row.MoveChildBefore &&
                (!cells.rank || (collapsed(cells.rank) && !collapsed(cells.avatar)));
            if (useRow) visit(row, row, "before", cells.avatar);
            else if (row.FindChild && row.FindChild(badgeId)) paint(row, false, false);
            var strip = row.FindChildTraverse && row.FindChildTraverse(iconsId);
            if (!strip && cell && cell.FindChildTraverse) strip = cell.FindChildTraverse(iconsId);
            visit(strip, row, "strip");
            visit(cell, row, "name");
        });
        each("spectator-hidden", function (panel) {
            if (panel && panel.id === iconsId) visit(panel, null, "strip");
        });
        panes.forEach(function (pane) {
            var shown = false;
            try {
                var matched = active[pane.id];
                var winner = preferred[pane.id];
                if (winner && winner !== pane &&
                    ((pane.kind === "name" && winner.kind !== "name" && winner.rank >= 4) ||
                     (pane.kind !== "rank" && pane.kind !== "before" &&
                      (winner.kind === "rank" || winner.kind === "before")))) matched = false;
                shown = paint(pane.panel, matched, winner !== pane, pane.before);
            } catch (gonePane) { complete = false; }
            if (pane.kind === "rank") {
                try { coverRank(pane.panel, shown); } catch (goneImage) { complete = false; }
            }
        });
        return complete;
    }

    try { return update(); }
    catch (rebuilding) { return false; }
})

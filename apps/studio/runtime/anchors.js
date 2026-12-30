.pragma library

// Where the elements of a form go when its size changes, by their AnchorAcross
// and AnchorDown (AppForm, as the program runs; the form designer, as the form
// is resized there):
//
//   Left, Top        where they are (the default)
//   Right, Bottom    as far from that edge as they were
//   Stretch          both edges: wider or taller with the form
//   Center           half way with it
//   Proportional     each keeps its share of the room, side by side with others.
//                    The outermost of them keep their distance from the form's
//                    edges, so they stay in line with what's on Stretch.
//
// Everything's worked out from where they were designed (`from`), never from
// where the last size put them, so rounding doesn't add up.

var LEAST = 8; // an element never gets smaller than this by itself

function moves(across, down) {
    return (across !== undefined && across !== "Left") || (down !== undefined && down !== "Top");
}

// one direction: `at` and `size` in a room that was `was` long and is `now`;
// margins: { near, far } of the Proportional ones
function along(anchor, at, size, was, now, margins) {
    var extra = now - was;
    switch (anchor) {
    case "Right": case "Bottom":
        return { at: at + extra, size: size };
    case "Stretch":
        return { at: at, size: Math.max(Math.min(size, LEAST), size + extra) };
    case "Center":
        return { at: Math.round(at + extra / 2), size: size };
    case "Proportional":
        var room = was - margins.near - margins.far;
        if (room <= 0)
            return { at: at, size: size };
        var place = function (v) { return Math.round(v + extra * (v - margins.near) / room); };
        var start = place(at);
        return { at: start, size: Math.max(Math.min(size, LEAST), place(at + size) - start) };
    }
    return { at: at, size: size };
}

// items: [{ x, y, width, height, across, down }], as designed in a room of
// was { width, height }: where each goes in now { width, height }
function arrange(items, was, now) {
    var mx = { near: was.width, far: was.width }, my = { near: was.height, far: was.height };
    items.forEach(function (i) {
        if (i.across === "Proportional") {
            mx.near = Math.min(mx.near, i.x);
            mx.far = Math.min(mx.far, was.width - i.x - i.width);
        }
        if (i.down === "Proportional") {
            my.near = Math.min(my.near, i.y);
            my.far = Math.min(my.far, was.height - i.y - i.height);
        }
    });
    return items.map(function (i) {
        var h = along(i.across, i.x, i.width, was.width, now.width, mx);
        var v = along(i.down, i.y, i.height, was.height, now.height, my);
        return { x: h.at, y: v.at, width: h.size, height: v.size };
    });
}

// What moves with a TabControl (or the form: `on` null) that goes from `was`
// to `now` ({ x, y, width, height }), in a project's list of elements: { name:
// { x, y, width, height } }, in the form's coordinates. home(c) is the
// TabControl an element is on; fixed(c) is one that no anchor moves.
function places(controls, on, was, now, home, fixed) {
    var out = {}, here = controls.filter(function (c) { return home(c) === on && !fixed(c); });
    var at = arrange(here.map(function (c) {
        var p = c.props || {};
        return { x: c.x - was.x, y: c.y - was.y, width: c.width, height: c.height, across: p.anchorAcross, down: p.anchorDown };
    }), was, now);
    here.forEach(function (c, i) {
        var a = { x: at[i].x + now.x, y: at[i].y + now.y, width: at[i].width, height: at[i].height };
        if (a.x === c.x && a.y === c.y && a.width === c.width && a.height === c.height)
            return;
        out[c.name] = a;
        Object.assign(out, places(controls, c, c, a, home, fixed));
    });
    return out;
}

#!/usr/bin/python3 -I
# Made-up services for the D-Bus applet's tests (see README.md):
#   busthings.py KIND LOG [NAME...]
# on the bus in DBUS_SESSION_BUS_ADDRESS, with those names. KIND:
#   shop    objects, properties of every sort (its Title is LOG.title's text,
#           if there is one; reading Secret is refused), methods, signals
#   hidden  says nothing about /, only about the object its name says
#   hung    never answers anything
# Every call it gets is logged ("NAME: PATH INTERFACE.MEMBER ARGS"), so a test
# can see that nothing else was called.
import os
import sys
from gi.repository import Gio, GLib

kind, log_path, names = sys.argv[1], sys.argv[2], sys.argv[3:]
log = open(log_path, "a", buffering=1)
bus = Gio.DBusConnection.new_for_address_sync(
    os.environ["DBUS_SESSION_BUS_ADDRESS"],
    Gio.DBusConnectionFlags.AUTHENTICATION_CLIENT | Gio.DBusConnectionFlags.MESSAGE_BUS_CONNECTION, None, None)

STANDARD = """<interface name="org.freedesktop.DBus.Properties"><method name="Get"><arg type="s" direction="in"/><arg type="s" direction="in"/>
<arg type="v" direction="out"/></method></interface>"""
SHOP = """<interface name="org.wayland95.test.Shop">
<method name="Buy"><arg name="item" type="s" direction="in"/><arg name="count" type="i" direction="in"/><arg name="ok" type="b" direction="out"/></method>
<method name="CloseUp"><annotation name="org.freedesktop.DBus.Deprecated" value="true"/></method>
<signal name="Sold"><arg name="item" type="s"/></signal>
<property name="Title" type="s" access="read"/><property name="Open" type="b" access="readwrite"/>
<property name="Prices" type="a{sv}" access="read"/><property name="Picture" type="ay" access="read"/>
<property name="Where" type="(ddo)" access="read"/><property name="Secret" type="s" access="read"/>
<property name="Pin" type="s" access="write"/></interface>"""
SHELF = """<interface name="org.wayland95.test.Shelf"><property name="Books" type="as" access="read"/></interface>"""
TOP = "/org/wayland95/test/shop"


def title():
    try:
        with open(log_path + ".title", encoding="utf-8") as f:
            return f.read().strip()
    except OSError:
        return "Corner Shop"


def shop_values():
    return {"Title": GLib.Variant("s", title()), "Open": GLib.Variant("b", True),
            "Prices": GLib.Variant("a{sv}", {"tea": GLib.Variant("d", 2.5), "sizes": GLib.Variant("ai", [1, 2, 3])}),
            "Picture": GLib.Variant("ay", bytes(range(200, 256)) * 1000),
            "Where": GLib.Variant("(ddo)", (1.5, -2.25, TOP))}


def introspect(path):
    if kind == "hidden":
        return STANDARD + SHOP if path == "/" + names[0].replace(".", "/") else None
    if path == TOP:
        return STANDARD + SHOP + '<node name="shelf10"/><node name="shelf2"/><node name="shelf1"/><node name="not/valid!"/>'
    if path.startswith(TOP + "/shelf"):
        return STANDARD + SHELF
    if path == "/":
        return '<node name="org"/>'
    if path == "/org/wayland95":  # (two ways to go: the service's name says which)
        return STANDARD + '<node name="test"/><node name="attic"/>'
    if TOP.startswith(path + "/"):
        return '<node name="%s"/>' % TOP[len(path) + 1:].split("/")[0]
    return None


def answer(message):
    path, interface, member = message.get_path(), message.get_interface(), message.get_member()
    body = message.get_body()
    args = body.unpack() if body else ()
    error = lambda name, text: Gio.DBusMessage.new_method_error_literal(message, "org.freedesktop.DBus.Error." + name, text)
    reply = Gio.DBusMessage.new_method_reply(message)
    if member == "Introspect":
        xml = introspect(path)
        if xml is None:
            return error("UnknownObject", "No object at " + path)
        reply.set_body(GLib.Variant("(s)", ("<node>%s</node>" % xml,)))
    elif member == "GetAll":
        values = shop_values() if args[0].endswith(".Shop") else {"Books": GLib.Variant("as", ["Emma", path[-1]])}
        reply.set_body(GLib.Variant("(a{sv})", (values,)))
    elif member == "Get" and args[1] == "Secret":
        return error("AccessDenied", "Not for you")
    else:
        return error("UnknownMethod", "No " + member)
    return reply


def on_message(connection, message, incoming, *_):
    if not incoming or message.get_message_type() != Gio.DBusMessageType.METHOD_CALL:
        return message
    body = message.get_body()
    log.write("%s: %s %s.%s %s%s\n" % (names[0] if names else kind, message.get_path(), message.get_interface(), message.get_member(),
                                       body.unpack() if body else "()",
                                       "" if message.get_flags() & Gio.DBusMessageFlags.NO_AUTO_START else " (may start it)"))
    if kind != "hung":
        connection.send_message(answer(message), Gio.DBusSendMessageFlags.NONE)
    return None


bus.add_filter(on_message)
for name in names:
    bus.call_sync("org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus", "RequestName",
                  GLib.Variant("(su)", (name, 4)), None, Gio.DBusCallFlags.NONE, -1, None)
log.write("%s: ready\n" % (names[0] if names else kind))
GLib.MainLoop().run()

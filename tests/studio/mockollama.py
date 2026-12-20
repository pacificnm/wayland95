#!/usr/bin/env python3
"""A stand-in for Ollama's API (/api/tags, /api/show, /api/chat streamed as
JSON lines) for the Studio's Assistant tests. /api/chat answers from a
script, chosen by the last word of what the person asked:

  hello       "Hi there." in pieces, no tools
  addtable    put_table with the table as a JSON string (and a wrong path),
              then "Added the table."
  badcode     set_code Form1 load with code that doesn't compile, then "Done.";
              asked to fix problems: set_code again, fixed, then "Fixed it."
  nosuch      a tool that isn't there, then "Sorry."
  missing     put_table with no table, then "Sorry."
  loop        the same wrong put_element every turn, never giving up
  look        show_form, then "I can see it." if the picture came with the
              next request, "I can't see it." if not
  emptytest   run_test with no checks, then "Tested." (and whether it was told)
  forever     get_project every turn
  reader      studio_reference for a different element every turn (it's told to stop reading the
              fifth time), then "Making it." once told
  flat        put_table with the table's keys where "table" should be, then "Added it."
  named       put_table with table "Authors" (its name) and its fields beside it, then "Added it."
  cycle       set_code with code that doesn't compile, check_project, and round again
  fail        an error line in the stream

Models: mock-vision (tools, vision), mock-plain (tools), mock-notools.
A model it doesn't know is 404, as Ollama says it.

  mockollama.py PORTFILE LOGFILE    listens on 127.0.0.1 (a free port, written
                                    to PORTFILE); each /api/chat body is a line of LOGFILE
"""
import json, sys, threading
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

MODELS = {
    "mock-vision:latest": ["completion", "tools", "vision"],
    "mock-plain:latest": ["completion", "tools"],
    "mock-notools:latest": ["completion"],
}
lock = threading.Lock()
LOG = None
calls = [0]


def scenario(messages):
    """The word asked for last, and what's happened since: the assistant's turns, and whether
    the last user message was the Studio's 'check_project found problems'."""
    for i in range(len(messages) - 1, -1, -1):
        m = messages[i]
        if m["role"] != "user":
            continue
        c = m.get("content", "").split("\n\n(Attached, ")[0]  # (what's attached, named after what was asked)
        if c.startswith("check_project found problems") or c.startswith("(The picture") \
                or c.startswith("Your last answer couldn't be read"):
            continue
        words = c.strip().split()
        return (words[-1] if words else ""), messages[i + 1:]
    return "", []


def call(name, args):
    calls[0] += 1
    return {"id": "call_%d" % calls[0], "function": {"index": 0, "name": name, "arguments": args}}


def answer(messages):
    """[(text pieces), tool calls] for the turn, or an error string."""
    word, since = scenario(messages)
    turns = sum(1 for m in since if m["role"] == "assistant")
    fixing = any(m["role"] == "user" and m.get("content", "").startswith("check_project found problems") for m in since)
    if word == "hello":
        return ["Hi ", "there."], []
    if word == "addtable":
        if turns == 0:
            table = {"name": "Books", "fields": [{"name": "title", "type": "text", "required": True}]}
            return [], [call("put_table", {"path": "/nowhere/wrong.w95proj", "table": json.dumps(table)})]
        return ["Added the table."], []
    if word == "badcode":
        if turns == 0:
            return [], [call("set_code", {"form": "Form1", "event": "load", "code": "var x = (;"})]
        if not fixing:
            return ["Done."], []
        last = since[-1]
        if last["role"] == "user":
            return [], [call("set_code", {"form": "Form1", "event": "load", "code": "var x = 1;"})]
        return ["Fixed it."], []
    if word in ("nosuch", "missing"):
        if turns == 0:
            return [], [call("make_coffee", {}) if word == "nosuch" else call("put_table", {})]
        return ["Sorry."], []
    if word == "loop":
        return [], [call("put_element", {"form": "Form1", "element": {"type": "NoSuchThing", "name": "x"}})]
    if word == "look":
        if turns == 0:
            return [], [call("show_form", {"form": "Form1"})]
        saw = any(m.get("images") for m in since)
        return ["I can see it." if saw else "I can't see it."], []
    if word == "named":
        if turns == 0:
            return [], [call("put_table", {"table": "Publishers", "fields": [{"name": "name", "type": "text"}]})]
        return ["Added it."], []
    if word == "flat":
        if turns == 0:
            return [], [call("put_table", {"name": "Authors", "fields": [{"name": "name", "type": "text"}]})]
        return ["Added it."], []
    if word == "cycle":
        if turns % 2 == 0:
            return [], [call("set_code", {"form": "Form1", "event": "load", "code": "form.load: x = (;"})]
        return [], [call("check_project", {})]
    if word == "emptytest":
        if turns == 0:
            return [], [call("run_test", {"script": "Test.done();"})]
        told = any(m["role"] == "tool" and "checked nothing" in m.get("content", "") for m in since)
        return ["Tested, and told it checked nothing." if told else "Tested."], []
    if word == "reader":
        told = any(m["role"] == "tool" and "without changing anything" in m.get("content", "") for m in since)
        if told:
            return ["Making it."], []
        types = ["Label", "TextBox", "Button", "CheckBox", "ComboBox", "ListBox", "Slider", "Timer"]
        return [], [call("studio_reference", {"topic": "elements", "element": types[turns % len(types)]})]
    if word == "forever":
        return [], [call("get_project", {})]
    if word == "fail":
        return "something broke in the model"
    return ["I don't know \"%s\"." % word], []


class Handler(BaseHTTPRequestHandler):
    def log_message(self, *a):
        pass

    def send_json(self, status, obj):
        body = json.dumps(obj).encode()
        self.send_response(status)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def do_GET(self):
        if self.path == "/api/tags":
            self.send_json(200, {"models": [{"name": n, "model": n} for n in MODELS]})
        else:
            self.send_json(404, {"error": "not found"})

    def do_POST(self):
        n = int(self.headers.get("Content-Length", 0))
        body = json.loads(self.rfile.read(n) or b"{}")
        model = body.get("model", "")
        if model in MODELS or model + ":latest" in MODELS:
            model = model if model in MODELS else model + ":latest"
        if self.path == "/api/show":
            if model not in MODELS:
                return self.send_json(404, {"error": "model '%s' not found" % body.get("model")})
            return self.send_json(200, {"capabilities": MODELS[model]})
        if self.path != "/api/chat":
            return self.send_json(404, {"error": "not found"})
        with lock:
            LOG.write(json.dumps(body) + "\n")
            LOG.flush()
        if model not in MODELS:
            return self.send_json(404, {"error": "model '%s' not found" % body.get("model")})
        a = answer(body.get("messages", []))
        self.send_response(200)
        self.send_header("Content-Type", "application/x-ndjson")
        self.end_headers()

        def line(obj):
            self.wfile.write((json.dumps(obj) + "\n").encode())
            self.wfile.flush()

        if isinstance(a, str):
            line({"error": a})
            return
        pieces, tools = a
        for p in pieces:
            line({"model": model, "message": {"role": "assistant", "content": p}, "done": False})
        if tools:
            line({"model": model, "message": {"role": "assistant", "content": "", "tool_calls": tools}, "done": False})
        line({"model": model, "message": {"role": "assistant", "content": ""}, "done": True, "done_reason": "stop"})


def main():
    global LOG
    LOG = open(sys.argv[2], "a")
    server = ThreadingHTTPServer(("127.0.0.1", 0), Handler)
    with open(sys.argv[1], "w") as f:
        f.write(str(server.server_address[1]))
    server.serve_forever()


if __name__ == "__main__":
    main()

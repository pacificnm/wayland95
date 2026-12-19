#!/usr/bin/env python3
"""api.w95proj for mockapi.py at PORT (tests/studio/run.sh): a connection
for each kind of sign-in.   api-project.py PORT OUT.w95proj [grid]
(grid: and a form with a DataGrid of a table read a page at a time;
offline: a People table that works offline)"""
import json, sys
base = "http://127.0.0.1:%s" % sys.argv[1]
def api(name, auth):
    return {"name": name, "baseUrl": base, "headers": ["X-Client: wayland-studio-tests"], "auth": auth}
oauth = {"type": "oauth2", "tokenUrl": base + "/oauth/token", "authUrl": base + "/oauth/authorize", "clientId": "app"}
apis = [
    api("open", {"type": "none"}),
    api("key", {"type": "apikey", "keyName": "X-Api-Key", "keyValue": "k1", "keyIn": "header"}),
    api("qkey", {"type": "apikey", "keyName": "api_key", "keyValue": "k1", "keyIn": "query"}),
    api("envkey", {"type": "apikey", "keyName": "X-Api-Key", "keyValue": "${env:TEST_API_KEY}"}),
    api("wrong", {"type": "apikey", "keyName": "X-Api-Key", "keyValue": "nope"}),
    api("secretkey", {"type": "apikey", "keyName": "X-Api-Key", "keyValue": "${secret:shop_key}"}),
    api("basic", {"type": "basic", "user": "user", "password": "pw"}),
    api("bearer", {"type": "bearer", "token": "tok1"}),
    api("cc", dict(oauth, grant="client_credentials", clientSecret="s3cret")),
    api("pw", dict(oauth, grant="password", username="ada", password="pw")),
    api("code", dict(oauth, grant="authorization_code")),
    api("badoauth", dict(oauth, grant="client_credentials", clientSecret="wrong")),
]
# a form with a DataGrid of a table read a page at a time (paging-grid.js)
items = {"name": "Items", "source": "api", "api": "open", "endpoint": "/paged/page", "recordsPath": "items", "itemPath": "item",
         "key": "id", "keyAuto": True, "stamps": False, "canCreate": False, "canUpdate": False, "canDelete": False,
         "pagingStyle": "page", "pageParam": "page", "sizeParam": "per_page", "pageSize": "10", "searchParam": "q",
         "fields": [{"name": "name", "type": "text"}, {"name": "color", "type": "text"}]}
grid_form = {"name": "Main", "width": 320, "height": 300, "props": {"title": "Items", "table": "Items"},
             "controls": [{"type": "DataGrid", "name": "grid", "x": 8, "y": 8, "width": 300, "height": 280,
                           "props": {"columns": ["name", "color"]}}]}
people = {"name": "People", "source": "api", "api": "open", "endpoint": "/open/people", "key": "uuid", "keyAuto": True,
          "stamps": False, "offline": True,
          "fields": [{"name": "name", "type": "text", "required": True}, {"name": "email", "type": "email"}, {"name": "joined", "type": "text"}]}
if len(sys.argv) > 3 and sys.argv[3] == "offline":
    json.dump({"format": 1, "app": {"name": "apitest", "startForm": ""}, "database": {"driver": "sqlite", "file": "apitest.db"},
               "apis": apis, "tables": [people], "forms": []}, open(sys.argv[2], "w"), indent=1)
    sys.exit(0)
json.dump({"format": 1, "app": {"name": "apitest", "startForm": "Main" if len(sys.argv) > 3 else ""}, "database": {"driver": "sqlite", "file": "apitest.db"},
           "apis": apis, "tables": [items] if len(sys.argv) > 3 else [], "forms": [grid_form] if len(sys.argv) > 3 else [],
           "secrets": [{"name": "shop_key", "label": "Shop API key", "help": "From the shop's Settings > API"},
                       {"name": "extra", "label": "Something else"}]}, open(sys.argv[2], "w"), indent=1)

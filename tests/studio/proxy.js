// tests/studio/run.sh: the proxy an app's requests go through (Project > Properties' Proxy,
// Db.setProxy): mockproxy.py answers for any address, saying what it was asked. PROXY (its
// address) and ENV ("env": http_proxy is set to it, for "the computer's") are put before it.
var problems = 0, checks = 0;
function expect(what, got, want) {
    checks++;
    if (JSON.stringify(got) !== JSON.stringify(want)) {
        problems++;
        Test.out("FAIL " + what + ": " + JSON.stringify(got) + ", not " + JSON.stringify(want));
    }
}
Db.setApis([{ name: "shop", baseUrl: "http://shop.test", headers: [], auth: { type: "none" } }]);
function via(path) {
    var r = Db.callApi("shop", "GET", path);
    return r.ok ? r.data.via + " " + r.data.url : "straight: " + (r.ok ? r.status : "failed");
}

if (ENV === "env") {
    Db.setProxy("");
    expect("blank: the computer's (http_proxy)", via("/env"), "proxy http://shop.test/env");
    Db.setProxy("", "shop.test");
    expect("  a host in noProxy goes straight", via("/env").indexOf("straight") === 0, true);
} else {
    Db.setProxy(PROXY);
    expect("an address: through it", via("/hello?a=1"), "proxy http://shop.test/hello?a=1");
    Db.setProxy(PROXY.replace("http://", "http://ada:pw@"));
    var s = Db.callApi("shop", "GET", "/secret/x");
    expect("  its user and password, when it asks", [s.ok, s.data && s.data.auth], [true, "Basic YWRhOnB3"]);
    Db.setProxy(PROXY, "intranet.example, .test");
    expect("  noProxy: a domain's hosts go straight", via("/x").indexOf("straight") === 0, true);
    Db.setProxy("none");
    expect("none: straight", via("/x").indexOf("straight") === 0, true);
    Db.setProxy("");
    expect("blank, with no proxy on the computer: straight", via("/x").indexOf("straight") === 0, true);
}
Test.out(problems ? problems + " wrong of " + checks : "ok " + checks);

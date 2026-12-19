// tests/studio/run.sh: ${secret:NAME} (W95APP_SECRETS_FILE standing in for
// the keyring, W95_SECRET_EXTRA the environment's) against mockapi.py;
// run.sh puts `var BASE = ...;` before it. Prints what's wrong, then "ok N".
var problems = 0, checks = 0;
function expect(what, got, want) {
    checks++;
    if (JSON.stringify(got) !== JSON.stringify(want)) {
        problems++;
        Test.out("FAIL " + what + ": " + JSON.stringify(got) + ", not " + JSON.stringify(want));
    }
}
Test.hold(30);
expect("App.secret: the keyring's", App.secret("shop_key"), "k1");
expect("App.secret: the environment's, before the keyring's", App.secret("extra"), "from-env");
expect("App.secret: one that isn't set", App.secret("nothing"), "");
var r = Db.callApi("secretkey", "GET", "/key/products");
expect("an API's key from ${secret:...}", [r.ok, r.status], [true, 200]);
App.setSecret("token2", "s3cr3t-value-123", function (ok, error) {
    expect("setSecret: kept", [ok, error], [true, ""]);
    expect("and there at once", App.secret("token2"), "s3cr3t-value-123");
    App.http.get(BASE + "/echo", { headers: { "X-Custom": App.secret("token2") } }).then(function (r) {
        expect("App.http with it", r.data.headers["x-custom"], "s3cr3t-value-123");
        App.forgetSecret("token2");
        expect("forgetSecret", App.secret("token2"), "");
        Test.out(problems ? problems + " wrong" : "ok " + checks);
        Test.done();
    });
});

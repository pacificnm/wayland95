// tests/studio/run.sh: a test run's secrets (--test, no W95APP_SECRETS_FILE): App.setSecret
// answered and kept in the run only, a bad name answered too, App.forgetSecret
var got = null, bad = null;
App.setSecret("w95fixtest", "v1", function (ok, error) { got = [ok, error, App.secret("w95fixtest")]; });
App.setSecret("no way!", "v", function (ok, error) { bad = [ok, error]; });
Test.wait(300, function () {
    Test.equal(got, [true, "", "v1"], "setSecret answered in a test, kept in the run");
    Test.equal(bad, [false, "\"no way!\" isn't a secret's name (letters, digits, _ - and .)"], "a bad name: answered, not kept");
    App.forgetSecret("w95fixtest");
    Test.equal(App.secret("w95fixtest"), "", "forgotten");
    Test.done();
});

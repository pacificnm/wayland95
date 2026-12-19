// run again after api.js, with no browser: the authorization code's sign-in is still kept (in
// the keyring), so the request goes through without one (refreshed if it ran out), and the
// server hands out no new code; then signed out, which forgets it
var b = Db.callApi("code", "GET", "/oauth/products");
var handed = Db.callApi("open", "GET", "/stats").data;
var got = [b.ok, handed.authorization_code].join(" ");
Db.signOut("pw");
Test.out(got === "true 1" ? "ok" : "wrong: " + got + " " + JSON.stringify(handed) + " " + (b.error || ""));

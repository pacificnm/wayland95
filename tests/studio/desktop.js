// tests/studio/run.sh (win95apprun --test --url deskapp://start/1 desktop.w95proj):
// App.notify, App.tray and App.onUrl, as a test run sees them
var f = Test.form("Main");
Test.equal(App.url, "deskapp://start/1", "App.url: the address it started with");
Test.equal(f.got, ["deskapp://start/1"], "onUrl got it, given after the load event asked");
App.receiveUrl("deskapp://order/7");
Test.equal(f.element("urlLabel").text, "deskapp://order/7", "a later one");

var answers = [];
var id = App.notify("Backup done", "12 files copied.", { actions: ["Open", "Later"] }, function (a) { answers.push(a); });
Test.check(id > 0, "notify gives its number");
Test.notificationAction("Later");
App.notify("Second", "", function (a) { answers.push(a === null ? "closed" : "clicked:" + a); });
Test.notificationAction(null);
Test.equal(answers, ["Later", "closed"], "the functions get the action, or null when closed");

var tray = [];
App.tray.show({ toolTip: "Desk App is running", menu: ["Open", "-", "Quit"] }, function (what) { tray.push(what); });
Test.check(App.tray.visible, "the tray icon is shown");
Test.trayChoose();
Test.trayChoose("Open");
Test.equal(tray, ["click", "Open"], "its click and menu items come to the function");
App.tray.hide();
Test.check(!App.tray.visible, "and hidden");
// with no function: a click shows the start form
App.tray.show({});
f.close();
Test.wait(200, function () {
    Test.trayChoose();
    Test.wait(200, function () {
        Test.check(App.form("Main") !== null, "a click with no function opens the start form again");
        Test.done();
    });
});

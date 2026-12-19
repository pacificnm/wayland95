// tests/studio/run.sh: an app's help (help.help/ beside help.w95proj) in a test run: what it
// has, the Help menu's Contents (Action: showHelp), a page by its title
Test.equal(App.hasHelp, true, "it has help");
Test.equal(App.helpPages(), [{ file: "index.md", title: "Help Test Help" }, { file: "paying-a-bill.md", title: "Paying a Bill" }],
           "its pages, the first one first, with their headings");
var f = Test.form("Main");
Test.click(f, "menu1", "helpContents");
Test.equal(App.testHelpShown(), ["index.md"], "Help > Contents shows the first page");
Test.equal(App.showHelp("Paying a Bill"), true, "a page by its title");
Test.equal(App.testHelpShown(), ["index.md", "paying-a-bill.md"], "what was shown");
Test.done();

[Contents](index.md) | Previous: [Keeping Versions: Source Control](source-control.md) | Next: [Plans and Specs](plans.md)

# Help for Your App

An app can come with its own help: pages that tell the people using it
what each form is for and how to do things. You write them in the
**Markdown Editor**, the Assistant (or Claude) can write them for you,
and the program shows them in the **Markdown Reader** when someone
presses **F1** or chooses **Help > Contents**.

## Writing the pages

**Project > Add Help Page** (or right-click **Help** in the Project
window) makes the help's first page, `index.md`, headed with the app's
title, and opens it in the Markdown Editor. That's the page **F1**
shows. Write what the app is for, and how to get started.

Choose **Add Help Page** again for each page after that. Give it a title
("Paying a Bill"): the Studio makes the page (`paying-a-bill.md`), puts a
link to it under **Contents** on the first page, and opens it.

The pages are listed under **Help** in the Project window:

| In the Project window | |
|---|---|
| Double-click a page | Edit it in the Markdown Editor. |
| Right-click a page | **Edit**, **Show as the App Does** (in the Markdown Reader, titled as the app's help will be), **Remove**. |
| Right-click **Help** | **Add Help Page**, **Show the Help**, **Open the Help Folder**. |

The pages are kept beside the project, in a folder named after it:
`money.w95proj` keeps its help in `money.help`. Link one page to another
the usual Markdown way, `[Paying a Bill](paying-a-bill.md)`. A picture
(a screenshot of a form, say) goes in the same folder and on the page
with `![The Bills form](bills.png)`.

If a page is open in the Markdown Editor when the Studio or the
Assistant changes it, the editor reads it again (and asks first if you
have changes of your own there).

## Having the Assistant write them

Ask the Assistant (or Claude) for help pages: "Write help for this app:
a first page, and a page for each form". It reads the project, writes
the pages with its **help_pages** tool, and they appear in the Project
window as it goes. Open them in the Markdown Editor to read them over
and change what you like.

## Showing the help in the app

- **F1** on any of the app's forms shows the first page, when it has help.
- A **Menu** element's new **Help** menu has **Contents**, whose
  **Action** is **Show the help (F1)**. Any menu item or tool button can
  have that Action; its **Form** isn't needed.
- In code: `App.showHelp()` shows the first page, and
  `App.showHelp("paying-a-bill")` another (by its file or its title).
  It returns `false` if there's no such page. `App.hasHelp` says whether
  the app has help, and `App.helpPages()` lists the pages:
  `[{ file, title }]`.

Make Program puts the pages and their pictures into the program, so the
help goes wherever the program goes. A test run (`run_test`) doesn't
open the Reader; `App.testHelpShown()` lists the pages it would have
shown.

[Contents](index.md) | Previous: [Keeping Versions: Source Control](source-control.md) | Next: [Plans and Specs](plans.md)

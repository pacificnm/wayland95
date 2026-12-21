[Contents](index.md) | Previous: [Help for Your App](help-pages.md) | Next: [Reference](reference.md)

# Plans and Specs

Before an app is built, and while it is, it helps to write down what it's
for: a **plan** (the steps, in order, ticked off as they're done) and a
**spec** (what each table and form holds and does). Keep them in the
project's folder as Markdown files, edit them in the **Markdown Editor**,
and write them together with the Assistant: it reads and writes the same
files, and builds the app from them when you ask.

## The Files list

The Project window lists, under **Files**, what's in the project's
folder: plans, specs, notes, sample data, pictures, and the folders they
are in. The project file itself and its database aren't listed (they
change only through the Studio), nor are the Assistant's chats or hidden
files. The list follows what's there: a file the Assistant writes, or one
you save in the Markdown Editor or copy in with the File Manager, shows up
by itself.

![The Files list, and a Markdown file's menu](images/files-list.png)

| In the Files list | |
|---|---|
| Double-click a Markdown file (`.md`) | Edit it in the Markdown Editor. |
| Double-click another file | Open it in its own program (the File Manager's choice). |
| Click a folder's **+** (or double-click the folder) | Show what's in it; **-** hides it again. |
| Right-click a Markdown file | **Edit**, **View** (in the Markdown Editor's Reading View), **Ask the Assistant About It**, **Rename**, **Delete**. |
| Right-click another file | **Open**, **Ask the Assistant About It**, **Rename**, **Delete**. |
| Right-click a folder | **Open** or **Close**, **New Plan**, **New Spec**, **New Markdown File** and **New Folder** in it, **Open in the File Manager**, **Rename**, **Delete**. |
| Right-click **Files** | **New Plan**, **New Spec**, **New Markdown File**, **New Folder**, **Open the Project's Folder**, **Refresh**. |

**Delete** moves the file (or the folder, with what's in it) to the
Trash, after asking, so it can be put back from there.

A new project has no folder until it's saved: the first new file asks
where to save the project.

## A new plan or spec

**Project > New Plan** (or **New Spec**, or right-click **Files**) asks
for a title, "Vinyl Ripper Plan" say. The Studio names the file after it
(`vinyl-ripper-plan.md`), starts it with headings to fill in, and opens
it in the Markdown Editor:

- A **plan** has *Goal*, *Steps* (a check list) and *Open questions*.
- A **spec** has *Purpose*, *Data*, *Forms*, *Rules* and *How we'll know
  it works*.
- **New Markdown File** is a page with only its title.

Made in a folder (right-click the folder), it goes in that folder.

## Writing it with the Assistant

The Assistant (**View > Assistant**, **Ctrl+Shift+A**) reads and writes
the files in the project's folder with its **project_files** tool. When
it writes a file that's open in the Markdown Editor, the editor reads it
again at once; if you have changes of your own there that aren't saved,
it asks first. Save in the Markdown Editor (**Ctrl+S**) before asking the
Assistant to change the same file, so it reads what you wrote.

- With the Assistant open, **New Plan** and **New Spec** start a question
  in its box: *Write the plan in vinyl-ripper-plan.md:*. Finish it with
  what the app is for ("an app that records my records and makes tagged
  MP3s for the car") and press **Enter**.
- **Ask the Assistant About It** (right-click a file) opens the Assistant
  with *About PLAN.md:* in its box: "About PLAN.md: add a step for
  backing up the database", "About specs/library.md: is anything
  missing?".
- Anything else works too: "Read PLAN.md and build step 3", "Tick off
  the steps that are done", "Write a spec for the Settings form in
  specs/settings.md".

Write your own changes in the Markdown Editor, save, and ask the
Assistant to go on from there: the plan is the place you and it agree on
what comes next.

Claude Code, with the Studio's tools ([Building Apps with
Claude](claude.md)), has the same **project_files** tool and works on the
same files.

## Where they're kept

In the project's folder, beside `name.w95proj`, wherever you like: at
the top (`PLAN.md`), or in folders of their own (`specs/`, `notes/`).
They aren't part of the program **Make Program** makes; they're kept with
the project, and **File > Source Control** keeps them in its repository
with the rest.

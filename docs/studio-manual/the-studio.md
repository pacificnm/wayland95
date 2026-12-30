[Contents](index.md) | Previous: [Building Your First App](first-app.md) | Next: [The Data Designer](data-designer.md)

# The Studio Window

![The Studio](images/form-designer.png)

## Its parts

- **The menu bar and the tool bar**, at the top. The tool bar's buttons
  are the commands used most: **New**, **Open** and **Save** (the
  project), **Add Form**, **Add Table**, **Undo**, **Redo**, **Start**
  and **End** (running the app), **Make Program**, and **Assistant**
  (the Assistant's pane, at the right).
- **The Toolbox**, on the left while a form is open: the elements that
  can go on a form. Click one, then drag out where it goes on the form;
  or double-click it to put one in the middle of the form. **Pointer**
  goes back to selecting.
- **The middle**: what's open. A form, in the form designer (**Object**)
  or its code (**Code**); or a table, in the Data Designer (**Design**)
  or its records (**Data**).
- **The Project window**, top right: the project's **Forms**, **Tables**,
  **Help** pages, and **Files** (what else is in its folder: plans,
  specs, notes; see [Plans and Specs](plans.md)). Click a form or a table to open it; right-click it
  for what can be done with it (a form: **View Object**, **View Code**,
  **Startup Form**, **Remove**; a table: **Design**, **Data**, **Add a
  Form for It**, **Remove**). The form the program starts with says
  *(startup)*. Double-click a help page to edit it in the Markdown Editor
  (see [Help for Your App](help-pages.md)), and a Markdown file under
  **Files** to edit it there too.
- **The Properties window**, under it: everything about what's selected,
  a name on the left and a value on the right. The list at its top picks
  the form or another of its elements. A table's and its fields'
  properties are in the Data Designer instead.
- **Output**, at the bottom, once the app has been started: what the app
  prints (`console.log()`), what goes wrong in its code, and a crash.
  Select its text and press **Ctrl+C**, or right-click for **Copy All**
  ([Running and Making Programs](running.md#start)). The Assistant reads it too.
- **The Assistant**, at the right when it's shown (**Ctrl+Shift+A**):
  ask Claude or a model in Ollama to build or change the app (see
  [The Assistant](assistant.md)).
- **The status bar**: the project's file, and where its data is kept.

## The Properties window

Click a value to change it. A value with **▼** is picked from a list; one
with **...** opens a dialog (a colour, a font, a picture, a list of items,
the Menu Editor). Type in the others, and press **Enter**.

The keyboard works too: **Up** and **Down** move between rows, **F4** (or
**Alt+Down**) opens the current row's list or dialog. The box at the
bottom says what the selected property is for.

With several elements selected, a change goes to all of them that have
that property.

## The menus

**File**

| Command | Keys | What it does |
|---|---|---|
| New Project | Ctrl+N | An empty project (one form, Form1). |
| Open Project... | Ctrl+O | A project file (`.w95proj`). |
| Save Project | Ctrl+S | Save it (the first time: where). |
| Save Project As... | | Save it as another file. |
| Make Program... | | The app as a program file of its own. |
| Make Installer... | | A `.deb` installer: the program in the Start menu, its icon, its settings ([Make Installer](running.md#make-installer)). |
| Source Control... | Ctrl+Shift+G | The project in a git repository: commit, branches, GitHub ([Source Control](source-control.md)). |
| Exit | | Close the Studio (it asks about unsaved changes). |

**Edit**: **Undo** (Ctrl+Z) and **Redo** (Ctrl+Y) take back any change
to the project; **Cut**, **Copy**, **Paste** (Ctrl+X, C, V), **Delete**
(Del) and **Select All** (Ctrl+A) work on the elements of a form.

**View**

| Command | Keys | What it does |
|---|---|---|
| Object | Shift+F7 | The form, to design. |
| Code | F7 | The form's code. |
| QML Source | | What the form compiles to (to read). |
| Design, Data | | A table's fields, or its records. |
| Grid Dots | | Show the form's grid. |
| Grid of 4, 8, 16 | | How far apart the grid's dots are. |
| Output | | Show or hide the Output window. |
| Network | | The running app's requests of the web, and their answers ([Seeing what was sent](web.md#seeing-what-was-sent)). |
| Assistant | Ctrl+Shift+A | Show or hide the Assistant. |

**Project**

| Command | What it does |
|---|---|
| Add Form | A new form. |
| Add Table | A new table, in the Data Designer. |
| Add Help Page... | A page of the app's help, in the Markdown Editor ([Help for Your App](help-pages.md)). |
| New Plan... | A plan (Goal, Steps, Open questions) in the project's folder, in the Markdown Editor ([Plans and Specs](plans.md)). |
| New Spec... | A spec (Purpose, Data, Forms, Rules...) in the project's folder, in the Markdown Editor. |
| Add Form for (a table) | For the table that's open: a form with an element for each of its fields, a grid, and New, Save and Delete. |
| Remove | The form or table that's open. |
| Database... | Where the data is kept: SQLite, MySQL or PostgreSQL ([Where the data is kept](data-designer.md#where-the-data-is-kept)). |
| Import Tables... | The tables a database has already, into the project. |
| APIs... | The web APIs the project uses, and how to sign in to each ([Web APIs as tables](data-designer.md#web-apis-as-tables)). |
| Add API Table... | An API's endpoint, as a table. |
| Import API Description... | An OpenAPI, Swagger, GraphQL or Postman description: the API, its keys and its tables at once. |
| Secrets... | The keys and passwords the app needs, kept in the keyring ([Secrets](web.md#keys-and-passwords-secrets)). |
| Properties... | The program's name, title, version and startup form; its own web address (`myapp://`); a proxy; the AI Chat's API key ([The project's settings](running.md#the-projects-settings)). |

**Format** lines up the selected elements: **Align Lefts**, **Rights**,
**Tops**, **Bottoms**; **Make Same Width**, **Height** (as the one
selected last); **Center in Form** across or down; **Bring to Front**,
**Send to Back**.

**Run**: **Start** (F5), **End**, **Check for Problems** (compile the
project and list what's wrong, without running it), and **Run Tests**
(every test kept with the project, PASS or FAIL each in Output:
[Testing Your App](testing.md#tests-kept-with-the-project)).
**Toggle Breakpoint** (F9), **Clear All Breakpoints**, **Pause on Errors**,
**Pause** and the steps: [Breakpoints](code.md#breakpoints-pausing-to-look).

**Help**: this manual (**Contents**: F1, and its main chapters, AI Chat,
Reference and Testing included), **Open the Book Club Sample**, **Build Apps with Claude...**
(how to give Claude Code the Studio's tools), **The Assistant**, and
**About Wayland Studio**.

## The keyboard

| Keys | |
|---|---|
| F1 | This manual. |
| Ctrl+N, Ctrl+O, Ctrl+S | New, Open and Save the project. |
| F5 | Start the app; when it's paused, go on. |
| F9 | A breakpoint on the line of code the cursor's on, or off it. |
| F8, Shift+F8, Ctrl+Shift+F8 | Paused: step into, over, out. |
| F7, Shift+F7 | A form's code; the form itself. |
| F4 | In the Properties window: the current row's list or dialog (a Menu's Menus: the Menu Editor). |
| Ctrl+Z, Ctrl+Y | Undo, Redo. |
| Ctrl+X, Ctrl+C, Ctrl+V, Del, Ctrl+A | Cut, Copy, Paste, Delete and Select All the form's elements. |
| Arrow keys | Move the selected elements (Shift: resize them). |
| Ctrl+Space | In the code window: what can come next. |
| Ctrl+Shift+A | The Assistant. |
| Ctrl+Shift+G | Source Control. |

![The Help menu](images/help-menu.png)

## Projects and files

A project is one file, `name.w95proj`: its tables, forms, code and
settings, as text (JSON). Pictures you use stay where they are and are
put inside the program when it's made. A SQLite database is a file beside
the project (`data.db` unless you name another). Beside it too, named
after the project:

- `name.help/`: the app's help pages ([Help for Your App](help-pages.md)).
- `name.chats/`: the Assistant's conversations ([The Assistant](assistant.md#chats-are-kept-with-the-project)).

Anything else you keep there (plans, specs, notes, sample data) is listed
under **Files** in the Project window ([Plans and Specs](plans.md)).

Keep the whole folder in a repository (**File > Source Control**) and
all of it is kept together. The Studio asks before
closing or opening another project if there are unsaved changes; the
title bar has a `*` while there are.

[Contents](index.md) | Previous: [Building Your First App](first-app.md) | Next: [The Data Designer](data-designer.md)

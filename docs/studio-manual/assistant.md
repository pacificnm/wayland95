[Contents](index.md) | Previous: [Building Apps with Claude](claude.md)

# The Assistant

The Assistant builds your app with you, in the Studio's own window. You
say what you want, and it changes the open project: tables, forms, the
code for their events. It can be Claude, paid for by your Claude
subscription or by an API key, or a model running on this computer in
*Ollama*, so that nothing you ask, and nothing in your project, leaves it.
**Use** at the top of the pane picks which.

It uses the same tools Claude does (see
[Building Apps with Claude](claude.md)), and the Studio checks every
change before it's made, the same way.

It sees what you see when you run the app: the Output window (what the
app printed, the mistakes in its code, a crash) and View > Network (each
request, in full). Say "it crashed when I clicked Save" or "the weather
doesn't show" and it reads them before working out why.

## Opening it

**View > Assistant** (**Ctrl+Shift+A**), or **Assistant** on the tool
bar. It opens on the right of the window, and the window grows to make
room for it. **✕** on its title bar closes it; what you said to it is
still there when you open it again.

## Claude

**Use: Claude (your subscription)** works with a Claude Pro or Max
account, the way Claude Code does in VS Code: the Studio runs *Claude
Code* (the `claude` program) and gives it only the Studio's tools. Claude
Code has to be installed and signed in, and the pane says if it isn't:

1. Install Claude Code (claude.com/claude-code). If VS Code's Claude Code
   extension is installed, the Studio uses the `claude` that comes with it.
2. Press **Sign In** (or open Terminal and run `claude`), type `/login`
   and sign in with your Claude account. **↻** checks again.

The Studio never sees your sign-in: Claude Code keeps it.

**Use: Claude (API key)** pays with an Anthropic API key instead. Put it
in **Options > API key** (`${env:NAME}` takes it from an environment
variable), or leave that blank to use `ANTHROPIC_API_KEY`. Claude Code is
still what runs, but it doesn't use its own sign-in.

**Model** picks Opus, Sonnet, Haiku or Fable; *Claude Code's choice* is
whatever Claude Code would use.

Claude may read the project, the manual, check the project, look at a
form and run a test without asking. Before it changes anything, it
shows you the change and waits: **Allow**, **Always Allow** (that tool,
for the rest of the chat) or **Don't**. **Options > Let Claude change the
project without asking** turns that off. **Stop** stops it at once.

| Option | |
|---|---|
| **Claude Code** | The `claude` to run. Blank: the one on your PATH, in `~/.local/bin`, or in VS Code's extension. |
| **API key** | (API key only) as above. |
| **Let Claude change the project without asking** | Every change is made without asking you first. Undo still takes them back. |

## What Ollama needs

Ollama, running, with a model that can use tools:

```
ollama pull qwen3:8b
```

The **Model** list shows Ollama's models that can use tools; **↻** reads
the list again after you install one. A model you choose is kept for the
next time.

Bigger models get more right. A model of 2 or 3 billion parameters
manages a table or one element at a time; ask it for one thing, check it,
then ask for the next. A model of 8 billion or more can build a whole
form. Models that can see pictures (Ollama calls them *vision* models)
look at the forms they make, as Claude does.

### Using the graphics chip

The Assistant sends the model a long message at every step (the
reference, the project, what's happened so far), and the computer's
graphics chip reads that several times faster than its processor does.
On a computer with AMD graphics built in (a Ryzen with Radeon), Ollama
has to be told to use it: **Control Panel > Services > Ollama >
Settings**, **Use the graphics built into the processor**, then
**Apply**. **Use less memory for long conversations** under it keeps
the conversation in about half the memory, for a bigger **Context**.

`ollama ps`, while a model is loaded, says `GPU` where it said `CPU`.

## Asking

Type in the box at the bottom and press **Enter** (or **Send**). The
project is saved first (a new project asks where), because the Assistant
works on its file. **Shift+Enter** starts a new line: the box grows to
six lines, then scrolls.

```
Add a table of books: a title (required), an author and a rating from 1 to 5.
```

As it works, each tool it uses is a line in the conversation: ✓ when it
worked, ✗ and why when it didn't (it's told why too, and tries again).
When it draws a form to look at it, you see the picture as well. The
Studio follows each change, as it does Claude's: with nothing unsaved,
the change is just taken, and **Undo** takes it back.

**Stop** stops it after the tool it's using finishes. Ask again to carry
on from there.

The conversation stays at its end while the answer comes in. Scroll up to
read something earlier and it stays where you are; scroll back to the
end (or press **Ctrl+End** in the box) and it follows again. **Page Up**
and **Page Down** in the box scroll the conversation too.

### Pictures and files

To show the Assistant a screenshot, copy it (Print Screen, or Copy in a
picture program) and press **Ctrl+V** in the box. The paperclip beside it
(**Attach...**) picks files of any kind, and files dragged onto the
conversation are attached too. Each is kept in the project's folder, in
`attachments/` beside the `.w95proj` (a pasted picture is
`screenshot-YYYYMMDD-HHMMSS.png`), and waits above the box until it's
sent: click one to open it, ✕ to take it off.

Pictures go with what's asked, for Claude to look at, and for a model in
Ollama that can see pictures (one with *vision*). Every file is named in
the request by its place in the project's folder, so the Assistant can
read it with its `project_files` tool, then or later. What you sent shows
in the conversation, and in the chat kept with the project.

## How it's kept on track

Small models make more mistakes than Claude does, so the Studio watches
what the Assistant does:

- It works on the open project only, and can't start the app or make a
  program: **Start** and **Make Program** are yours.
- Before it says it's done, the Studio checks the project (as **Run >
  Check for Problems** does). If something's wrong, it's told what and
  has to fix it.
- When it reads the reference again and again without changing
  anything, it's told to get on with it; when it runs a test that checks
  nothing, it's told the test shows nothing.
- If Ollama can't read what it sent (a whole form at once is a lot for a
  small model), it's asked again, to do it in smaller steps.
- If it makes the same call four times with the same result, it's
  stopped. Ask for a smaller step, or use a bigger model.
- After 40 steps it stops and asks. Say "go on" to let it carry on.

## Options

**Options** on the Assistant's second line:

| Option | What it does |
|---|---|
| **Ollama address** | Where Ollama is: `http://localhost:11434` unless you've moved it. |
| **Context (tokens)** | How much of the conversation the model reads at once (16384). More remembers more, and uses more memory. When the conversation is longer, the oldest results are cut short. |
| **Steps** | The most model turns one request may take (40). |
| **Let the model think before it acts** | For models that think (Ollama says *thinking*): better plans, but slower, and on a computer without a graphics card of its own often too slow to be worth it. |

## Chats are kept with the project

Every conversation is kept beside the project, as it goes: a project
`money.w95proj` keeps its chats in the folder `money.chats`, each one a
`.json` file (to open again) and a `.md` file you can read anywhere, or
keep in the project's repository with the rest of it.

| On the title bar | |
|---|---|
| **History** | The chats kept with this project, newest first: choose one to see it again and go on with it (with Claude or Ollama, whichever it was with). **Delete This Chat** takes the one shown away; **Open the Chats Folder** shows the files. |
| **New** | A new chat; the one before stays in History. |

Opening another project starts a new chat too (the last one stays with
its project). Pictures of forms aren't kept, only that one was shown.

The Assistant can read its earlier chats itself (the **assistant_chats**
tool), so you can say "as we decided yesterday about the Bills form..."
and it looks it up.

It can also read and write the other files in the project's folder (the
**project_files** tool): say "follow PLAN.md" or "use the sample data in
samples/" and it reads them; "write the notes to NOTES.md" or "make a
samples folder" and it does. Plans and specs you write together this
way are listed under **Files** in the Project window ([Plans and
Specs](plans.md)).
It can delete a file there too, but nothing outside that folder can be
read or changed, and the project file and its database only change
through its other tools.

It keeps the app's tests with the project too (**test_scripts**, in
NAME.tests/) and runs them all (**run_tests**), as **Run > Run Tests**
does ([Testing Your App](testing.md#tests-kept-with-the-project)).

## From a Terminal

The Assistant runs without the window too, to try models against each
other or from a script:

```
win95studio --assistant ~/Books/books.w95proj --model qwen3:8b "Add a Notes field to Books"
```

Each thing it does is a line of JSON; the last is
`{"kind":"done","steps":N}`. More than one request runs them in turn, in
one conversation. `--think`, `--steps N`, `--context N` and `--url URL`
are the options above; they aren't kept. `--chat new` keeps the
conversation with the project as the window does (its id is the last
line), and `--chat ID` goes on with a kept one. `--attach FILE` (as
many as you like) sends a file with the first request, as the paperclip
does.

## Things to know

- Its changes go to the project's file at once. Commit first (File >
  Source Control) if you want to keep a version from before.
- Tests it runs (`run_test`) work on a copy of the database, as Claude's
  do.
- The Assistant can be wrong more often than Claude. Look at what it
  made, and try the app, before you rely on it.

[Contents](index.md) | Previous: [Building Apps with Claude](claude.md)

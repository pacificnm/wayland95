[Contents](index.md) | Previous: [Apps That Use the Web](web.md) | Next: [When Something Isn't Right](troubleshooting.md)

# Running and Making Programs

## Start

**F5**, **Start** on the tool bar, or **Run > Start**: the Studio saves
the project, checks it, and runs it as a program of its own, starting with
the startup form. **End** (or closing all its windows) stops it.

![The Book Club, started from the Studio](images/app-running.png)

While it runs, the **Output** window (at the bottom of the Studio) shows
what its code prints with `console.log()`, and what goes wrong in its
code, named by form, event and line:

```
--- bookclub started ---
BooksForm, saveButton.clicked, line 3: ReferenceError: titelBox is not defined
--- ended ---
```

If the app crashes (it stops on its own, without being closed), Output
says so, and how, before it says it ended:

```
The app crashed: Segmentation fault (signal 11).
--- ended ---
```

**Clear** empties it; **View > Output** hides and shows it.

Its text can be selected and copied, to paste in a message or a bug
report: drag across it, or click in it and press **Ctrl+A**, then
**Ctrl+C**. **Copy All** on its title bar copies all of it, and a
right-click has **Copy**, **Copy All**, **Select All** and **Clear**.

The [Assistant](assistant.md) can read it too: say "it crashed" or "it
says there's an error" and it looks at what Output shows (and at View >
Network) before working out why. It reads what the Studio shows for that
project, the last 500 lines, so leave the Studio open on it.

The app started from the Studio uses the project's database: the same
records the Data view shows.

To stop the app at a line of its code and look at its variables, see
[Breakpoints](code.md#breakpoints-pausing-to-look).

### The Network window

**View > Network** shows every request the running app makes to the web,
its APIs' and `App.http`'s, as it makes them: when, which API, the
method, the answer's status (red when it failed) and how long it took.
Choose one to see it in full below: the address, the headers sent and
come back, and both bodies (JSON laid out to read). Keys and passwords
(`${secret:...}`, an API's sign-in, an `Authorization` header) show as
`••••••`. A request that was tried again (a busy server) says how many
times. It starts empty each time the app starts; **Clear** empties it.

To copy, choose a request and press **Ctrl+C** (it copies all of it, as
the lower half shows it), or select part of the lower half and press
**Ctrl+C**. A right-click on a request has **Copy Request**, **Copy
Address**, **Copy Answer** (its body) and **Copy All Requests**; on the
lower half, **Copy**, **Copy All** and **Select All**. **Copy All** on the
tool bar copies every request in full. Keys and passwords stay hidden in
what's copied, as they are on the screen.

**Copy as Test Mocks** copies what the app was answered as a test's own
answers, one `Test.mockApi` (or `Test.mockHttp`) line for each request
(the last answer to it), ready to paste at the start of a test: run the
app against the real API once, and its tests then run the same with no
server at all ([Testing without the server](web.md#testing-without-the-server)).

![The Network window](images/network-window.png)

## Check for Problems

**Run > Check for Problems** compiles the project without running it, and
lists what would stop it: a form or an element with a name it can't have,
two elements with one name, a picture that can't be read, an item that
opens a form that isn't there, code that doesn't make sense as
JavaScript. Start and Make Program check the same things first.

It also says which keys and passwords are written in the project (an
API's key, the AI Chat's, the database's password): they'd be inside any
program made from it. They don't stop it running; making them
[secrets](web.md#keys-and-passwords-secrets) keeps them out.

## Make Program

**Make Program** (the tool bar, or **File > Make Program...**) asks where
to put the program, and writes it there:

![Where the program goes](images/make-program.png)

![Made](images/make-done.png)

The program is one file: Wayland 95's app runner, with your app (its
forms, tables, code and pictures) on its end, much as a Visual Basic
program needed its runtime. It runs by itself on any Wayland 95: copy it,
double-click it, put it on the desktop or in the Start menu.

A program made from a project that keeps its data in SQLite keeps its
own file, in `~/.local/share/<its name>` (`~/.local/share/bookclub`), made
when it first starts. It doesn't take the project's records with it. A
program whose project uses a MySQL or PostgreSQL server uses that server.

When a program starts, it brings its database up to its tables: a table
or a field that's new in the project is added, and records already there
stay. Nothing is ever deleted, or changed to another type.

## Make Installer

**File > Make Installer...** makes a Setup package for the program: a
`.deb` file that installs it on any Wayland 95, with its own place in
**Start > Programs**, the way Win95 programs came with a Setup.

- **Start menu folder**: Accessories, Games, Office, Multimedia... the
  folder in Start > Programs it goes in.
- **Description**: a line on what it does (the Start menu's tooltip and
  Setup show it).
- **Publisher** and **Email**: who it's from (your name or your
  company's).
- **Icon**: a picture of yours, made square, for the Start menu and the
  taskbar, and its tray icon when `App.tray.show` doesn't say one. None:
  the plain program icon.
- **Start when signing in**: the program starts as anyone signs in to the
  computer (for one that works in the tray). Each person can turn that
  off for themselves, in **Control Panel > Startup**, or the program can
  with `App.startAtLogin = false` (a setting of its own, say).
  `App.atLogin` is true when it was started that way: a program can stay
  in the tray then instead of opening its window.
- **Updates from**: a web address (optional) where a little JSON says
  the newest version, `{ "version": "1.3", "url": "https://.../bookclub_1.3_amd64.deb",
  "notes": "What's new" }`. A little after it starts, at most once a day,
  the installed program looks there, and when that version is newer than
  its own, a notification says so, its **Download** opening the address.
  `App.checkForUpdate(function (r) { })` does the same from code: `{ ok,
  newer, version, current, url, notes, error }`.

**Make...** asks where to save it, named for the program, its version
and the computer it's for (`bookclub_1.0_amd64.deb`). The project keeps
these settings, for the next time.

To install it, open the `.deb` (double-click it in the File Manager):
Setup says what it is, who it's from, how big it is and where it goes,
and **Install** installs it, asking for your password. **Add/Remove
Programs** in the Control Panel takes it off again. Make a new installer
when the program changes, with a higher **Version** (Project >
Properties): installing it replaces the old one. As with Make Program,
each person's data stays theirs, in `~/.local/share/<its name>`.

From a script or a build, `win95studio --make-installer bookclub.w95proj -o
bookclub.deb` makes the same package with the settings the project kept.

## The project's settings

**Project > Properties...**:

![Project Properties](images/project-properties.png)

- **Program name**: the program file's name, and its data folder's.
  Small letters, digits, `-` and `_`.
- **Title**: what people see.
- **Version**: what `App.version` says.
- **Startup form**: the form the program opens with.
- **Address**: a word of the program's own (`orders`): `orders://...`
  addresses, opened anywhere on the computer, open the program and come
  to `App.onUrl` ([On the desktop](code.md#on-the-desktop-notifications-the-tray-addresses)).
  Made with **Make Installer**, the program is what opens them.
- **Proxy**: the proxy server its requests go through (its APIs', `App.http`'s,
  `App.ai`'s). Blank: the computer's (`https_proxy`, `http_proxy`,
  `no_proxy`); `none`: no proxy, even if the computer has one; or an
  address with its port, `http://proxy.example:3128` or
  `socks5://host:1080`, with a user name and password before the host if
  it wants one (`http://ada:${secret:proxy_password}@proxy.example:3128`).
  Requests to this computer (`localhost`) never go through it.
- **API key** (AI Chat): the Anthropic API key every AIChat in the app
  uses, and **Test** to try it: see [An AI Chat in Your App](ai-chat.md#the-key).

**Project > Database...** says where the data is kept: see [The Data
Designer](data-designer.md).

[Contents](index.md) | Previous: [Apps That Use the Web](web.md) | Next: [When Something Isn't Right](troubleshooting.md)

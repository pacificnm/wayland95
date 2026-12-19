# Keeping Versions: Source Control

**File > Source Control** (**Ctrl+Shift+G**) keeps each version of the
project in a git repository: what changed and when, going back, branches
to try things on, and the project on GitHub. The desktop's **Repositories**
program does the work (the Studio asks it), so what you do here shows
there too, and the other way round.

## A new repository

A project whose folder isn't in a repository yet says so. **Start a
Repository** makes one in the project's folder, on a branch called
`main`, with a `.gitignore` that leaves out what's made from the project
(the program and its installers) and the app's own data (its SQLite
file): a repository keeps the project, not your records.

Nothing is kept until you commit.

## Changes: committing

**Changes** lists the files changed since the last commit: new,
modified, deleted, renamed, or conflict (see Merging below). Click one to
see what changed in it: added lines green, taken-out ones red.

Each file has a box: only the ticked ones go into the commit. Type what
changed in a line in the first box (more below it if need be) and press
**Commit to main** (or whichever branch you're on). The project is saved
first, so what's committed is what you see.

git records your name and email with each commit. If it doesn't know
them yet, the Studio says how to set them.

## On GitHub

A repository only on this computer shows **Not on GitHub yet**: give it a
name, keep **Private** ticked (or not), and press **Publish to GitHub**.
It's made with your GitHub sign-in in Repositories (the `gh` command's)
and everything committed is pushed.

Then, on the tool bar:

| | |
|---|---|
| **Push** | Sends your commits to GitHub (the number is how many are waiting). A new branch is sent and followed from then on. |
| **Pull** | Brings GitHub's commits here (the number is how many). It only lines up: if both have changed, merge `origin/<branch>` in instead (Branches). |
| **Fetch** | Asks GitHub what's new without changing anything here. |
| **Open in Repositories** | The Repositories window, on this repository: issues, pull requests and the rest. |

If git can't sign in to GitHub, the Studio offers to use your GitHub
sign-in for git too.

## Branches and merging

**Branches** lists the branches: click one to switch to it (the project
is saved first, and the Studio shows the branch's version of it). **New
branch** makes one from where you are and switches to it; your changes
that aren't committed come along.

**Merge** brings another branch (or one on GitHub, `origin/...`) into
the one you're on. When both changed the same lines of a file, the merge
stops: **Changes** shows a yellow bar and the files marked *conflict*.
In each, keep what's right between the `<<<<<<<` and `>>>>>>>` lines and
take those lines out, then commit. **Abort Merge** puts everything back
as it was before.

## History

**History** lists the commits, newest first. Click one to see what it
changed.

## Pull requests

**Pull Request** asks for the branch you're on to be merged on GitHub,
where it can be looked over first: a title, what it does and why, and
the branch to merge into (empty: the repository's main branch). The
branch is pushed first. **Open It** shows it on GitHub.

## The Assistant and Claude

The Studio's tools have **source_control** too, so the Assistant (or
Claude Code) can see what's changed, commit, make a branch, merge or
open a pull request when you ask it to.

## For other programs

Repositories offers all of this over D-Bus to any program:
`org.wayland95.Repositories` on the session bus (D-Bus starts
Repositories, without a window, when it isn't running). Each method takes
a folder and answers JSON:

| Method | |
|---|---|
| `Status(folder)` | `{ repo, root, branch, upstream, ahead, behind, noCommits, merging, slug, files: [{ path, kind }] }` |
| `Commit(folder, message, files)` | `{ commit, branch }` (files `[]`: all of them) |
| `Push`, `Pull`, `Fetch`, `AbortMerge(folder)` | |
| `Branches(folder)` | `{ current, branches, remote }` |
| `SwitchBranch(folder, name, create)` | |
| `Merge(folder, branch)` | `{ conflicts }` when it stopped |
| `History(folder, count)` | `{ commits: [{ hash, short, author, date, when, subject }] }` |
| `Diff(folder, file)`, `ShowCommit(folder, hash)` | `{ text }` |
| `Init(folder)`, `Publish(folder, name, private, description)` | `{ url }` |
| `CreatePullRequest(folder, title, body, base)` | `{ url }` |
| `Show(folder)` | The Repositories window, on that repository |
| signal `Changed(root)` | A repository changed |

Every answer has `ok` and `error`. From a shell:

```
gdbus call --session -d org.wayland95.Repositories -o /org/wayland95/Repositories \
    -m org.wayland95.Repositories.Status ~/money
```

[Contents](index.md) | Previous: [The Assistant](assistant.md) | Next: [Help for Your App](help-pages.md)

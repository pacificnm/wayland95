[Contents](index.md) | Previous: [The Data Designer](data-designer.md) | Next: [Writing Code](code.md)

# Forms and Elements

A form is one window of your app. You draw it in the form designer, out of
elements from the Toolbox, and set each one up in the Properties window.
What you see on the canvas is drawn by the same code the program uses, so
it's what you get.

![The form designer](images/form-designer.png)

## Designing a form

- **Putting an element on the form**: click it in the Toolbox, then drag
  out the box it goes in on the form. Or double-click it in the Toolbox
  for one in the middle of the form.
- **Selecting**: click an element. **Ctrl+click** adds one to the
  selection (or takes it out); drag a box on the form's empty space for
  every element inside it. The selected element shows small black
  handles; the last one selected is the one the Properties window shows.
- **Moving**: drag it, or press the arrow keys. It lands on the grid's
  dots (8 pixels apart; **View** has 4 and 16); hold **Alt** while
  dragging to place it freely.
- **Sizing**: drag a handle, or **Shift**+arrow keys. The form's own
  handles (at its right and bottom edges) size the form.
- **Delete**, **Cut**, **Copy**, **Paste**, **Undo**: the Edit menu, or
  their keys. A pasted element gets a name of its own.
- **Lining up**: select several, then the **Format** menu.
- **Right-click** an element for **View Code**, **Bring to Front**,
  **Send to Back**, and the edit commands.
- **Double-click** an element to write the code for its first event.

An element that isn't **Visible** is still shown on the canvas, hatched,
so you can select it.

## The form's properties and events

Click the form's empty space (or its title) to select it.

| Property | What it is |
|---|---|
| (Name) | The form's name: `App.openForm("BooksForm")`. |
| Caption | The text in its title bar. |
| BackColor | Its colour. Blank: the desktop's. |
| Picture | A picture, tiled behind its elements. |
| DataTable | The table whose records it shows, one at a time, in its elements with a DataField. |
| Resizable | Whether its window's size can be changed. |
| MinWidth, MinHeight | The smallest it can be made (0: 120 by 60). |
| ShowErrors | When Save is refused, a message box lists what's wrong (the elements are marked in red either way). |
| Width, Height | Its size inside the frame. |

Its events (in the code window, Object *Form*): **load** (it has opened),
**current** (another record is showing, or a new one), **saved**,
**validationFailed** (Save was refused: `form.errors` has why),
**unload** (it's closing). **(General)** holds the form's own functions
and properties.

## Forms and data

Give a form a **DataTable** and its elements a **DataField**, and they
show and edit the form's record: one record of the table at a time.
**Project > Add Form for** (a table) draws all of it for you.

- An element with a DataField shows that field of the record, and what's
  typed or picked in it goes into the record.
- **Save** (`form.save()`) sends the record through the table's rules. If
  they refuse it, the elements of the fields that were refused get a red
  frame, with the message as their tool tip.
- A **DataGrid** on the form lists the table; choosing a row shows that
  record.

Each kind of field has the element that suits it: see the table in [The
Data Designer](data-designer.md).

## Properties every element has

| Property | What it is |
|---|---|
| (Name) | What code calls it: `nameBox.text`. Starts with a small letter. |
| Visible | Whether it's shown. Code can change it: `nameBox.visible = false`. |
| Enabled | Whether it can be used (it's drawn grey when it can't). |
| ToolTipText | What it says when the pointer rests on it. |
| Left, Top, Width, Height | Where it is on the form, and its size. |
| TabControl, TabPage | The page it's on, on a form with [Tabs](#tabs). |
| AnchorAcross, AnchorDown | What it does when the form gets wider or taller ([Forms that resize](#forms-that-resize)). |

Most also have **ForeColor**, **BackColor**, **FontName**, **FontSize**,
**FontBold**, **FontItalic** and **FontUnderline** (blank or 0: the
desktop's), and the ones that can show a field have **DataField**.

### Forms that resize

When the window's size changes, each element does what its anchors say:

| AnchorAcross | AnchorDown | |
|---|---|---|
| Left | Top | It stays where it is (as they all do unless you say otherwise). |
| Right | Bottom | It keeps its distance from that edge: OK and Cancel. |
| Stretch | Stretch | It gets wider or taller with the form: a DataGrid. |
| Center | Center | It moves half as far, so it stays in the middle. |
| Proportional | Proportional | It shares the room with what's beside it: two lists side by side each get half of it. |

A usual form: the DataGrid with **Stretch** both ways, the boxes under it
with AnchorDown **Bottom**, and the buttons at the right with AnchorAcross
**Right**. Select several elements to set theirs together. A Menu and a
ToolBar are always as wide as the form.

The Studio does the same when you size the form there, so its elements
keep their places. The form's **MinWidth** and **MinHeight** stop the
window from being made too small for what's on it; code that puts an element
somewhere else is respected, and the anchors go on from there.

What's on a page of [Tabs](#tabs) goes by the Tabs' size instead of the
form's: with the Tabs on Stretch, a button on **Right** follows the Tabs'
right edge.

## The elements

### Label

Text on the form. **Caption**, **Alignment** (Left, Center, Right),
**WordWrap**, **BorderStyle** (None, Single, Sunken). Event: **clicked**.

With a **DataField**, a label shows that field's value instead of its
Caption: on the canvas it says `[field]`. For a caption beside a box,
leave the label's DataField blank and give the box one.

### TextBox

A box to type in. **Text**, **MultiLine** (several lines, with a scroll
bar), **Locked** (it can be read and copied but not changed),
**Password** (dots for what's typed), **MaxLength** (0: no limit),
**Alignment**. Events: **changed** (the text was edited), **accepted**
(Enter was pressed), **gotFocus**, **lostFocus**.

### NumberBox

A number to type, or to step with its two small arrows (hold one to keep
going), the **Up** and **Down** keys, **Page Up** and **Page Down** (ten
steps) or the mouse wheel. For bit rates, track numbers, copies, amounts.

| Property | What it is |
|---|---|
| Value | What it starts with. |
| Min, Max | The least and the most it can be: 0 and 100 unless you say. A number typed outside them is brought inside when you leave the box. |
| Step | How far an arrow moves it. |
| Decimals | How many figures after the point: 2 for money. |
| Thousands | Commas in big numbers: `12,500`. |
| Suffix | A word after the number: `kbps`, `ms`, `%`. |
| Locked | It can be read but not changed. |

With a **DataField** it shows and changes a number field, and can be left
empty (`numberBox1.blank`). Events: **changed** (`numberBox1.value`) and
**accepted** (Enter).

### Button

A push button. **Caption**, **Icon** (one of Wayland 95's icons, left of
the Caption, or alone with no Caption: **…** opens the Icon chooser,
below), **Default** (the button Enter presses: drawn with a black frame, or in the accent color with a flat skin).
Event: **clicked**.

### CheckBox

A box to tick. **Caption**, **Value** (ticked or not). With a DataField,
it shows a Yes/No field. Event: **clicked**.

### OptionButton

One of a group of round buttons, of which one is chosen. **Caption**,
**Value**, **Group** (option buttons with the same Group clear each
other), **OptionValue** (what a DataField gets when this one is chosen;
blank: the Caption). Event: **clicked**.

### ComboBox

A drop-down list. **List** (the items, one on each line), **ListIndex**
(the item chosen to start with: 0 is the first, -1 none). With a
DataField the list comes from the field: a Choice field's choices, a
Lookup's records (the field then holds the chosen record's id), Yes/No.
Event: **changed**.

### ListBox

A list, several items showing. **List**, **ListIndex**. Events:
**changed**, **doubleClicked**.

### TreeView

Things inside things, opened and closed with their **+** and **-** boxes:
folders, or artist, album and track. What's in it comes from one of:

- **A table, with no code.** Its **DataTable**, and **GroupBy** the fields to
  group its records by, outermost first, one on each line (`Artist`, then
  `Album`). The records are shown by **LabelField** (the first field if it's
  blank), in order of **OrderBy**. It follows the table as records change.
- **Nodes**, typed in: one on each line, with two spaces in front of what's
  inside the line above.
- **Code**, in the form's load event, say:

```
treeView1.nodes = [
    { text: "Queen", icon: "people", children: [
        { text: "Jazz", children: [ { text: "Mustapha", file: "/music/1.mp3" } ] } ] },
    { text: "Rush", icon: "people" } ];
```

A node can hold anything else you give it (`file` there), and
`treeView1.selected` is the chosen node, with all of it. **LevelIcons** gives
each level one of Wayland 95's icons, outermost first (`people`, `book`,
`music`), and **OpenLevels** says how many levels are open to start with.

Click a node to choose it; double-click, or the **Left** and **Right** keys,
to open and close it. Events: **changed** (another node was chosen:
`treeView1.selected`, `path`, and with a table `record`, which is null for a
group), **doubleClicked** (or Enter), and **opening**.

For something big, like the folders of a disk, give a node `lazy: true`
instead of its children: it has a **+** all the same, and its first opening
runs the **opening** event, whose code reads what's in it:

```
var node = treeView1.openedNode;
treeView1.setChildren(node, App.listFolders(node.folder).map(function (f) {
    return { text: f.name, folder: f.path, icon: "folder", lazy: true };
}));
```

`treeView1.select(["Queen", "Jazz"])` chooses one from code (opening what
it's in), `expand` and `collapse` open and close one, `expandAll()` and
`collapseAll()` all of them. Code that changes what's inside `nodes` calls
`treeView1.refresh()` to show it.

### Frame

A captioned frame, to group elements. **Caption**. It's drawn behind the
others: elements on it don't move with it unless you select them too.

### Tabs

A **TabControl**: pages, one showing at a time, for a settings window or a
form with more on it than fits. **Pages** has their titles, one on each
line, and **CurrentPage** is the one it opens with.

**Click a tab on the form** to work on its page, then put elements there as
you would on the form: drawn, dragged or pasted onto a page, an element is on
that page, and dragged off, it's on the form again. (Its **TabControl** and
**TabPage** properties say which, and can be set there too.) Tabs drawn
around elements that are there already take them on their first page.

What's on the pages goes with the Tabs: moved, copied, deleted, hidden or
greyed with it. Pages put in another order keep what's on them; what was on a
page you take away goes to the last one. Tabs can be on a page of other Tabs.

As the program runs, a click on a tab shows its page, and so do the arrow
keys on the tabs and Ctrl+Tab from anywhere on the page. Its event is
**changed**: the person chose another page. In code:

```
tabControl1.currentPage = 1;            // the second page
if (tabControl1.page === "Colors")      // the showing page's title
    colorList.refresh();
```

Every element's Name works in code whichever page shows. OptionButtons
clear each other on their own page only. When Save is refused, the page
with the first element that's wrong shows by itself.

### Image

A picture. **Picture** (a file: it's put inside the program when it's
made), **SizeMode** (Stretch, Fit, Center, Tile), **BorderStyle**,
**BackColor**. Event: **clicked**.

### Shape

**Shape** (Rectangle, Rounded Rectangle, Oval, Horizontal Line, Vertical
Line), **FillColor**, **BorderColor**, **BorderWidth**. Drawn behind the
others.

### DataGrid

The records of a table in rows. **DataTable** (blank: the form's),
**Columns** (the fields to show, in order; blank: all), **Search** (only
records with this text in a text field), **OrderBy** (the field to sort
by), **Descending** (sorted the other way: Z to A, largest first),
**AllowSort** (a click on a heading sorts by it), **ShowFilters** (a
filter box under each heading), **ResizeColumns** (a heading's edge can
be dragged), **RowsPerPage** (so many rows to a page; 0, the default:
all of them in one list), **MultiSelect** (Ctrl+click and Shift+click
choose several rows), **MenuItems** (a menu for a right-click on the
rows, one item per line), **NegativeColor** (negative numbers in this
colour), **Summary**, **SummaryLabel** and **SummaryBold** (a totals row
under the rows), **RefreshOn** (other tables whose changes read the rows
again), **RowHeight** (taller rows, for pictures; 0 is a line of text's
height), **FollowForm** (choosing a row shows that record in the
form, when the grid lists the form's own DataTable). Events:
**rowSelected** (`grid.currentRow` is the record, `grid.currentId` its
id), **rowActivated** (a row was double-clicked), **sorted**,
**filtered**, **columnResized**, **pageChanged**, **selectionChanged**,
**menuOpening** and **menuItemClicked** (below).

The grid reads its table when the form opens, and again whenever the
table changes, whoever changed it.

A column is as wide as you say: put its width in pixels after its name
and a colon in **Columns** (`Title:180`, `Length:48`), and its format
after that (`Balance:96:money`, below). The columns with
no width share what's left between them (72 pixels each at least); with
more than fits, a scroll bar goes across under them.

#### Formats

A column's format says how its values look. Put it in **Columns** after
the name (and the width, if it has one): `Balance:96:money`,
`Rate:percent`, `Count:number`. From code, `grid.formats` gives them by
field and goes over what Columns says:
`grid.formats = { Balance: "money", Rate: "percent1" }`.

| Format | `-2717.63` shows | |
|---|---|---|
| `money` | `-$2,717.63` | thousands separators, two decimals, right-aligned |
| `money0` | `-$2,718` | no cents |
| `number` | `-2,717.63` | thousands separators, its own decimals, right-aligned |
| `number2` | `-2,717.63` | so many decimals (`number0` to `number6`) |
| `percent` | `-2,717.63%` | the value as it is, two decimals, then % (`27.74` shows `27.74%`) |
| `percent1` | `-2,717.6%` | so many decimals |
| `text` | `-2717.63` | as it is, left-aligned |
| `icon` | | the value is an icon's name (`star`, `warning`), drawn in the middle |
| `image` | | the value is a picture, drawn to fit the cell |

A **Currency** field is `money` unless it says otherwise, and the
other number fields are right-aligned. `grid.currencySymbol` is money's
symbol (`$`). Add `red` to a format to draw that column's negatives in
red (`Balance:96:money red`), or set **NegativeColor** (`#c00000`) for
every number column of the grid. `bold` draws a column in bold.

`grid.cellText(value, grid.shownFields[1])` is a value as a column shows
it.

#### Pictures and icons

An `image` column shows each record's picture: its field holds where the
picture is. That can be a file's path (`/home/me/Pictures/cover.jpg`, or
`~/Pictures/cover.jpg`), a web address (`https://...`), a `data:` URL,
or the picture itself as base64 text. A picture that can't be read
shows a grey picture icon. `grid.pictureUrl(value)` is the address a
value makes.

An `icon` column draws one of Wayland 95's icons by name: the same names
as the Icon chooser's (`ok`, `warning`, `error`, `star`, `flag`, `lock`,
`money`, `person`...). A name it doesn't know draws nothing.

Pictures want taller rows: set **RowHeight** (`48`); the icons get
bigger with it (16 pixels, 32 from a RowHeight of 34). Neither is often
a stored field: a calculated column works it out from the record.

```
// Columns: =Cover:52:image, Title:180, =Status:40:icon, Balance:96:money
grid.rowHeight = 48;
grid.computed = {
    Cover: function (r) { return "~/Music/covers/" + r.id + ".jpg"; },
    Status: function (r) { return r.Balance < 0 ? "warning" : "ok"; }
};
```

`cellStyle` and `rowStyle` can also put an icon before a cell's text:
`{ icon: "flag" }` (below).

#### Colours and bold by rule

`grid.rowStyle` and `grid.cellStyle` are functions the grid asks how to
draw each row and each cell. They return what to change, or `null`:

```
// in the form's load code
grid.rowStyle = function (r) {
    return r.Closed ? { foreColor: "#808080", fontItalic: true } : null;
};
grid.cellStyle = function (field, value, r) {
    if (field === "Balance" && value < -1000)
        return { foreColor: "#c00000", fontBold: true };
    if (field === "DueDay" && value <= 3)
        return { backColor: "#ffffc0" };
    return null;
};
```

`foreColor`, `backColor`, `fontBold`, `fontItalic` and `icon` (an
icon's name, drawn before the text): what `cellStyle`
says goes over what `rowStyle` says, which goes over the column's
format. A chosen row is drawn in the selection's colours, bold kept.

#### The summary row

**Summary** pins a row under the rows that totals columns, one per line
in the Properties window (`Balance: sum`, `CreditLimit: sum`), or from
code:

```
grid.summary = { Balance: "sum", CreditLimit: "sum", MinPayment: "sum", Name: "count" };
```

`sum`, `count` (of the rows), `average`, `min` and `max`. It's worked
out from every row that gets through the filters and `rowFilter`, on
every page, and again whenever they change. Each total is in its
column's format (`$7,772.48`; NegativeColor and `red` too), lined up
under its column, and it scrolls across with the rows. It's bold unless
**SummaryBold** is off; the first column says **SummaryLabel** (`Total`)
when it has no total of its own.

`grid.summaryValues` has the totals, by field (`{ Balance: 7772.48 }`),
and `grid.summaryValue("Balance")` one of them, for a label or a
message.

#### Calculated columns

A calculated column is worked out from each record by a function of
yours instead of being kept in the table. Put it in **Columns** with an
`=` before its name (and a width and format as any column), and give the
function in code:

```
// Columns: Name, CreditLimit:96:money, =Balance:96:money red
// the form's load code
grid.computed = {
    Balance: function (r) {
        var total = r.Opening || 0;
        Db.select("Transactions", { where: { Account: r.id } })
          .forEach(function (t) { total += t.Amount; });
        return total;
    }
};
grid.refreshOn = ["Transactions"];
```

The values are worked out each time the grid reads its rows: when it
opens, when its table changes, when `grid.computed` is set, and, with
**RefreshOn** (`grid.refreshOn`), when one of those other tables
changes. A calculated column sorts (a click on its heading), filters,
totals in the summary row and has a format like the others; the record
in `grid.rows` and `grid.selectedRows` has it too (`r.Balance`). It
isn't saved in the table.

#### Sorting

A click on a column's heading sorts the rows by it, A to Z or smallest
first, and a little ▲ in the heading says so; a second click sorts them
the other way (▼). Numbers sort as numbers, dates in order, and the
record that was chosen stays chosen. **OrderBy** and **Descending** are
the order the grid opens in; turn **AllowSort** off for a grid whose
order is fixed. Each click runs the grid's **sorted** event, with
`grid.orderBy` and `grid.descending` saying how it's sorted now.

In code, `grid.sortBy("Title")` sorts as a click does,
`grid.sortBy("Price", true)` the other way, and `grid.sortBy("")` puts
them back in the order they were made in.

#### Filtering

With **ShowFilters** on, there's a box under each heading: type in one
and only the rows that match stay, as you type. Several boxes: the rows
that match them all. **Esc** in a box empties it.

| Type | Shows the rows where the column |
|---|---|
| `smith` | has that text in it, any case (what it shows: a Lookup's name, Yes or No) |
| `= 25`, `= Friend` | is that |
| `<> 25` | isn't that |
| `> 25`, `>= 25`, `< 25`, `<= 25` | is more or less (numbers as numbers, dates and text in order) |
| `=` | is empty |
| `<>` | isn't empty |

A filter stays on as the table changes: a new record shows if it
matches. Each change runs the grid's **filtered** event.

From code:

| | |
|---|---|
| `grid.setFilter("Age", ">= 18")` | A column's filter, as typing in its box (`""` takes it off). It works with ShowFilters off too. |
| `grid.filters` | The filters, by field: `{ Name: "smith", Age: ">= 18" }`. Set it to put several at once (`{}`: none). |
| `grid.filterText("Age")`, `grid.clearFilters()` | A column's filter; none at all. |
| `grid.where = { Kind: "Friend", Age: { op: ">=", value: 18 } }` | Only these records are read from the database at all (as `Db.select`'s `where`); quicker for a big table. |
| `grid.rowFilter = function (r) { return r.Total > r.Paid; }` | A test of your own, of each record: only the rows it says `true` for. `null` takes it off; `grid.refilter()` runs it again when what it looks at changes. |
| `grid.rows`, `grid.allRows` | The records shown; all the records read, before the filters. |

An API's table read a page at a time is filtered in the pages it has
read: **More...** reads the next. (`grid.search` and `grid.where` are
asked of the API itself.)

#### Column widths

Drag the right edge of a heading (the pointer turns into a ↔) to make
its column wider or narrower; the other columns keep their widths.
Double-click the edge to make the column just as wide as its heading
and the widest of what it shows. Turn **ResizeColumns** off to keep the
widths as **Columns** gives them. When a width changes, the grid's
**columnResized** event runs, with `grid.resizedColumn` the field.

In code: `grid.columnWidth("Title")` is its width now,
`grid.setColumnWidth("Title", 200)` and `grid.fitColumn("Title")` change
it, `grid.resetColumnWidths()` puts them back as **Columns** has them,
and `grid.userWidths` holds the ones changed (`{ Title: 200 }`): set it
to put widths kept from before back.

#### Pages

Set **RowsPerPage** (25, say) to show the rows a page at a time, with a
bar at the foot of the grid:

- **|◀** and **◀** go to the first page and the one before, **▶** and
  **▶|** to the next and the last.
- Type a page's number in the box and press **Enter** to go to it.
- At the right, which rows these are: `26-50 of 112`.
- **Page Down** and **Page Up** turn the pages, and **↓** on a page's
  last row goes on to the next.

The pages are of the rows that get through the filters: a filter, a
search or a sort starts again on the page the chosen record is on (the
first, if it's not there). When the table changes, the grid stays on
its page. With **FollowForm**, the grid goes to the page of the record
the form moves to. Each change of page runs the grid's **pageChanged**
event.

In code:

| | |
|---|---|
| `grid.page` | The page shown, from 1. Set it to go to another: `grid.page = 3`. |
| `grid.pageCount` | How many pages there are. |
| `grid.goToPage(n)`, `nextPage()`, `previousPage()`, `firstPage()`, `lastPage()` | Go to a page. |
| `grid.rowsPerPage` | RowsPerPage; `0` puts all of them in one list again. |
| `grid.rows`, `grid.matching` | The page's records; those of every page. |

An API's table read a page at a time from its server keeps its
**More...** after the last page's rows: it reads the server's next page.

#### Choosing rows

A click chooses a row (and, with **FollowForm**, shows its record in the
form). With **MultiSelect** on, several can be chosen, as in Explorer:

- **Ctrl+click** adds a row to the ones chosen, or lets it go.
- **Shift+click** chooses every row from the last one clicked to this
  one; **Ctrl+Shift+click** adds them to the ones chosen.
- **Shift+↑** and **Shift+↓** grow the range from the keyboard, and
  **Ctrl+A** chooses all of them.
- The row the keys are on has Win95's dotted frame.

The rows chosen stay chosen on other pages. One that's filtered away or
deleted is let go. Each change runs the grid's **selectionChanged**
event.

| | |
|---|---|
| `grid.selectedRows` | The records chosen, in the grid's order. |
| `grid.selectedIds`, `grid.selectionCount` | Their ids; how many. |
| `grid.isSelected(id)` | Whether a record's row is chosen. |
| `grid.selectIds([3, 7])`, `grid.setSelected(id, true)` | Choose rows from code (without MultiSelect, only one). |
| `grid.selectAll()`, `grid.clearSelection()` | All of them (MultiSelect); none. |
| `grid.currentRow`, `grid.currentId` | The row the keys are on (the one clicked last). |

#### A right-click menu

Put the menu's items in **MenuItems**, one per line, with `&` before an
item's access key and `-` for a line between them:

```
&Edit
&View
-
&Delete
```

A right-click on a row chooses it (unless it's one of the rows chosen
already) and opens the menu there; so does the **Menu** key or
**Shift+F10**. Choosing an item runs the grid's **menuItemClicked**
event, with `grid.menuItem` the item's text without the `&` and
`grid.selectedRows` the rows it's for:

```
// the grid's menuItemClicked code
var rows = grid.selectedRows;
if (grid.menuItem === "Edit") {
    App.openForm("BookForm", { id: rows[0].id });
} else if (grid.menuItem === "View") {
    form.msgBox(rows[0].Title + " by " + rows[0].Author, "Book");
} else if (grid.menuItem === "Delete") {
    form.msgBox("Delete " + rows.length + (rows.length === 1 ? " book?" : " books?"), "Delete",
                "question", ["Yes", "No"], function (answer) {
        if (answer === "Yes")
            rows.forEach(function (r) { Db.remove("Books", r.id); });
    });
}
```

**menuOpening** runs just before the menu opens: turn items off there,
by what's chosen, with `grid.setMenuEnabled(item, on)`:

```
// the grid's menuOpening code
grid.setMenuEnabled("Edit", grid.selectionCount === 1);
grid.setMenuEnabled("View", grid.selectionCount === 1);
```

From code, `grid.menuItems` can also be set, and an item can be
`{ text: "&Delete", name: "remove", enabled: false }` (then
`grid.menuItem` is its name). `grid.openMenu(x, y)` opens the menu
there in the grid, and `grid.chooseMenuItem("View")` runs an item as
choosing it does.

#### Printing a DataGrid

`grid1.print()` opens the **Print** window: the printer, or a PDF file, which
pages, how many copies, and the paper. It prints every row that gets through
the filters (not only the page showing), with the grid's columns, headings,
formats, colors and summary, black on white whatever the skin. Long text goes
on to more lines, the headings are on each page, and each page has its number
and the date. With no code, a menu item or tool button with the Action **Print
the form's DataGrid** does it.

```
grid1.print({ title: "Register", groupBy: "Category" });
grid1.printToPdf("~/register.pdf", { landscape: true }, function (r) {
    form.msgBox(r.ok ? r.pages + " pages saved." : r.error);
});
```

| Option | What it is |
|---|---|
| `title`, `subtitle` | Over the first page (the title is the form's unless you say). |
| `groupBy` | A field: rows with the same value together, under it, each group with its own totals (the grid's Summary). |
| `columns` | Other columns than the grid's, written as its Columns are. |
| `labels` | Other headings: `{ Day: "Date" }`. |
| `paper`, `landscape` | `"A4"`, `"Letter"`..., and sideways. |
| `from`, `to` | Only these pages. |

With `print`, `r` is `{ ok, cancelled, error, pages, printer, path }`; with
`printToPdf`, `{ ok, error, pages, all, path }`.

**A report without a grid**: `form.printReport(options, done)` and
`form.reportToPdf(path, options, done)` take the same options, and what to
print: a `table` with `where`, `orderBy` and `search`, or `rows` of your own;
`columns` with their widths and formats; and `summary`, `formats`, `computed`,
`rowStyle` and `cellStyle` as a DataGrid has them:

```
form.printReport({ title: "Rent this year", table: "Payments", where: { Kind: "Rent" }, orderBy: "Day",
                   columns: ["Day:80", "Payee:200", "Amount:90:money"], summary: { Amount: "sum" } });
```

### Menu and ToolBar

A **Menu** is the form's menu bar; a **ToolBar** a row of buttons. Both go
across the top of the form, the Menu first: adding one moves everything on
the form down to make room (and deleting it moves them back). A form can
have one Menu, and as many tool bars as you like.

The Menu's **Menus** and the ToolBar's **Buttons** open the **Menu
Editor** (F4, or their **...**):

![The Menu Editor](images/menu-editor.png)

- The list at the bottom has the menus all the way left and their items
  under them, indented. **→** and **←** move an item in and out, **↑** and
  **↓** up and down. **Next** goes to the next one (or makes a new one at
  the end), **Insert** puts a new one before the selected one,
  **Separator** a line after it, **Delete** takes it away.
- **Caption**: what it says. An `&` before a letter underlines it, and
  Alt and that letter opens the menu (`&File`: Alt+F).
- **Name**: what code calls it (blank: made from the Caption).
- **Shortcut** (a menu item): keys that choose it from anywhere in the
  form: `Ctrl+O`, `F5`, `Ctrl+Shift+S`.
- **Icon**, **Symbol**, **Picture** and **ToolTip** (a tool button):
  **Choose…** picks one of Wayland 95's icons (below); or a character
  like `✔` (**Symbol**), or a picture file of your own; and what it says
  when the pointer rests on it. A Picture is shown if there is one, else
  the Icon, else the Symbol. The ToolBar's **ShowCaptions** shows the
  Caption beside it; a button with no Caption shows the icon alone.
- **Enabled**, and **Checked** (a menu item: a tick by it; a tool button:
  pushed in).
- **Action**: what it does, with no code:

| Action | What it does |
|---|---|
| (none: its code only) | Nothing but the itemClicked event. |
| Open a form | Opens the form chosen under **Form**; if it's open already, brings it to the front. |
| Close this form | Closes the form. |
| New record | `form.newRecord()` |
| Save the record | `form.save()` |
| Delete the record (asks first) | Asks, then `form.deleteRecord()`. |
| First record, Previous record, Next record, Last record | Moves through the records. |
| Quit the program | `App.quit()` |

After the Action, the element's **itemClicked** event runs, with
`menu1.item` (or `toolBar1.item`) the chosen item's Name:

```
if (menu1.item === "fileClear")
    form.reset();
```

Code can change items: `menu1.setEnabled("fileSave", false)`,
`menu1.setChecked("viewGrid", true)`, `menu1.setText("fileOpen", "&Open
Recent")`; the same for a ToolBar's buttons. An item that opens a form
that isn't in the project is a problem Start and Make Program name.

![The Club menu, in the program](images/app-menu.png)

#### The Icon chooser

![The Icon chooser](images/icon-chooser.png)

Wayland 95 has its own small icons, drawn the Windows 95 way: New, Open,
Save, Print, Cut, Copy, Paste, Undo, Find, Add, Delete, the record moves
(First, Previous, Next, Last), Help, People, Mail, Calendar, Chart,
Money and more. **Choose…** in the Menu Editor, or **…** on a Button's
**Icon**, shows them all: click one and **OK** (or double-click it).
**(None)** takes the icon away. A disabled button draws its icon grey,
as Windows 95 did. They come with the app when it's made into a program;
there's nothing to copy.

### StatusBar

Messages and counts along the bottom of the form, as wide as it is and
always at the bottom, whatever size the window is made.
**Panels** is what each panel says as the form opens, one on each line; a
width after a colon (`0 songs:120`) keeps a panel that wide, and the others
share what's left. **ShowGrip** is the corner to drag to size the window,
on a form that's Resizable.

```
statusBar1.text = "Copying...";                       // the first panel
statusBar1.setText(1, Db.count("Songs") + " songs");  // the second
```

Its event is **clicked** (`statusBar1.panel`: which, 0 is the first).

### DateTimePicker

A date, a date and a time, or a time (**Mode**). Type it in, or pick it:
**▼** (or **F4**) drops a month calendar for a date: today is circled in
red, days it can't be are grey, **Today** and **None** are under it, and
for a date and time there's a time to set under the days. A time has **▲**
and **▼**. **Up** and **Down** step a day (or, for a time, MinuteStep
minutes).

![Picking a date](images/app-calendar.png)

| Property | What it is |
|---|---|
| Mode | Date, Date and Time, or Time. |
| Value | What it starts with: `2030-01-01`, `14:30`, or from now: `today`, `today+7`, `now+2h`. Blank: nothing (or its DataField's). |
| DateFormat | How the date shows: the computer's **Short** or **Long** way, a pattern (each shown with today in it: `dd/MM/yyyy`, `MMMM d, yyyy`...), or **Custom**. |
| TimeFormat | **Short**, **Long**, `h:mm AP` (12-hour), `HH:mm` (24-hour), with seconds, or **Custom**. |
| CustomDateFormat | With Custom: `d` `dd` (day), `ddd` `dddd` (its name), `M` `MM` `MMM` `MMMM` (month), `yy` `yyyy` (year). |
| CustomTimeFormat | With Custom: `h` `hh` (12-hour, with `AP`) or `H` `HH` (24-hour), `mm`, `ss`, `AP`. |
| EarliestDate, LatestDate | The first and last day it can be: `2024-01-01`, `today`, `today+90`. With a DataField, blank is the field's own Earliest and Latest. |
| EarliestTime, LatestTime | The time of day it can be between: `09:00` to `17:30`. |
| MinuteStep | How far ▲▼ move a time: 15 is :00, :15, :30, :45. |
| TimeZone | Show and pick the time in another zone (a list of them); the value stays this computer's time. |
| FirstDayOfWeek | Sunday, Monday or Saturday. |
| AllowBlank | Whether it can be left empty. |

With a DataField it edits a Date, Time or Date and Time field. Event:
**changed** (`datePicker1.value` is the value as it's kept, `.text` as it
shows, `.date` a JavaScript Date).

### MediaPlayer

Sound or video. It plays MP3, WAV, FLAC, OGG, M4A/AAC and Opus sound, and
MP4, WebM, MKV, AVI and MOV video (whatever this computer's FFmpeg plays).
A video shows in it; a sound shows ♪ and its title. With **ShowControls**,
Win95's **▶**, **❚❚** and **■** are under it, with a bar showing where it
is (drag or click it to go there), the time, and a speaker to mute it.
Click the picture, or press **Space**, to play and pause; **Left** and
**Right** go back and on five seconds.

| Property | What it is |
|---|---|
| Source | The file (**...** picks one: Sound and Video), or a web address typed in (`https://...`). |
| Embed | Put the file inside the program when it's made (the default). A big video makes a big program: set it to False and the program plays the file from where it is. |
| AutoPlay | Start playing when the form opens. |
| Loop | Start again at the end, for ever. |
| Volume | How loud, 0 to 100. |
| Mute | No sound. |
| ShowControls | The buttons, the bar and the time under it. False: only the picture. |
| FillMode | How a video fits: Fit (all of it), Stretch (to the shape), Crop (filled, the edges cut). |
| Equalizer | Its sound through the equalizer (below). |
| EqPreset | The equalizer's bands to start with: Flat, Rock, Pop, Jazz, Classical, Dance, Metal, Bass Boost, Treble Boost, Vocal, Loudness, Headphones. |
| EqPreamp | The equalizer's preamp, -12 to +12 dB. |
| MediaKeys | The keyboard's **Play/Pause**, **Next**, **Previous** and **Stop** keys, and the sound menu (click the speaker by the clock), control it, and show what it's playing. |

Make it small (just its controls) for a sound; set **Visible** to False
for one that plays with no player to see, like a sound when a record is
saved. With a **DataField** it plays the file that field holds (a path or
a web address). Events: **started**, **paused**, **stopped**,
**finished** (it played to the end), **failed** (`player1.errorString`
says why), **loaded** (the file is open: its length and tags are known)
and **positionChanged** (it moved on: several times a second while it
plays). With **MediaKeys**, **nextTrack** and **previousTrack**: the Next
or Previous key, or the sound menu's ⏭ or ⏮, was pressed; what's next is
the app's to say (`player1.source = ...; player1.play();`).

With MediaKeys on, the desktop sees the player as it sees Firefox or
VLC playing: the media keys go to whichever program is playing (the one
that started last, if several are), and the sound menu shows its title,
artist and cover beside the volume, with **⏮ ⏯ ⏭** and **Show the
Player**. A program with several MediaPlayers can have MediaKeys on more
than one; leave it off for a sound that only marks something happening.

Once a file's loaded, its own tags are in code: `player1.title`,
`artist`, `album`, `albumArtist`, `genre`, `trackNumber` and `year`
(empty, or 0, for a tag it hasn't), and `player1.coverArt`: the picture
inside the file (an album's cover), as a file an **Image** can show. In
the player's loaded code: `coverImage.picture = player1.coverArt;`. To read a file's tags without
playing it, `App.readTags` ([Writing Code](code.md#files-and-folders)).
Wayland 95 reads tags through Qt, which takes a year only from a whole
date (`1986-06-29`, not `1986`), and a track number only when it's on
its own (`3`, not `3/8`).

### Visualizer

What a **MediaPlayer** on the form is playing, as it plays, the way a
music player's display shows it, or what a **Recorder** is hearing as it
records (its Player can be either):

![A Visualizer beside its MediaPlayer](images/visualizer.png)

| Property | What it is |
|---|---|
| Player | The MediaPlayer or Recorder whose sound it shows (a list of the form's). Renaming it renames it here too. |
| Style | **Spectrum**: a bar for each band of notes, the low ones on the left. **Oscilloscope**: the wave itself. **Meter**: how loud, across. **Stereo Meter**: the left channel's meter above the right's, each with its peak line (ShowPeaks), red after a clip. |
| Bars | How many bars Spectrum has (1 to 64). |
| ShowPeaks | A line over each bar where it last reached, falling slowly. |
| ForeColor | The bars' and the wave's color. Blank: green, then yellow and red at the top, as a meter's. |
| BackColor | Behind them. Blank: black. |
| PeakColor | The peaks' color. Blank: grey. |
| BorderStyle | None, Single, or Sunken (the default). |

It moves while the sound plays, even with the player muted, and falls
away when it stops. Its event is **clicked** (to change its Style, say).
The numbers it draws are the MediaPlayer's, for code of your own:
`player1.levels` (a list of the bands, low to high, each 0 to 1),
`player1.peaks`, `player1.level` (how loud, 0 to 1) and
`player1.waveform` (64 points, -1 to 1). Each channel has its own meter,
as a Recorder's does: `player1.levelLeft` and `levelRight` (the loudest
sample now, 0 to 1 for -60 dBFS to 0, falling slowly), `holdLeft` and
`holdRight` (their peak lines, held 1.5 s), `dbLeft` and `dbRight` (that
sample in dBFS; -140 when there's nothing) and `clipLeft` and `clipRight`
(a sample at full scale in the last 2 s). So a form shows the same meters
for a recording and for an MP3 made from it. With a Recorder as its Player it
shows the input while the Recorder is recording (or paused, or taking a
`start("")` test): `vis1.player = "recorder1"`; Oscilloscope then draws the
Recorder's `scope` (its 64 points), and Spectrum its `levels`.

### Equalizer

A MediaPlayer's equalizer, the way a music player has one: **On**, a list
of **presets** and **Flat**, the **preamp**, and a slider for each of ten
bands, from 31 Hz (the deepest bass) to 16 kHz (the top of the treble),
each from -12 to +12 dB.

![The Equalizer, on Rock](images/equalizer.png)

| Property | What it is |
|---|---|
| Player | The MediaPlayer it's the equalizer of. |
| ShowPresets | The preset list and the Flat button across its top. |
| ShowPreamp | The preamp's slider, left of the bands. |

What it changes is the MediaPlayer's: its **Equalizer**, its bands and
its preamp, so a player can have them set in the Properties window
(**Equalizer**, **EqPreset**, **EqPreamp**) or by code with no Equalizer
on the form at all:

```
player1.equalizer = true;
player1.applyEqPreset("Bass Boost");
player1.setEqGain(9, 4);               // 16 kHz up 4 dB
player1.eqGains = [6, 5, 3, 0, 0, 0, 0, 2, 4, 5];
```

`player1.eqPresetNow` is the preset the bands are now (`Custom` when
they're none). Its event is **changed**: something on it was changed.
To keep someone's equalizer for the next time, save
`JSON.stringify(player1.eqGains)` in a table in the changed code, and set
it back in the form's load code.

With the equalizer on, the sound comes out about a tenth of a second
after the picture (it goes through the filters first): no one hears it
in music, but a video's lips may look a little early. The Visualizer
shows the sound as it comes out of the equalizer.

### Recorder

Records sound from a recording device (a USB interface such as a Focusrite
Scarlett, or the microphone) into a WAV file: **44.1 kHz, 24-bit, stereo**,
written to the disk as it records (its header is made right every second),
so if the program or the computer stops, everything up to then is in the
file and plays. On the form it's a pair of level meters, **L** above **R**,
from -60 dBFS at the left to 0 at the right, with a peak-hold line, a red
**CLIP** light for each channel and a dBFS scale under them. Set **Visible**
to False to record with no meters on show.

| Property | What it is |
|---|---|
| Source | The device to record from: its name or description, or a part of it (`Scarlett` finds "Scarlett 2i2 USB Analog Stereo"). Blank: the computer's default input. `recorder1.sources` lists them. |
| Ballistics | How the meters move: **Peak** (every peak, falling slowly: for setting the gain) or **VU** (averaged, as a tape deck's). |
| SilenceLevel | dBFS (-45): quieter than this counts as silence for the **silence** event. A record's run-out groove is about -55 to -60 dBFS. |
| SilenceSeconds | How long it must be quiet (10) before **silence**. |
| SilenceAfter | Milliseconds of recording before silence counts (0): a side's expected length, so the quiet between tracks doesn't. |
| Bands | How many bands its spectrum (`levels`) has, for a Visualizer (20). |
| ShowScale | The dBFS numbers under the meters. |
| BorderStyle | None, Single or Sunken. |

**Devices with more inputs.** A device with more than two channels (a
Scarlett set to its **Pro Audio** profile, which shows its inputs one by
one) is recorded with its **inputs 1 and 2 as left and right**. A mono
device (one channel) is recorded as both. `recorder1.proAudio` is true for
the first, and `recorder1.inputChannels` says how many it has.

In code:

| | |
|---|---|
| `recorder1.start(path)` | Start recording into that WAV (`~` is the home folder; the folder must be there: `App.system.makeFolder`). False if it can't (`errorString` says why, and **failed** comes). `start("")` records nowhere: the meters and the take's numbers only, for a test recording. |
| `recorder1.pause()`, `resume()` | Stop writing for a while (the meters go on), then go on in the same file. |
| `recorder1.stop()` | Finish the WAV (and write its peaks file, `side.wav.peaks`, for a Waveform). |
| `recorder1.reset()` | The meters and the take's numbers back to nothing. |
| `status`, `isRecording`, `isPaused` | `"stopped"`, `"recording"` or `"paused"`. |
| `elapsed` | How much is recorded, in ms (`recorder1.clock(ms)`: `"12:05"`). |
| `path`, `device`, `errorString` | The file, the device it's recording from, what went wrong. |
| `failure` | What went wrong, for code to tell apart: `"noDevice"`, `"unplugged"`, `"noSound"`, `"format"`, `"file"`; `""` if nothing. |
| `sources` | `[{ name, description, channels, isDefault }]`: the recording devices, kept up to date as they're plugged in and pulled out. |
| `available` | Whether its Source (blank: a default) is plugged in now. |
| `levelLeft`, `levelRight`, `level` | The meters now, 0 to 1 (-60 dBFS to 0). |
| `dbLeft`, `dbRight` | Each channel's peak now, in dBFS. |
| `peak`, `peakLeft`, `peakRight` | The loudest sample of the take, dBFS (0 is full scale). |
| `rmsLeft`, `rmsRight` | The take's average loudness, dBFS. |
| `correlation` | How alike left and right are over the take: 1 the same (a mono input), near 0 different (stereo), below 0 out of phase. |
| `clipped` | Samples at full scale in the take; `clipLeft`, `clipRight`: one in the last 2 seconds (the lights). |
| `levels`, `peaks` | The spectrum, low to high, 0 to 1. |
| `waveform` | The take so far: 10 points a second, each 0 to 1. |
| `quietFor` | How long it has been under SilenceLevel, ms. |

Events: **started** (and after a pause), **paused**, **stopped** (the WAV
is finished; the take's numbers are ready), **silence** (SilenceSeconds
under SilenceLevel, once SilenceAfter has gone by) and **failed** (no such
device, a file that can't be written, the device unplugged).

**A device that isn't there.** The Recorder asks the sound server which
devices are plugged in each time it starts, so `start()` on one that has
been pulled out is false: **failed** comes with `failure` `"noDevice"` and
`errorString` "No such device: ...", and no WAV is made. Pulled out while
it records, it stops: the WAV so far is finished and kept (its peaks file
too), **stopped** comes, then **failed** with `failure` `"unplugged"`. (The
sound server would otherwise carry on from another device, the built-in
microphone, without a word.) A device that stops sending sound for 3
seconds stops it the same way, `failure` `"noSound"`.

```
recorder1 failed:
    if (recorder1.failure === "unplugged")
        statusLabel.text = "The Scarlett was unplugged. " + recorder1.clock(recorder1.elapsed) + " was kept: plug it back in to record again.";
    else
        statusLabel.text = recorder1.errorString;
```

A side of a record, stopping by itself in the run-out groove:

```
recordButton clicked:
    App.system.makeFolder("~/Music/Rips/sides");
    recorder1.source = "Scarlett";
    recorder1.silenceAfter = 19 * 60 * 1000;   // the side is about 19 minutes
    if (!recorder1.start("~/Music/Rips/sides/A.wav"))
        statusLabel.text = recorder1.errorString;
recorder1 silence:
    recorder1.stop();
recorder1 stopped:
    statusLabel.text = recorder1.clock(recorder1.elapsed) + ", peak " + recorder1.peak.toFixed(1)
        + " dBFS" + (recorder1.clipped > 0 ? ", " + recorder1.clipped + " clipped: turn the gain down" : "");
```

A three-second check of the input (a Timer of 3000 ms stops it):

```
testButton clicked:
    recorder1.start("");
    timer1.start();
timer1 timer:
    timer1.stop();
    recorder1.stop();
recorder1 stopped:
    var ok = recorder1.peakLeft > -50 && recorder1.peakRight > -50   // sound on both
          && recorder1.clipped === 0                                // nothing clipped
          && recorder1.correlation < 0.98;                          // left and right differ
```

In a test there's no device: `Test.recordFrom("side.wav")` has it record a
prepared WAV instead, and `Test.unplugInput("Scarlett")` pulls the made-up
one out ([Testing Your App](testing.md#recording-in-a-test)).

### Waveform

Draws a sound: a file's (its **File**, or with a **DataField** the file
that field holds: a WAV, an MP3 or a FLAC), or a **Recorder**'s as it
records. The left channel is above the middle line and the right below,
the times along the bottom. The first time a file is shown its outline is
worked out (off the screen's thread: a 20-minute side takes a second or
two) and kept, so it opens at once after that: a WAV's beside it as
`NAME.wav.peaks` (a Recorder writes that file itself when it stops), an
MP3's or a FLAC's in `~/.cache/wayland95/peaks`, so nothing is added to a
music folder. It's made again if the file changes. An MP3's times are the
ones its MediaPlayer plays at: the encoder's delay and padding at its ends
are left out, so a track's own MP3 lines up with its playhead.

| Property | What it is |
|---|---|
| File | The WAV, MP3 or FLAC to draw (`~` is the home folder). |
| Recorder | A Recorder on the form: draws what it records, growing as it goes. |
| Player | A MediaPlayer on the form: a white playhead follows where it is, and a click on the waveform plays from there. |
| Length | The timeline's length in ms (0: the sound's). With a Recorder, a side's expected length, so it draws in from the left. |
| Editable | The person can add markers (double-click), drag them, and take them away (right-click). |
| SnapToQuiet | A marker added or dragged goes to the quietest point within a second. |
| ShowTimes | The times along the bottom. |
| Follow | Zoomed in, it scrolls to keep the playhead (or the recording's end) in view. |
| MarkerColor, SelectionColor, PlayheadColor | Their colors (blank: yellow, blue, white). ForeColor is the sound's (green), BackColor behind it (black). |
| BorderStyle | None, Single or Sunken. |

The mouse: a click puts the playhead there (and plays the Player from
there); dragging across selects a stretch; the wheel zooms in and out where
the pointer is (Shift+wheel scrolls); zoomed in, the bar under it scrolls.

In code:

| | |
|---|---|
| `waveform1.markers` | The markers, in time order: `[{ time, label, color }]` (time in ms; `color` its own, else MarkerColor). Set it to show some. |
| `addMarker(ms, label, color)` | Add one: its index. |
| `removeMarker(i)`, `moveMarker(i, ms)`, `setMarkerLabel(i, label)`, `clearMarkers()` | Change them. |
| `select(fromMs, toMs)`, `clearSelection()` | A stretch; `selectionStart`, `selectionEnd` (ms, -1: none). |
| `position`, `seek(ms)` | The playhead (ms, -1: none); seek moves it and the Player. |
| `clickedTime` | Where it was clicked (in **clicked**). |
| `zoomIn()`, `zoomOut()`, `showAll()`, `zoomTo(fromMs, toMs)`, `scrollTo(ms)` | What's shown; `viewStart`, `viewLength` (ms). |
| `duration`, `soundLength` | The timeline's length, and the sound's own (ms). |
| `loading`, `ready`, `live`, `errorString` | Being worked out; drawn; drawing a Recorder; why a file can't be drawn. |
| `timeAt(x)`, `xAt(ms)` | Between a point across it and a time. |
| `peakAt(ms, channel)` | How loud it is there, 0 to 1: the louder channel, or `"left"` or `"right"`'s. |
| `quietestNear(ms, range)` | The quietest point within `range` ms (1000) of a time: to snap a split to. |

Events: **clicked** (`clickedTime`), **markersChanged** (the person added,
moved or took away a marker: `waveform1.markers`), **selectionChanged**
(`selectionStart`, `selectionEnd`) and **loaded** (the file is drawn:
`soundLength`).

The gaps in a recorded side, as markers, with a MediaPlayer to listen:

```
findButton clicked:
    waveform1.file = "~/Music/Rips/sides/A.wav";
    player1.source = waveform1.file;
    App.audio.analyze(waveform1.file).then(function (r) {
        waveform1.markers = r.gaps.map(function (g, i) { return { time: g.time, label: "A" + (i + 2) }; });
    });
waveform1 markersChanged:
    statusLabel.text = waveform1.markers.length + " splits";
```

What `App.audio.analyze` gives is in [Writing Code](code.md#recording-and-sound-files-recorder-waveform-appaudio).

### TabPlayer

Shows and plays a guitar tab file: Guitar Pro 3 to 8 (`.gp3`, `.gp4`, `.gp5`,
`.gpx`, `.gp`) or MusicXML (`.musicxml`, `.xml`, `.mxl`), as tab, as
standard notation, or both. The song's title, tuning, sections, tempos,
key signatures, chords and lyrics are drawn with it, and a cursor follows
the music as it plays. Every track is played, through a SoundFont (a file
of instrument sounds). It can be printed, and saved as a PDF, a MIDI file or
a WAV. It doesn't play a recording in place of the tracks yet, and it plays
straight through a D.C. or D.S.

| Property | What it is |
|---|---|
| Source | The file (`~` is the home folder). In the Studio a few bars of its own are drawn instead. |
| ViewMode | Tab, Score (notation) or Tab + Score (notation over tab). Drums, and tracks with no strings, are always notation. |
| Layout | Page (lines that fill the width) or Horizontal (one long line, scrolled sideways). |
| Zoom | 50 to 200 percent. |
| Theme | Light or Dark. |
| ShowChordDiagrams | The fingering over a chord's name, if the file has one. |
| ShowLyrics | The words under the notes. |
| SelectBars | Dragging across bars selects them. |
| SoundFont | A `.sf2` or `.sf3` file to play with. Blank: the one installed (FluidR3_GM, or TimGM6mb). |
| ScrollMode | How it follows the cursor: Smart (when the next bar isn't in view), Continuous or Off. Scrolling it yourself holds that off for 5 seconds. |
| Speed | 25 to 200 percent. The pitch stays. |
| Transpose | -12 to 12 semitones, as it sounds (not drums). |
| TransposeNotation | The written notes move too. |
| CountIn | A bar of clicks before it plays. |
| Metronome, MetronomeVolume | A click on each beat; 0 to 100. |
| Volume | 0 to 100, of all of it. |
| AutoSwitch | When the track shown rests for a bar, show another of the same family that plays. |
| BorderStyle | None, Single or Sunken. |

The mouse: a click puts the cursor on a beat; a double-click plays from
it; dragging selects bars; the
wheel scrolls, and Ctrl+wheel zooms. The keys, once it's been clicked:
**Space** plays and pauses, **Left** and **Right** a beat, **Up** and
**Down** a line, **Home** the beginning, **Backspace** the loop's start (or
the beginning), **End** the last bar, **Shift+Left** and **Shift+Right**
move the loop's end, **Ctrl+=**,
**Ctrl+-** and **Ctrl+0** the zoom.

In code (bars and beats count from 1):

| | |
|---|---|
| `tabs1.source`, `load(path)` | The file to show. It's read without waiting: use it in **loaded**. `load` reads the same file again. |
| `loaded`, `loading`, `error` | Whether it's read; being read; why it can't be, or can't be played. |
| `info` | `{ title, subtitle, artist, album, words, music, tabber, copyright, notices, format, tempo, timeSignature, bars, durationMs }` (the title is the file's name if it has none) |
| `trackList` | `[{ index, name, shortName, family, strings, tuning, tuningName, tuningLabel, capo, program, percussion, hasLyrics }]`: `family` as in [App.tabs](code.md#guitar-tabs-apptabs) |
| `tracks` | The tracks shown: `tabs1.tracks = [0, 1]`. The first one when a file is loaded. |
| `sections`, `barCount`, `duration` | `[{ bar, letter, text }]`; how many bars; how long it is, with its repeats, in ms at the speed set. |
| `position`, `tempo` | The cursor: `{ bar, beat, ms, tick }`; the tempo there. |
| `seekBar(bar)`, `seekMs(ms)`, `toStart()` | Move the cursor. |
| `nextBeat()`, `prevBeat()`, `nextLine()`, `prevLine()` | The same as the arrow keys; the beats go round the repeats as they're played. |
| `selection`, `selectBarRange(start, end)`, `clearSelection()` | The selected bars: `{ start, end }`, or null. |
| `zoomIn()`, `zoomOut()`, `zoomReset()`, `scrollToCursor()` | The view. |
| `play()`, `pause()`, `toggle()`, `stop()`, `isPlaying` | Play from the cursor; pause there; stop, back at the loop's start or the beginning. |
| `speed`, `transpose`, `countIn`, `metronome`, `volume`... | The properties above: they can be changed while it plays. |
| `setLoop(start, end)`, `loopBar()`, `extendLoop(n)`, `clearLoop()` | The bars to go round: these; the selected ones, or the cursor's; its end n bars later; none. |
| `loop`, `looping`, `loopCount` | `{ start, end }` or null; whether it goes round it (False plays on, and keeps the loop); times round since it started. |
| `setTrackVolume(i, v)`, `setTrackMute(i, on)`, `setTrackSolo(i, on)`, `resetMix()`, `mix` | The mixer, a track by its index: 0 to 100; muted; with any soloed, only those are heard. `mix` is `[{ index, volume, mute, solo }]`. |
| `soundFont`, `soundFontName`, `soundFontError` | The file to play with; the one in use; why it isn't the one asked for. |
| `playNote(midi, ms)` | Sound one note (60 is middle C); several at once make a chord. |

Opening another file stops it, and clears the loop and the mixer.

Printing and saving. Each works while the program goes on, calls its `done`
function when it's finished, and gives a Promise of the same `r`:
`{ ok, error, path, bytes }` and what's in the table. Every option can be
left out, and so can `options`.

| | |
|---|---|
| `print(options, done)` | The **Print** dialog: the printer (or a PDF file), the pages, copies and paper. The tracks shown, as they're shown, but always black on white and in pages. Options: `{ tracks, viewMode, paper, landscape, zoom }`. `r`: `{ ok, cancelled, error, pages, printer, path }`; with no `done`, a message box says what went wrong. |
| `printChords(options, done)` | The same for the chord diagrams, and the words with the chords over them. |
| `printToPdf(path, options, done)` | The pages into a PDF, with no dialog. Also `from` and `to` (pages), and `chords: true` for printChords' pages. `r.pages`: how many it wrote. |
| `exportMidi(path, options, done)` | A MIDI file: `{ tracks, onlyPlaying, speed, transpose }`. Every track, unless `tracks` lists some or `onlyPlaying` leaves out the muted. |
| `renderAudio(path, options, progress, done)` | A 16-bit stereo WAV, as it would be played: `{ speed, transpose, mix, volume, sampleRate }` (44100). `progress(fraction)` is called on the way; `r.duration` is in ms. No metronome or count-in. |
| `exporting`, `cancelExports()` | Whether any of those is being written; stop them (`r.error` is "cancelled"). |

A file that can't be finished isn't left half written, and one already there
stays as it was. A printer has to be set up in the system (CUPS).

```
pdfButton clicked:
    App.chooseSaveFile({ title: "Save as PDF", name: tabs1.info.title + ".pdf", suffix: "pdf" }, function (path) {
        if (path !== "")
            tabs1.printToPdf(path, {}, function (r) { form.msgBox(r.ok ? r.pages + " pages saved." : r.error); });
    });
```

Events: **loaded**; **failed** (`error`); **rendered** (drawn again, after
a change); **beatClicked**, **positionChanged** (about 20 times a second as
it plays) and **barChanged** (`position`); **selectionChanged**
(`selection`); **started**, **paused**, **stopped** and **finished**;
**loopPassed** (`loopCount`); **trackSwitched** (`tracks`);
**soundFontLoaded**.

A song with a list of its tracks, and one of its sections to go to:

```
tabs1 loaded:
    trackList.items = tabs1.trackList.map(function (t) { return t.name; });
    sectionList.items = tabs1.sections.map(function (s) { return s.bar + "  " + s.letter + " " + s.text; });
tabs1 failed:
    form.msgBox(tabs1.error);
trackList changed:
    tabs1.tracks = [trackList.index];
sectionList changed:
    tabs1.seekBar(tabs1.sections[sectionList.index].bar);
```

A speed trainer: the selected bars from half speed, 5 percent faster each
time round:

```
practiceButton clicked:
    tabs1.speed = 50;
    tabs1.loopBar();
    tabs1.play();
tabs1 loopPassed:
    tabs1.speed = Math.min(100, tabs1.speed + 5);
```

### Tuner

Hears one note at a time from a recording device, a guitar on a USB
interface or a microphone, and says which note it is and how far from in
tune. It draws the note, a needle over a scale from 50 cents flat to 50
sharp (100 cents are a semitone), and the frequency.

| Property | What it is |
|---|---|
| Device | The recording device, its id or its name. Blank: the default one. `App.system.sound().inputs` lists them. |
| Listening | Whether it listens from the start. It stops when its form closes. |
| A4 | What it tunes to: 430 to 450 Hz, usually 440. |
| Target | A MIDI note to measure against, such as a string's (40 is a guitar's low E). -1: the nearest note. |
| ShowNeedle | False draws nothing, for a form that shows it its own way. |
| Smoothing | 0 to 10: how many readings it steadies the needle over. |
| InTuneCents | How near counts as in tune: 5 cents. |
| BorderStyle | None, Single or Sunken. |

In code: `tuner1.start()` and `stop()`; `note` ("C#"), `octave` (4), `midi`
(61), `cents` (-50 to 50), `frequency` (Hz, 0 when it hears no clear note),
`inTune`, `confidence` and `level` (0 to 1); `noteName(40)` is "E2" and
`frequencyOf(40)` 82.41. Its events are **pitchChanged** (about 20 times a
second while a note is clear), **inTuneChanged**, and **failed**: it can't
listen, or the device was unplugged (`error` says so; `failure` is
"noDevice", "unplugged", "noSound" or "format").

It hears single notes, from B0 (a five-string bass) to E6, not chords.

Tuning the strings of the song that's open, one at a time:

```
stringList changed:
    tuner1.target = tabs1.trackList[0].tuning[stringList.index];
    tuner1.start();
tuner1 inTuneChanged:
    okLabel.visible = tuner1.inTune;
```

### Slider

Win95's trackbar: a value from **Min** to **Max**, dragged, clicked on
its groove, or moved with the arrow keys (**SmallChange** at a time;
**Page Up** and **Page Down** by **LargeChange**; **Home** and **End** to
the ends). **Value** is where it starts; **TickCount** the tick marks
under it (0: none); **Orientation** across or up and down (the top is
Max). With a **DataField** it shows and changes a number field. Its event
is **changed**: it was moved (`slider1.value`).

A volume control: Min 0, Max 100, and in its changed code
`player1.volume = volumeSlider.value;`.

### ProgressBar

How far along something is, from **Min** to **Max**; **Value** is where
it is now. It's drawn the desktop's way, and in the skin's color unless
**BarColor** says another. **ShowPercent** writes `42%` at its right.
**Busy** is for when how far along isn't known: blocks sweep across until
code turns it off. With a **DataField** it shows a number field. It has
no events; code moves it:

```
progress1.max = songs.length;
progress1.value = 0;
// after each one:
progress1.value += 1;
```

`progress1.percent` is how far along it is, 0 to 100. A function that
reports a fraction (0 to 1), such as `App.audio.encodeMp3`, fits a Max
of 1: `progress1.value = fraction;`.

### Timer

Runs its **timer** event every **Interval** milliseconds (1000 is once a
second) while it's **Enabled**. Like Visual Basic's, it's a stopwatch on
the form in the Studio, and the program doesn't show it. Code starts and
stops it: `timer1.enabled = false`, `timer1.start()`, `timer1.stop()`;
`timer1.count` is how many times it's gone off since it started.

A clock that shows where a song is: a Timer with Interval 500, and in its
timer code `timeLabel.text = player1.clock(player1.position);`.

### Graph

A graph of a table's records (or of what code gives it): columns, bars,
lines, areas, a pie, a doughnut or a scatter of points, drawn the way a
Windows 95 spreadsheet drew them. When you put one on a form, the **Graph
Editor** opens to say what it is; later, its **Graph** property (**...**
or **F4**) opens it again. Its three pages are on the left, and on the
right a preview, with the table's records if the database has some
(made-up values if it hasn't).

![The Graph Editor: Type](images/graph-editor-type.png)

**Type**: click a picture (double-click: and on to Data). **Stacked** puts
columns, bars or areas on top of each other instead of side by side;
**Markers** and **Smooth lines** are for lines.

![The Graph Editor: Data](images/graph-editor-data.png)

**Data**: where the numbers come from.

| Setting | What it is |
|---|---|
| Table | The table whose records it shows. |
| Labels | The field the records are grouped by: a column, bar, point or slice for each value it has (Genre: Fiction, Poetry...). *(all the records together)*: one. |
| Dates by | For a date field as the labels: each date, or a day, month or year at a time. |
| Values | Up to four series, each a number field and how its records are summed up: **Sum**, **Average**, **Least**, **Most** or **Count** (how many have one); or *(how many records)*. A pie shows the first. |
| Only where | Only the records whose field is (=), isn't (≠), is more or less than, has (some text in it), is blank or isn't blank. |
| In order | As they come, by label (A to Z, or Z to A), or by the first Values (smallest or biggest first). |
| Only the first | That many, after they're in order: the top five. Blank: all. |

**What code gives it** instead: the form's code says what it shows,
`graph1.setData(labels, series)` (see below).

![The Graph Editor: Display](images/graph-editor-display.png)

**Display**: how it looks.

| Setting | What it is |
|---|---|
| Title | Over the graph. |
| Legend | The box saying which color is which: on the right, under it, over it, or none. |
| Across (X) title, Up (Y) title | Under the graph, and up its left side. |
| Colors | Windows (a spreadsheet's), Bright (the 16 colors), Pastel, Grays. |
| Values from, to | Where the value axis starts and ends. Blank: from the data. |
| Decimals, Before, after | How values are written: `$` before, `%` or ` kg` after. |
| Grid lines | Lines across at each step of the value axis. |
| Values on the graph | Each value written by its column or point; a pie's percents. |

Its colors are in the **Properties** window, not the Graph Editor:
**BackColor** is the color around the graph (its titles, axes and legend
sit on it) and **PlotColor** the color behind its columns, lines and
candles. Left blank, they're the desktop's: the graph is the color of
the form, and its plot the color of a list box, and they change with the
desktop's color scheme (Control Panel > Display). **ForeColor** is its
text's.

![The app: a pie of the books by genre](images/graph-app.png)

When the app runs, the graph reads its table when the form opens, and
again whenever a record of that table is added, changed or deleted
(by a form, by code or by the AI chat). Resting the pointer on a column,
point or slice shows its value. Clicking one runs its **clicked** event:

```
// clicked: the books of the genre clicked, in the grid
grid.search = graph1.clickedLabel;
```

`graph1.clickedLabel`, `clickedValue`, `clickedSeries` (its series' name)
and `clickedIndex` say which (`clickedIndex` is -1 when the click wasn't
on one).

In code, a graph can also be given its data, or changed:

```
// load: last week's takings, from an API
graph1.setData(["Mon", "Tue", "Wed"], [{ name: "Takings", values: [120, 95, 140] }]);
graph1.graphType = "Line";      // Column, Bar, Line, Area, Pie, Doughnut, Scatter (or a stock graph's)
graph1.title = "This week";
graph1.plotColor = "#ffffcc";   // behind the columns (backColor: around them; "": the desktop's)
graph1.refresh();               // read its table again
```

A list of numbers is one series: `graph1.setData(["a", "b"], [3, 5])`.
**Check for Problems** names a graph whose table, or one of whose fields,
isn't in the project.

#### Stock graphs

**Candlestick**, **Heikin-Ashi**, **OHLC**, **HLC** and **Price** (on the
Type page's last row) draw prices: a bar for each label, with its open,
high, low and close. A candle is white when the price went up and black
when it went down (or green and red); Heikin-Ashi candles are each the
average of their own bar and the one before, which smooths a trend;
OHLC and HLC draw each bar as a line from its low to its high, with ticks
for the open and the close; Price is a line through the closes. The
values axis is on the right, with the last close marked on it.

On the **Data** page, a stock graph's Values are its fields:

| Setting | What it is |
|---|---|
| Close (price) | The price. The only one it needs. |
| Open, High, Low | The bar's other prices. *(from the prices)*: worked out from the closes of the records each bar is made of. |
| Volume | How many were traded; added up for each bar. |

Each label is a bar, in time order (without labels, each record is one).
With a date and time field as the labels, **Dates by** makes a bar a
minute, an hour, a day, a week, a month or a year: its first open, its
highest high, its lowest low, its last close and all of its volume. So a
table of trades (a time, a price, how many) with just Close and Volume
set becomes candles: each minute's first price, highest, lowest and last.

![The Graph Editor: Stock](images/graph-editor-stock.png)

The **Stock** page:

| Setting | What it is |
|---|---|
| Candles | White up and black down, or green up and red down. |
| Over the prices | Up to three lines: **SMA** (the average of the last N closes), **EMA** (an average that weighs the latest more), **Bollinger** bands (N closes' average, and the width of the band in standard deviations), **VWAP** (the average price, weighed by volume). The numbers are the periods. |
| Under them | **Volume**, and up to two panes: **RSI** (how strongly it's been going up or down, 0 to 100, with 30 and 70 marked), **MACD** (two EMAs' difference, its signal line and the gap between them), **Stochastic** (where the close is in the last N bars' range, 0 to 100). |
| The last price | A dotted line across at the last close, and the price on the axis: green if it went up, red if down. |
| Show the latest | Only so many bars, the newest. Blank: all of them. |

When the app runs, resting the pointer on a bar shows a crosshair and
the bar's open, high, low, close, how far it moved, its volume and each
line's and pane's value there. The wheel zooms in and out, dragging goes
back in time, and a double-click shows the latest again. Clicking one
runs clicked: `graph1.clickedValue` is its close, and `graph1.clickedItem`
all of it (`open`, `high`, `low`, `close`, `volume`, `change`,
`changePercent`).

From code, a stock graph's data is a series with `open`, `high`, `low`,
`close` (and `volume`) lists; or it's built as prices come in:

```
// a bar each minute, from the trades as they happen
graph1.maxBars = 120;                       // keep two hours of them
function onTrade(price, size) {
    graph1.tick(Qt.formatTime(new Date(), "hh:mm"), price, size);
}
// or whole bars
graph1.addBar("10:31", 101.2, 101.9, 100.8, 101.5, 4200);
graph1.setData(["3 Mar", "4 Mar"], [{ name: "ACME", open: [10, 11], high: [11.5, 11.8],
                                      low: [9.8, 10.6], close: [11, 11.2], volume: [1200, 900] }]);
graph1.overlays = ["SMA 20", "Bollinger 20 2"];
graph1.studies = ["Volume", "MACD 12 26 9"];
var rsi = graph1.indicator("RSI 14");      // a value for each bar (null before there are enough)
```

`tick(label, price, volume)` with the same label as the last bar makes it
that bar's (its high, low, close and volume); a new label starts a new
bar. `addBar` with the same label as the last bar puts that bar again.
`indicator` gives a list for SMA, EMA, VWAP, RSI and Volume, and
`{ upper, middle, lower }` for Bollinger, `{ MACD, signal, histogram }`
for MACD and `{ K, D }` for Stochastic.

### AIChat

A chat with Claude, Anthropic's AI: the person types, Claude answers, and
(as its properties allow) looks up and changes records, fills in forms and
calls the project's APIs, asking the person before each change. It needs
an Anthropic API key. All about it: [An AI Chat in Your App](ai-chat.md).

## Opening other forms

The app opens with its startup form (**Project > Properties...**). Other
forms open:

- from a menu item or a tool button, with the Action **Open a form**;
- from code: `App.openForm("MembersForm")`. The form gets what's given
  after its name as `form.args`: `App.openForm("BookForm", { id: 3 })`,
  and its load code can do `form.loadRecord(form.args.id)`.
  `App.showForm("MembersForm")` brings it to the front if it's open
  already, and opens it if it isn't.

![Club > Members...](images/app-members.png)

[Contents](index.md) | Previous: [The Data Designer](data-designer.md) | Next: [Writing Code](code.md)

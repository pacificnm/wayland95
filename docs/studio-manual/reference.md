[Contents](index.md) | Previous: [Plans and Specs](plans.md) | Next: [Testing Your App](testing.md)

# Reference

Everything a form and its elements have, and everything code can use, in one place. The
chapters before this one explain them with examples; this is for looking things up. (It's
made from the Studio's own lists, the ones the Properties window and the code window's
completion use, so it's always complete.)

In code, a property is written by its name *in code*: a Label's **WordWrap** is
`label1.wordWrap`. Set it to change it as the program runs: `label1.wordWrap = true`.

**On this page:** [The form](#the-form), [Properties every element has](#properties-every-element-has), [Label](#label), [TextBox](#textbox), [NumberBox](#numberbox), [Button](#button), [CheckBox](#checkbox), [OptionButton](#optionbutton), [ComboBox](#combobox), [ListBox](#listbox), [TreeView](#treeview), [Frame](#frame), [TabControl](#tabcontrol), [Image](#image), [Shape](#shape), [DataGrid](#datagrid), [Menu](#menu), [ToolBar](#toolbar), [StatusBar](#statusbar), [DateTimePicker](#datetimepicker), [MediaPlayer](#mediaplayer), [Visualizer](#visualizer), [Equalizer](#equalizer), [ProgressBar](#progressbar), [Slider](#slider), [Timer](#timer), [Graph](#graph), [AIChat](#aichat), [Recorder](#recorder), [Waveform](#waveform), [TabPlayer](#tabplayer), [Tuner](#tuner), [Menu and tool bar Actions](#menu-and-tool-bar-actions), [App](#app), [App.http](#apphttp), [App.ws](#appws), [App.calendar](#appcalendar), [App.tray](#apptray), [App.system](#appsystem), [App.audio](#appaudio), [App.image](#appimage), [App.drives](#appdrives), [App.cd](#appcd), [App.tabs](#apptabs), [App.ai](#appai), [Db](#db), [AppDates](#appdates), [Also in code](#also-in-code), [Test (in a test)](#test-in-a-test).

## The form

| Property | In code | What it holds | Default |
|---|---|---|---|
| Caption | `title` | text |  |
| BackColor | `backColor` | colour |  |
| Picture | `picture` | picture |  |
| DataTable | `table` | a table |  |
| Resizable | `resizable` | True or False | True |
| MinWidth | `minWidth` | whole number | `0` |
| MinHeight | `minHeight` | whole number | `0` |
| ShowErrors | `showErrors` | True or False | True |

| Event | When |
|---|---|
| load | The form has opened. |
| current | Another record is showing (or a new, empty one). |
| saved | The record was saved. |
| validationFailed | Save was refused: form.errors has why, by field. |
| unload | The form is closing. |

In code, the form is `form`:

| | |
|---|---|
| `form.record` | The record showing: field -> value. form.record.Name |
| `form.errors` | What validation refused, by field: form.errors.Name |
| `form.recordId` | The id of the record showing (null for a new one). |
| `form.isNew` | True while the record is a new one, not saved yet. |
| `form.dirty` | True when the record was changed since it was loaded or saved. |
| `form.table` | The form's DataTable. |
| `form.title` | The text in the window's title bar. |
| `form.args` | What App.openForm("Name", args) was given. |
| `form.width` | The form's width. |
| `form.height` | The form's height. |
| `form.save()` | Insert or update the record; false if validation refused it (form.errors says why). |
| `form.newRecord()` | An empty record: the fields' defaults. |
| `form.reset()` | The form as it opened: a new record of the defaults, and the elements without a DataField as they were designed. |
| `form.loadRecord(id)` | Show the record with this id; false if there's none. |
| `form.deleteRecord()` | Delete the record that's showing. |
| `form.first()` | To the first record. |
| `form.previous()` | To the record before. |
| `form.next()` | To the next record. |
| `form.last()` | To the last record. |
| `form.setField(name, value)` | Change one field of the record: form.setField("Name", "Ada") |
| `form.fieldInfo(name)` | A field's description: { name, type, label, required, ... } |
| `form.msgBox(text, title, icon, buttons, callback)` | A message box: form.msgBox("Sure?", "Delete", "question", ["Yes", "No"], function (answer) { ... }) |
| `form.printReport(options, function (r) { })` | The Print window for a table's records, with no DataGrid: { title, table, where, orderBy, columns: ["Payee:200", "Amount:90:money"], groupBy, summary: { Amount: "sum" } }, or rows: [...] of your own. |
| `form.reportToPdf(path, options, function (r) { })` | The same into a PDF file: r { ok, error, pages }. |
| `form.fillFromText(text, function (r) { })` | Claude fills the record's fields from text (an e-mail, a signature): { ok, filled, error }; not saved. |
| `form.runAction(action, form)` | What a menu item's Action does: "openForm", "save", "quit"... |
| `form.close()` | Close the form. |

## Properties every element has

Every element has a **Name** (what code calls it), **Left**, **Top**, **Width** and **Height**
(`x`, `y`, `width`, `height`), and these:

| Property | In code | What it holds | Default |
|---|---|---|---|
| Visible | `visible` | True or False | True |
| Enabled | `enabled` | True or False | True |
| ToolTipText | `toolTip` | text |  |
| AnchorAcross | `anchorAcross` | Left / Right / Stretch / Center / Proportional | `Left` |
| AnchorDown | `anchorDown` | Top / Bottom / Stretch / Center / Proportional | `Top` |
| TabControl | `tabControl` | a TabControl's Name |  |
| TabPage | `tabPage` | whole number | `0` |

Elements that show text have the **appearance** properties, and elements that show a field
of the form's record have **DataField** (each element below says which it has):

| Property | In code | What it holds | Default |
|---|---|---|---|
| ForeColor | `foreColor` | colour |  |
| BackColor | `backColor` | colour |  |
| FontName | `fontFamily` | font name |  |
| FontSize | `fontSize` | whole number | `0` |
| FontBold | `fontBold` | True or False | False |
| FontItalic | `fontItalic` | True or False | False |
| FontUnderline | `fontUnderline` | True or False | False |
| DataField | `field` | a field of the table |  |

And in code:

| | |
|---|---|
| `element.visible` | Whether it's shown. |
| `element.enabled` | Whether it can be used. |
| `element.toolTip` | What it says when the pointer rests on it. |
| `element.x` | From the form's left edge. |
| `element.y` | From the form's top edge. |
| `element.width` | Its width. |
| `element.height` | Its height. |
| `element.error` | What validation refused for its DataField ("" if nothing). |
| `element.forceActiveFocus()` | Give it the keyboard. |

## Label

New ones are named label1, label2 and so on. It has the appearance properties and DataField too.

| Property | In code | What it holds | Default |
|---|---|---|---|
| Caption | `text` | text, several lines | `Label` |
| Alignment | `alignment` | Left / Center / Right | `Left` |
| WordWrap | `wordWrap` | True or False | False |
| BorderStyle | `borderStyle` | None / Single / Sunken | `None` |

| Event | When |
|---|---|
| clicked | The label was clicked. |

In code:

| | |
|---|---|
| `label1.shown` | What it shows (its DataField's value, or its Caption). |

## TextBox

New ones are named textBox1, textBox2 and so on. It has the appearance properties and DataField too.

| Property | In code | What it holds | Default |
|---|---|---|---|
| Text | `text` | text, several lines |  |
| MultiLine | `multiLine` | True or False | False |
| Locked | `readOnly` | True or False | False |
| Password | `password` | True or False | False |
| MaxLength | `maxLength` | whole number | `0` |
| Alignment | `alignment` | Left / Center / Right | `Left` |

| Event | When |
|---|---|
| changed | The text was edited. |
| accepted | Enter was pressed. |
| gotFocus | The box has the keyboard. |
| lostFocus | The keyboard went elsewhere. |

In code:

| | |
|---|---|
| `textBox1.selectAll()` | Select everything in it. |

## NumberBox

New ones are named numberBox1, numberBox2 and so on. It has the appearance properties and DataField too.

| Property | In code | What it holds | Default |
|---|---|---|---|
| Value | `value` | number | `0` |
| Min | `min` | number | `0` |
| Max | `max` | number | `100` |
| Step | `step` | number | `1` |
| Decimals | `decimals` | whole number | `0` |
| Thousands | `thousands` | True or False | False |
| Suffix | `suffix` | text |  |
| Locked | `readOnly` | True or False | False |

| Event | When |
|---|---|
| changed | The number was changed: numberBox1.value. |
| accepted | Enter was pressed in it. |

In code:

| | |
|---|---|
| `numberBox1.value` | The number in it. |
| `numberBox1.blank` | True when it's empty (one with a DataField can be). |
| `numberBox1.min` | The least it can be. |
| `numberBox1.max` | The most it can be. |
| `numberBox1.step` | How far an arrow moves it. |
| `numberBox1.text` | The number as it shows: "12,500" (to read). |
| `numberBox1.selectAll()` | Select what's in it. |

## Button

New ones are named button1, button2 and so on. It has the appearance properties too.

| Property | In code | What it holds | Default |
|---|---|---|---|
| Caption | `text` | text | `Button` |
| Icon | `icon` | icon (Icon chooser) |  |
| Default | `isDefault` | True or False | False |

| Event | When |
|---|---|
| clicked | The button was pressed. |

## CheckBox

New ones are named checkBox1, checkBox2 and so on. It has the appearance properties and DataField too.

| Property | In code | What it holds | Default |
|---|---|---|---|
| Caption | `text` | text | `CheckBox` |
| Value | `checked` | True or False | False |

| Event | When |
|---|---|
| clicked | The box was ticked or cleared. |

In code:

| | |
|---|---|
| `checkBox1.toggle()` | Tick or clear it, as a click does. |

## OptionButton

New ones are named option1, option2 and so on. It has the appearance properties and DataField too.

| Property | In code | What it holds | Default |
|---|---|---|---|
| Caption | `text` | text | `Option` |
| Value | `checked` | True or False | False |
| Group | `group` | text |  |
| OptionValue | `optionValue` | text |  |

| Event | When |
|---|---|
| clicked | The option was chosen. |

In code:

| | |
|---|---|
| `option1.choose()` | Choose it, as a click does. |

## ComboBox

New ones are named comboBox1, comboBox2 and so on. It has the appearance properties and DataField too.

| Property | In code | What it holds | Default |
|---|---|---|---|
| List | `items` | list, one per line |  |
| ListIndex | `currentIndex` | whole number | `-1` |

| Event | When |
|---|---|
| changed | Another item was chosen. |

In code:

| | |
|---|---|
| `comboBox1.text` | The item chosen, as it shows. |
| `comboBox1.value` | The value chosen (a Lookup's: the record's id). |
| `comboBox1.choose(index)` | Choose the item at index (from 0). |
| `comboBox1.openList()` | Drop the list down. |

## ListBox

New ones are named listBox1, listBox2 and so on. It has the appearance properties and DataField too.

| Property | In code | What it holds | Default |
|---|---|---|---|
| List | `items` | list, one per line |  |
| ListIndex | `currentIndex` | whole number | `-1` |

| Event | When |
|---|---|
| changed | Another item was chosen. |
| doubleClicked | An item was double-clicked. |

In code:

| | |
|---|---|
| `listBox1.text` | The item chosen, as it shows. |
| `listBox1.value` | The value chosen. |
| `listBox1.choose(index)` | Choose the item at index (from 0). |

## TreeView

New ones are named treeView1, treeView2 and so on. It has the appearance properties too.

| Property | In code | What it holds | Default |
|---|---|---|---|
| Nodes | `items` | list, one per line |  |
| DataTable | `table` | a table |  |
| GroupBy | `groupBy` | list, one per line |  |
| LabelField | `labelField` | text |  |
| OrderBy | `orderBy` | text |  |
| LevelIcons | `levelIcons` | list, one per line |  |
| OpenLevels | `openLevels` | whole number | `0` |

| Event | When |
|---|---|
| changed | Another node was chosen: treeView1.selected (its text, and what code gave it), treeView1.path, treeView1.record. |
| doubleClicked | A node was double-clicked, or Enter pressed on it. |
| opening | A node with lazy: true is opening for the first time: give it its nodes with treeView1.setChildren(treeView1.openedNode, [...]). |

In code:

| | |
|---|---|
| `treeView1.nodes` | What's in it, from code: [{ text: "Queen", icon: "people", children: [{ text: "Jazz" }] }]. A node can hold anything else you give it. |
| `treeView1.selected` | The chosen node, with all it was given (null: none). |
| `treeView1.text` | The chosen node's text. |
| `treeView1.path` | The texts down to the chosen node: ["Queen", "Jazz"]. |
| `treeView1.record` | The chosen node's record, with a DataTable (null: a group). |
| `treeView1.select(what)` | Choose a node, by its path (["Queen", "Jazz"]), its text or itself; null for none. False if there isn't one. |
| `treeView1.expand(what)` | Open a node. |
| `treeView1.collapse(what)` | Close a node. |
| `treeView1.expandAll()` | Open them all. |
| `treeView1.collapseAll()` | Close them all. |
| `treeView1.setChildren(node, nodes)` | Give a node what's in it (a lazy one, in opening). |
| `treeView1.openedNode` | The node that's opening (in opening). |
| `treeView1.find(fn)` | The first node the function you give says yes to: { node, key }, or null. |
| `treeView1.refresh()` | Show changes made inside nodes; read the DataTable again. |

## Frame

New ones are named frame1, frame2 and so on. It has the appearance properties too.

| Property | In code | What it holds | Default |
|---|---|---|---|
| Caption | `text` | text | `Frame` |

## TabControl

New ones are named tabControl1, tabControl2 and so on. It has the appearance properties too. (The Toolbox calls it Tabs.)

| Property | In code | What it holds | Default |
|---|---|---|---|
| Pages | `pages` | list, one per line |  |
| CurrentPage | `currentPage` | whole number | `0` |

| Event | When |
|---|---|
| changed | Another page was chosen: tabControl1.currentPage (0 is the first), tabControl1.page (its title). |

In code:

| | |
|---|---|
| `tabControl1.currentPage` | The page showing (0 is the first): set it to show another. |
| `tabControl1.page` | Its title (to read). |
| `tabControl1.pages` | The pages' titles, a list. |
| `tabControl1.pageNumber(title)` | A page's number by its title: -1 if there's none. |

## Image

New ones are named image1, image2 and so on.

| Property | In code | What it holds | Default |
|---|---|---|---|
| Picture | `picture` | picture |  |
| SizeMode | `sizeMode` | Stretch / Fit / Center / Tile | `Fit` |
| BorderStyle | `borderStyle` | None / Single / Sunken | `None` |
| BackColor | `backColor` | colour |  |

| Event | When |
|---|---|
| clicked | The picture was clicked. |

## Shape

New ones are named shape1, shape2 and so on.

| Property | In code | What it holds | Default |
|---|---|---|---|
| Shape | `shape` | Rectangle / Rounded Rectangle / Oval / Horizontal Line / Vertical Line | `Rectangle` |
| FillColor | `backColor` | colour |  |
| BorderColor | `borderColor` | colour | `#000000` |
| BorderWidth | `borderWidth` | whole number | `1` |

## DataGrid

New ones are named grid1, grid2 and so on. It has the appearance properties too.

| Property | In code | What it holds | Default |
|---|---|---|---|
| DataTable | `table` | a table |  |
| Columns | `columns` | list, one per line |  |
| Search | `search` | text |  |
| OrderBy | `orderBy` | text |  |
| Descending | `descending` | True or False | False |
| AllowSort | `sortable` | True or False | True |
| ShowFilters | `showFilters` | True or False | False |
| ResizeColumns | `resizeColumns` | True or False | True |
| RowsPerPage | `rowsPerPage` | whole number | `0` |
| MultiSelect | `multiSelect` | True or False | False |
| MenuItems | `menuItems` | list, one per line |  |
| RowHeight | `rowHeight` | whole number | `0` |
| NegativeColor | `negativeColor` | colour |  |
| Summary | `summary` | list, one per line |  |
| SummaryLabel | `summaryLabel` | text | `Total` |
| SummaryBold | `summaryBold` | True or False | True |
| RefreshOn | `refreshOn` | list, one per line |  |
| FollowForm | `followForm` | True or False | True |

| Event | When |
|---|---|
| rowSelected | A row was chosen: grid.currentId is its id, grid.currentRow the record. |
| rowActivated | A row was double-clicked. |
| sorted | A click on a heading (or grid.sortBy) sorted the rows: grid.orderBy, grid.descending. |
| filtered | A filter box, grid.filters or grid.rowFilter changed the rows shown (grid.rows). |
| selectionChanged | Rows were chosen or let go (MultiSelect: Ctrl+click, Shift+click): grid.selectedIds, grid.selectedRows. |
| menuOpening | The right-click menu is about to open, on grid.selectedRows: turn items off with grid.setMenuEnabled(item, false). |
| menuItemClicked | An item of the right-click menu (MenuItems) was chosen: grid.menuItem is it, grid.selectedRows the rows. |
| pageChanged | Another page is shown (RowsPerPage): grid.page, of grid.pageCount. |
| columnResized | A column was made wider or narrower: grid.resizedColumn is its field, grid.columnWidth(field) its width. |

In code:

| | |
|---|---|
| `grid1.rows` | The records it lists (with RowsPerPage: the page's). |
| `grid1.currentIndex` | The row chosen (-1 none). |
| `grid1.currentRow` | The record chosen (null if none). |
| `grid1.currentId` | Its id. |
| `grid1.refresh()` | Read the records again. |
| `grid1.select(index, activate)` | Choose a row. |
| `grid1.indexOfId(id)` | The row of a record. |
| `grid1.print(options, function (r) { })` | The Print window for its rows: { title, subtitle, groupBy: "Kind", columns, labels, paper, landscape }. |
| `grid1.printToPdf(path, options, function (r) { })` | Its rows into a PDF: r { ok, error, pages }. |
| `grid1.hasMore` | An API's table read a page at a time: there are more after the rows it shows. |
| `grid1.loadMore()` | The next page of an API's table (what More... at its end does). |
| `grid1.search` | Only records with this text in a text field. |
| `grid1.orderBy` | The field the rows are sorted by ("": the order they were made in). |
| `grid1.descending` | Sorted the other way: Z to A, largest first. |
| `grid1.sortBy(field, descending)` | Sort by a field, as a click on its heading does (sorted runs). |
| `grid1.sortable` | A click on a heading sorts by it (AllowSort). |
| `grid1.where` | Only the records that match, asked of the database: { Kind: "Friend", Age: { op: ">=", value: 18 } } (Db.select's where). |
| `grid1.showFilters` | A filter box under each heading (ShowFilters). |
| `grid1.filters` | The filter boxes' text, by field: { Name: "smith", Age: ">= 18" }. |
| `grid1.setFilter(field, text)` | A column's filter: "smith" (shows it), "= x", "<> x", "< x", "<= x", "> x", ">= x", "=" (empty), "<>" (not empty); "" none. |
| `grid1.filterText(field)` | A column's filter, as text ("" none). |
| `grid1.clearFilters()` | No filters in the boxes. |
| `grid1.rowFilter` | A function of the record: only the rows it says true for are shown (null: all). |
| `grid1.refilter()` | The filters again, on the rows read (after what rowFilter reads changes). |
| `grid1.allRows` | The records read, before the filter boxes and rowFilter (rows: those shown; matching: those that get through, on every page). |
| `grid1.resizeColumns` | A heading's right edge can be dragged to resize its column (ResizeColumns). |
| `grid1.columnWidth(field)` | A column's width now, in pixels. |
| `grid1.setColumnWidth(field, pixels)` | Make a column so wide (columnResized runs). |
| `grid1.fitColumn(field)` | A column as wide as its heading and the widest of what it shows (what a double-click on the edge does). |
| `grid1.resetColumnWidths()` | The widths back as Columns gives them. |
| `grid1.userWidths` | The widths dragged or set, by field: { Title: 180 }. Set it to put saved widths back. |
| `grid1.resizedColumn` | In columnResized: the column's field. |
| `grid1.rowsPerPage` | So many rows to a page, with a bar at the foot to page through them (0: all on one page). |
| `grid1.page` | The page shown, from 1 (set it to go to another). |
| `grid1.pageCount` | How many pages there are. |
| `grid1.goToPage(n)` | Show page n (from 1). |
| `grid1.nextPage()` | The next page. |
| `grid1.previousPage()` | The page before. |
| `grid1.firstPage()` | The first page. |
| `grid1.lastPage()` | The last page. |
| `grid1.matching` | The records that get through the filters, on every page (rows: the page's). |
| `grid1.multiSelect` | Ctrl+click, Shift+click, Shift+arrows and Ctrl+A choose several rows (MultiSelect). |
| `grid1.selectedIds` | The ids of the rows chosen (on any page). |
| `grid1.selectedRows` | The records chosen, in the grid's order. |
| `grid1.selectionCount` | How many rows are chosen. |
| `grid1.isSelected(id)` | Whether a record's row is chosen. |
| `grid1.selectIds(ids)` | Choose these records' rows (only the first without MultiSelect). |
| `grid1.setSelected(id, on)` | Choose a record's row, or let it go. |
| `grid1.selectAll()` | Choose all the rows that match (MultiSelect). |
| `grid1.clearSelection()` | No rows chosen. |
| `grid1.clickRow(index, keys)` | A click on a row of the page, with keys held: "ctrl", "shift" or "ctrl shift". |
| `grid1.menuItems` | The right-click menu: ["&Edit", "&View", "-", "&Delete"] ("-" a line), or { text, name, enabled }. |
| `grid1.menuItem` | In menuItemClicked: the item chosen (its name, else its text without &: "Delete"). |
| `grid1.setMenuEnabled(item, on)` | Turn a menu item off or on (in menuOpening, by what's chosen). |
| `grid1.openMenu(x, y)` | Open the right-click menu there, in the grid. |
| `grid1.chooseMenuItem(item)` | Run an item, as choosing it from the menu does. |
| `grid1.formats` | Each column's format, by field: { Balance: "money", Rate: "percent", Day: "number" } (money, money0, number, number2, percent, percent1, text; icon: an icon's name, image: a picture's path or address; and red, bold). Columns can say it too: "Balance:96:money". |
| `grid1.negativeColor` | The colour of negative numbers in every number column ("#c00000"; "": the text's). |
| `grid1.currencySymbol` | money's symbol ("$"). |
| `grid1.rowStyle` | A function of the record: { foreColor, backColor, fontBold, fontItalic } for its row (null: none). |
| `grid1.cellStyle` | A function (field, value, record): { foreColor, backColor, fontBold, fontItalic, icon } for a cell; over rowStyle (icon: one of Wayland 95's icons before the text). |
| `grid1.cellText(value, column)` | A value as a column shows it, by its format: grid.cellText(-12.5, grid.shownFields[1]). |
| `grid1.summary` | A row pinned under the rows that totals columns: { Balance: "sum", Name: "count" } (sum, count, average, min, max), of every row that gets through the filters. |
| `grid1.summaryValues` | The summary's values, by field: { Balance: 7772.48 }. |
| `grid1.summaryValue(field)` | A column's total (null: none). |
| `grid1.summaryLabel` | What the summary row says in its first column when that column has no total ("Total"). |
| `grid1.summaryBold` | The summary row in bold (true). |
| `grid1.computed` | Calculated columns: { Balance: function (row) { return ...; } }, shown as "=Balance" in Columns; they can be sorted, filtered and totalled. |
| `grid1.refreshOn` | Other tables whose changes read the rows again: ["Transactions"] (a calculated column's sources). |
| `grid1.rowHeight` | The rows' height in pixels (RowHeight; 0: a line of text's): taller for pictures and big icons. |
| `grid1.pictureUrl(value)` | A picture cell's value as an address: a path ("~/a.jpg"), a web address, a data: URL or plain base64. |

## Menu

New ones are named menu1, menu2 and so on. It sits across the top of the form.

| Property | In code | What it holds | Default |
|---|---|---|---|
| Menus | `menus` | menus (Menu Editor) |  |

| Event | When |
|---|---|
| itemClicked | A menu item was chosen (after its Action): menu1.item is its Name. |

In code:

| | |
|---|---|
| `menu1.item` | The Name of the item chosen last (in itemClicked). |
| `menu1.setEnabled(name, on)` | Enable or disable an item: menu1.setEnabled("fileSave", false) |
| `menu1.setChecked(name, on)` | Put a check by an item, or take it off. |
| `menu1.setText(name, text)` | Change an item's Caption. |
| `menu1.itemNamed(name)` | An item: { text, name, enabled... } |

## ToolBar

New ones are named toolBar1, toolBar2 and so on. It sits across the top of the form.

| Property | In code | What it holds | Default |
|---|---|---|---|
| Buttons | `buttons` | buttons (Menu Editor) |  |
| ShowCaptions | `showCaptions` | True or False | True |
| BackColor | `backColor` | colour |  |

| Event | When |
|---|---|
| itemClicked | A button was pressed (after its Action): toolBar1.item is its Name. |

In code:

| | |
|---|---|
| `toolBar1.item` | The Name of the button pressed last (in itemClicked). |
| `toolBar1.setEnabled(name, on)` | Enable or disable a button. |
| `toolBar1.setChecked(name, on)` | Push a button in, or let it out. |
| `toolBar1.setText(name, text)` | Change a button's Caption. |
| `toolBar1.itemNamed(name)` | A button: { text, name, ... } |

## StatusBar

New ones are named statusBar1, statusBar2 and so on. It sits across the top of the form. It has the appearance properties too.

| Property | In code | What it holds | Default |
|---|---|---|---|
| Panels | `panels` | list, one per line |  |
| ShowGrip | `showGrip` | True or False | True |

| Event | When |
|---|---|
| clicked | A panel was clicked: statusBar1.panel (0 is the first). |

In code:

| | |
|---|---|
| `statusBar1.text` | What the first panel says. |
| `statusBar1.setText(panel, text)` | What a panel says (0 is the first): statusBar1.setText(1, "12 songs"). |
| `statusBar1.textOf(panel)` | What a panel says now. |
| `statusBar1.panel` | The panel clicked last (in clicked). |
| `statusBar1.panels` | The panels the form opens with ("0 songs:120"). |
| `statusBar1.count` | How many panels it has. |

## DateTimePicker

New ones are named datePicker1, datePicker2 and so on. It has the appearance properties and DataField too. (The Toolbox calls it Date.)

| Property | In code | What it holds | Default |
|---|---|---|---|
| Mode | `mode` | Date / Date and Time / Time | `Date` |
| Value | `value` | text |  |
| DateFormat | `dateFormat` | Short / Long / yyyy-MM-dd / MM/dd/yyyy / M/d/yyyy / dd/MM/yyyy / d/M/yyyy / dd.MM.yyyy / dd-MM-yyyy / d MMM yyyy / d MMMM yyyy / MMM d, yyyy / MMMM d, yyyy / ddd, MMM d, yyyy / dddd, MMMM d, yyyy / Custom | `Short` |
| TimeFormat | `timeFormat` | Short / Long / h:mm AP / h:mm:ss AP / HH:mm / HH:mm:ss / Custom | `Short` |
| CustomDateFormat | `customDateFormat` | text |  |
| CustomTimeFormat | `customTimeFormat` | text |  |
| EarliestDate | `earliestDate` | text |  |
| LatestDate | `latestDate` | text |  |
| EarliestTime | `earliestTime` | text |  |
| LatestTime | `latestTime` | text |  |
| MinuteStep | `minuteStep` | whole number | `1` |
| TimeZone | `timeZone` | time zone |  |
| FirstDayOfWeek | `firstDayOfWeek` | Sunday / Monday / Saturday | `Sunday` |
| AllowBlank | `allowBlank` | True or False | True |

| Event | When |
|---|---|
| changed | The date or time was changed: datePicker1.value (as kept), .text (as shown), .date (a Date). |

In code:

| | |
|---|---|
| `datePicker1.value` | The date or time as it's kept: "2030-01-01", "14:30:00", "2030-01-01T14:30:00" ("": none). Can be set to "today+7". |
| `datePicker1.text` | What it shows, in its DateFormat and TimeFormat. |
| `datePicker1.date` | The value as a JavaScript Date (null for none). |
| `datePicker1.clear()` | No date or time. |
| `datePicker1.setToday()` | Today, or now. |
| `datePicker1.step(n, minutes)` | On n days (or n MinuteSteps with minutes true; a time: always). |
| `datePicker1.openCalendar()` | Drop the calendar down. |

## MediaPlayer

New ones are named player1, player2 and so on. It has the appearance properties and DataField too.

| Property | In code | What it holds | Default |
|---|---|---|---|
| Source | `source` | sound or video file |  |
| Embed | `embed` | True or False | True |
| AutoPlay | `autoPlay` | True or False | False |
| Loop | `loop` | True or False | False |
| Volume | `volume` | whole number | `100` |
| Mute | `muted` | True or False | False |
| ShowControls | `showControls` | True or False | True |
| MediaKeys | `mediaKeys` | True or False | False |
| Equalizer | `equalizer` | True or False | False |
| EqPreset | `eqPreset` | Flat / Rock / Pop / Jazz / Classical / Dance / Metal / Bass Boost / Treble Boost / Vocal / Loudness / Headphones | `Flat` |
| EqPreamp | `eqPreamp` | whole number | `0` |
| FillMode | `fillMode` | Fit / Stretch / Crop | `Fit` |

| Event | When |
|---|---|
| started | It started playing (or went on after a pause). |
| paused | It was paused. |
| stopped | It was stopped (Stop, or player1.stop()). |
| finished | It played to the end (a Loop one never does). |
| failed | It can't be played: player1.errorString says why. |
| loaded | The file is open: player1.duration and its tags (player1.title, artist, album, trackNumber...) are known. |
| positionChanged | It moved on (several times a second while it plays): player1.position, in milliseconds. |
| nextTrack | The keyboard's Next key, or the sound menu's ⏭, was pressed (MediaKeys): play the next one. |
| previousTrack | The keyboard's Previous key, or the sound menu's ⏮, was pressed (MediaKeys): play the one before. |

In code:

| | |
|---|---|
| `player1.play()` | Start playing (or go on after a pause). |
| `player1.pause()` | Pause. |
| `player1.stop()` | Stop, back to the start. |
| `player1.toggle()` | Play or pause. |
| `player1.seek(ms)` | Go to a place, in milliseconds: player1.seek(60000) is a minute in. |
| `player1.source` | What it plays: a file ("/home/me/song.mp3") or a web address. |
| `player1.isPlaying` | True while it plays. |
| `player1.isPaused` | True while it's paused. |
| `player1.position` | Where it is, in milliseconds. |
| `player1.duration` | How long it is, in milliseconds. |
| `player1.volume` | How loud, 0 to 100. |
| `player1.muted` | No sound. |
| `player1.loop` | Start again at the end. |
| `player1.hasVideo` | True for a video. |
| `player1.hasAudio` | True if it has sound. |
| `player1.title` | Its title (or its file's name). |
| `player1.errorString` | What went wrong ("" if nothing). |
| `player1.clock(ms)` | Milliseconds as a time: "3:05". |
| `player1.artist` | The file's artist (its tags; "" if it hasn't one). |
| `player1.album` | The file's album. |
| `player1.albumArtist` | The album's artist. |
| `player1.genre` | The file's genre. |
| `player1.trackNumber` | Its number on the album (0: none). |
| `player1.year` | Its year (0: none). |
| `player1.levels` | What the sound's doing: each band, low to high, 0 to 1 (a Visualizer draws them). |
| `player1.peaks` | Where each band last reached, falling slowly. |
| `player1.level` | How loud it is now, 0 to 1. |
| `player1.waveform` | The wave now: 64 points, -1 to 1. |
| `player1.levelLeft` | The left meter now, 0 to 1 (-60 dBFS to 0), as a Recorder's. |
| `player1.levelRight` | The right meter now, 0 to 1. |
| `player1.holdLeft` | The left meter's peak line (held 1.5 s, then falling). |
| `player1.holdRight` | The right meter's peak line. |
| `player1.dbLeft` | The left channel's peak now, dBFS (-140: nothing). |
| `player1.dbRight` | The right channel's peak now, dBFS. |
| `player1.clipLeft` | A sample at full scale on the left in the last 2 s. |
| `player1.clipRight` | One on the right in the last 2 s. |
| `player1.coverArt` | The file's own picture, as a file:// URL ("" if it hasn't one): coverImage.picture = player1.coverArt |
| `player1.mediaKeys` | Whether the media keys and the sound menu control it. |
| `player1.equalizer` | Whether its sound goes through the equalizer. |
| `player1.eqGains` | The equalizer's ten bands in dB (-12 to +12), from 31 Hz up: player1.eqGains = [4, 3, 0, 0, 0, 0, 0, 2, 3, 4] |
| `player1.eqPreamp` | The equalizer's preamp in dB. |
| `player1.eqFrequencies` | The bands: 31, 62, 125... 16000 Hz. |
| `player1.eqPresets` | The presets' names. |
| `player1.eqPresetNow` | The preset the bands are ("Custom" if none). |
| `player1.setEqGain(band, dB)` | One band: player1.setEqGain(0, 6) (31 Hz up 6 dB). |
| `player1.applyEqPreset(name)` | A preset's bands: player1.applyEqPreset("Rock"). |

## Visualizer

New ones are named visualizer1, visualizer2 and so on.

| Property | In code | What it holds | Default |
|---|---|---|---|
| Player | `player` | a MediaPlayer or Recorder's Name |  |
| Style | `style` | Spectrum / Oscilloscope / Meter / Stereo Meter | `Spectrum` |
| Bars | `bars` | whole number | `20` |
| ShowPeaks | `showPeaks` | True or False | True |
| ForeColor | `foreColor` | colour |  |
| BackColor | `backColor` | colour |  |
| PeakColor | `peakColor` | colour |  |
| BorderStyle | `borderStyle` | None / Single / Sunken | `Sunken` |

| Event | When |
|---|---|
| clicked | It was clicked (to change its Style, say: vis1.style = "Oscilloscope"). |

In code:

| | |
|---|---|
| `visualizer1.player` | The MediaPlayer's (or Recorder's) Name. |
| `visualizer1.style` | Spectrum, Oscilloscope, Meter or Stereo Meter (left and right). |
| `visualizer1.bars` | How many bars Spectrum has. |

## Equalizer

New ones are named equalizer1, equalizer2 and so on.

| Property | In code | What it holds | Default |
|---|---|---|---|
| Player | `player` | a MediaPlayer's Name |  |
| ShowPresets | `showPresets` | True or False | True |
| ShowPreamp | `showPreamp` | True or False | True |

| Event | When |
|---|---|
| changed | It was changed (on or off, a band, the preamp, a preset): eq1.player's equalizer, eqGains, eqPreamp. |

In code:

| | |
|---|---|
| `equalizer1.player` | The MediaPlayer's Name. |
| `equalizer1.target` | The MediaPlayer itself (its eqGains, eqPreamp, equalizer). |

## ProgressBar

New ones are named progress1, progress2 and so on. It has DataField too.

| Property | In code | What it holds | Default |
|---|---|---|---|
| Min | `min` | number | `0` |
| Max | `max` | number | `100` |
| Value | `value` | number | `0` |
| Busy | `busy` | True or False | False |
| ShowPercent | `showPercent` | True or False | False |
| BarColor | `foreColor` | colour |  |

In code:

| | |
|---|---|
| `progress1.value` | How far along it is, from min to max. |
| `progress1.min` | Where it starts: 0. |
| `progress1.max` | Where it's done: 100, or how many there are to do. |
| `progress1.percent` | How far along, 0 to 100 (to read). |
| `progress1.busy` | True while how far along isn't known: blocks sweep across. |
| `progress1.showPercent` | Whether the percentage is beside it. |

## Slider

New ones are named slider1, slider2 and so on. It has DataField too.

| Property | In code | What it holds | Default |
|---|---|---|---|
| Min | `min` | whole number | `0` |
| Max | `max` | whole number | `100` |
| Value | `value` | whole number | `0` |
| SmallChange | `smallChange` | whole number | `1` |
| LargeChange | `largeChange` | whole number | `10` |
| TickCount | `tickCount` | whole number | `11` |
| Orientation | `orientation` | Horizontal / Vertical | `Horizontal` |

| Event | When |
|---|---|
| changed | It was moved (dragged, clicked or with the keys): slider1.value. |

In code:

| | |
|---|---|
| `slider1.value` | Where it is, from min to max. |
| `slider1.min` | The value at the left (or bottom). |
| `slider1.max` | The value at the right (or top). |

## Timer

New ones are named timer1, timer2 and so on.

| Property | In code | What it holds | Default |
|---|---|---|---|
| Interval | `interval` | whole number | `1000` |

| Event | When |
|---|---|
| timer | Interval milliseconds have gone by (while it's Enabled): timer1.count is how many times. |

In code:

| | |
|---|---|
| `timer1.interval` | Milliseconds between its timer events. |
| `timer1.enabled` | Whether it's running (false stops it). |
| `timer1.start()` | Start it (count from 0). |
| `timer1.stop()` | Stop it. |
| `timer1.restart()` | Wait a whole Interval from now. |
| `timer1.running` | True while it's going. |
| `timer1.count` | How many times it's gone off since it started. |

## Graph

New ones are named graph1, graph2 and so on. It has the appearance properties too.

| Property | In code | What it holds | Default |
|---|---|---|---|
| Graph | `graph` | the Graph Editor |  |
| PlotColor | `plotColor` | colour |  |

| Event | When |
|---|---|
| clicked | A bar, point or slice was clicked: graph1.clickedLabel, clickedValue (a stock graph: the close), clickedSeries, clickedIndex (-1: not one), clickedItem (all of it). |

In code:

| | |
|---|---|
| `graph1.refresh()` | Read its table again (it does when the table changes). |
| `graph1.setData(labels, series)` | Its data from code: graph1.setData(["Jan", "Feb"], [{ name: "Sales", values: [3, 5] }]) (or one list of numbers). |
| `graph1.itemAt(x, y)` | What's drawn there: { label, value, name, series, index } or null (a stock graph's bar: and open, high, low, close, volume, change). |
| `graph1.tick(label, price, volume)` | A stock graph's trade as it happens: graph1.tick("10:31", 101.25, 300). The same label as the last bar: that bar; a new one: a new bar. |
| `graph1.addBar(label, open, high, low, close, volume)` | A whole bar on a stock graph (the same label as the last: that bar again). |
| `graph1.indicator(name)` | What an indicator works out to, a value for each label: graph1.indicator("RSI 14"), "SMA 20", "EMA 50", "VWAP" (a list); "Bollinger 20 2" { upper, middle, lower }; "MACD" { MACD, signal, histogram }; "Stochastic 14 3" { K, D }. |
| `graph1.labels` | The labels across (or a pie's slices). |
| `graph1.series` | The values: [{ name, values }]. |
| `graph1.graphType` | Column, Bar, Line, Area, Pie, Doughnut, Scatter; or a stock graph: Candlestick, Heikin-Ashi, OHLC, HLC, Price. |
| `graph1.title` | Its title. |
| `graph1.overlays` | A stock graph's lines over the prices: ["SMA 20", "EMA 50", "Bollinger 20 2", "VWAP"]. |
| `graph1.studies` | A stock graph's panes under the prices: ["Volume", "RSI 14", "MACD 12 26 9", "Stochastic 14 3"]. |
| `graph1.maxBars` | How many bars tick() and addBar() keep (0: all of them). |
| `graph1.legend` | None, Right, Bottom or Top. |
| `graph1.stacked` | Columns, bars or areas on top of each other. |
| `graph1.showValues` | Each value written on the graph. |
| `graph1.clickedLabel` | The label of what was clicked (in clicked). |
| `graph1.clickedValue` | Its value. |
| `graph1.clickedSeries` | Its series' name. |
| `graph1.clickedIndex` | Which label it is (from 0; -1: not a bar, point or slice). |
| `graph1.clickedItem` | All of what was clicked (a stock graph's bar: open, high, low, close, volume, change), or null. |

## AIChat

New ones are named chat1, chat2 and so on. It has the appearance properties too.

| Property | In code | What it holds | Default |
|---|---|---|---|
| Model | `model` | claude-opus-5-5 / claude-sonnet-5-5 / claude-haiku-5-5 / claude-fable-5-2 | `claude-opus-5-5` |
| Instructions | `instructions` | text, several lines |  |
| Greeting | `greeting` | text | `Hello! What can I do for you?` |
| Effort | `effort` | Default / Low / Medium / High / XHigh / Max | `Default` |
| MaxTokens | `maxTokens` | whole number | `16000` |
| MaxSteps | `maxSteps` | whole number | `20` |
| DataAccess | `dataAccess` | None / Read / Read and Change | `Read` |
| FormAccess | `formAccess` | True or False | True |
| ApiAccess | `apiAccess` | True or False | False |
| ConfirmChanges | `confirmChanges` | True or False | True |
| ShowToolCalls | `showToolCalls` | True or False | True |

| Event | When |
|---|---|
| replied | Claude finished an answer: chat1.lastReply is its text. |
| toolUsed | Claude used a tool: chat1.lastTool is { name, input, result, isError }. |
| failed | Something went wrong (no key, no network, a refusal): chat1.errorString says what. |

In code:

| | |
|---|---|
| `chat1.send(text)` | Send a message, as if the person typed it (false if Claude is still answering). |
| `chat1.clear()` | Start a new conversation. |
| `chat1.cancel()` | Stop the answer under way. |
| `chat1.addTool(name, description, inputs, function (input) { })` | A tool of the app's own for Claude: chat1.addTool("get_stock", "How many of a product are in stock.", { product: { type: "string" } }, function (input) { return 7; }) |
| `chat1.removeTool(name)` | Take a tool of the app's away. |
| `chat1.busy` | True while Claude is answering. |
| `chat1.lastReply` | The text of Claude's last answer. |
| `chat1.lastTool` | The last tool Claude used: { name, input, result, isError }. |
| `chat1.errorString` | What went wrong last ("" if nothing). |
| `chat1.hasKey` | Whether the app has an Anthropic API key (Project > Properties). |
| `chat1.messages` | The conversation as Anthropic's API has it: [{ role, content }]. |
| `chat1.usage` | Tokens so far: { input, output }. |

## Recorder

New ones are named recorder1, recorder2 and so on. It has the appearance properties too.

| Property | In code | What it holds | Default |
|---|---|---|---|
| Source | `source` | text |  |
| Ballistics | `ballistics` | Peak / VU | `Peak` |
| SilenceLevel | `silenceLevel` | whole number | `-45` |
| SilenceSeconds | `silenceSeconds` | whole number | `10` |
| SilenceAfter | `silenceAfter` | whole number | `0` |
| Bands | `bands` | whole number | `20` |
| ShowScale | `showScale` | True or False | True |
| BorderStyle | `borderStyle` | None / Single / Sunken | `Sunken` |

| Event | When |
|---|---|
| started | It started recording (or went on after a pause). |
| paused | It was paused (recorder1.resume() goes on). |
| stopped | It stopped: the WAV (recorder1.path) is finished; recorder1.peak, clipped, rmsLeft, rmsRight and correlation are the take's. |
| silence | SilenceSeconds under SilenceLevel dBFS, after SilenceAfter ms of recording: the run-out groove (recorder1.stop() to stop by itself). |
| failed | It can't record, or stopped: recorder1.failure is "noDevice" (start() with no such device), "unplugged" (pulled out while recording; the WAV so far is kept, after its stopped event), "noSound", "format" or "file"; recorder1.errorString says why. |

In code:

| | |
|---|---|
| `recorder1.start(path)` | Start recording into a WAV (44.1 kHz, 24-bit stereo, written as it goes): recorder1.start("~/Music/side-a.wav"). "" records nowhere: just the meters and the take's numbers. False if it can't (errorString says why). |
| `recorder1.pause()` | Pause (the meters go on). |
| `recorder1.resume()` | Go on after a pause. |
| `recorder1.stop()` | Stop: the WAV is finished, and its peaks file written beside it. |
| `recorder1.reset()` | The meters and the take's numbers back to nothing. |
| `recorder1.clock(ms)` | Milliseconds as a time: "12:05". |
| `recorder1.status` | "stopped", "recording" or "paused". |
| `recorder1.isRecording` | True while it records. |
| `recorder1.isPaused` | True while it's paused. |
| `recorder1.elapsed` | How much it has recorded, in ms. |
| `recorder1.path` | The WAV it's recording into. |
| `recorder1.errorString` | What went wrong ("" if nothing). |
| `recorder1.device` | The device it's recording from. |
| `recorder1.sources` | The recording devices: [{ name, description, channels, isDefault }], kept up to date as they're plugged in and pulled out. |
| `recorder1.available` | Whether its Source (blank: a default) is plugged in now. |
| `recorder1.failure` | What went wrong, for code to tell apart: "noDevice" (start() with no such device), "unplugged" (pulled out while recording: the WAV so far is kept), "noSound", "format", "file"; "" if nothing. |
| `recorder1.levelLeft` | The left meter now, 0 to 1 (-60 dBFS to 0). |
| `recorder1.levelRight` | The right meter now, 0 to 1. |
| `recorder1.level` | The louder of the two. |
| `recorder1.dbLeft` | The left channel's peak now, dBFS. |
| `recorder1.dbRight` | The right channel's peak now, dBFS. |
| `recorder1.peak` | The loudest sample of the take, dBFS. |
| `recorder1.peakLeft` | The left channel's loudest, dBFS. |
| `recorder1.peakRight` | The right channel's loudest, dBFS. |
| `recorder1.rmsLeft` | The take's average loudness, left, dBFS. |
| `recorder1.rmsRight` | The take's average loudness, right, dBFS. |
| `recorder1.correlation` | How alike left and right are: 1 the same (mono), near 0 different, below 0 out of phase. |
| `recorder1.clipped` | Samples at full scale in the take. |
| `recorder1.clipLeft` | A clip on the left in the last 2 s. |
| `recorder1.clipRight` | A clip on the right in the last 2 s. |
| `recorder1.levels` | The spectrum: each band, low to high, 0 to 1 (a Visualizer draws them). |
| `recorder1.waveform` | The take so far: 10 points a second, 0 to 1. |
| `recorder1.quietFor` | How long it has been under SilenceLevel, in ms. |
| `recorder1.proAudio` | True when the device has more than two inputs (its 1 and 2 are left and right). |

## Waveform

New ones are named waveform1, waveform2 and so on. It has the appearance properties and DataField too.

| Property | In code | What it holds | Default |
|---|---|---|---|
| File | `file` | text |  |
| Recorder | `recorder` | a Recorder's Name |  |
| Player | `player` | a MediaPlayer's Name |  |
| Length | `length` | whole number | `0` |
| Editable | `editable` | True or False | True |
| SnapToQuiet | `snapToQuiet` | True or False | False |
| ShowTimes | `showTimes` | True or False | True |
| Follow | `follow` | True or False | True |
| MarkerColor | `markerColor` | colour |  |
| SelectionColor | `selectionColor` | colour |  |
| PlayheadColor | `playheadColor` | colour |  |
| BorderStyle | `borderStyle` | None / Single / Sunken | `Sunken` |

| Event | When |
|---|---|
| clicked | It was clicked (the playhead goes there, and the Player plays from there): waveform1.clickedTime, in ms. |
| markersChanged | A marker was added (double-click), moved (dragged) or taken away (right-click): waveform1.markers. |
| selectionChanged | A stretch was selected (dragged across) or the selection cleared: waveform1.selectionStart, selectionEnd (ms; -1: none). |
| loaded | The file's sound is drawn: waveform1.soundLength (ms). |

In code:

| | |
|---|---|
| `waveform1.file` | The sound it draws, a WAV, an MP3 or a FLAC: waveform1.file = "~/Music/side-a.wav". |
| `waveform1.markers` | The markers, in time order: [{ time, label, color }]. waveform1.markers = [{ time: 185000, label: "A2" }] |
| `waveform1.addMarker(ms, label, color)` | Add a marker: its index. |
| `waveform1.removeMarker(i)` | Take a marker away. |
| `waveform1.moveMarker(i, ms)` | Move a marker. |
| `waveform1.setMarkerLabel(i, label)` | Change a marker's label. |
| `waveform1.clearMarkers()` | No markers. |
| `waveform1.select(fromMs, toMs)` | Select a stretch. |
| `waveform1.clearSelection()` | No selection. |
| `waveform1.selectionStart` | Where the selection starts, ms (-1: none). |
| `waveform1.selectionEnd` | Where it ends, ms. |
| `waveform1.position` | The playhead, ms (the Player's position; -1: none). |
| `waveform1.seek(ms)` | The playhead there, and the Player plays from there. |
| `waveform1.clickedTime` | Where it was clicked, ms (in clicked). |
| `waveform1.zoomIn()` | Show half as much. |
| `waveform1.zoomOut()` | Show twice as much. |
| `waveform1.showAll()` | Show all of it. |
| `waveform1.zoomTo(fromMs, toMs)` | Show just that stretch. |
| `waveform1.scrollTo(ms)` | Show from there. |
| `waveform1.viewStart` | Where what's shown starts, ms. |
| `waveform1.viewLength` | How much is shown, ms. |
| `waveform1.duration` | The timeline's length, ms (its Length, or the sound's if that's longer). |
| `waveform1.soundLength` | The sound's own length, ms. |
| `waveform1.loading` | True while the file's envelope is worked out. |
| `waveform1.ready` | True once it's drawn. |
| `waveform1.errorString` | Why the file can't be drawn. |
| `waveform1.timeAt(x)` | The time at a point across it, ms. |
| `waveform1.xAt(ms)` | Where a time is across it. |
| `waveform1.peakAt(ms, channel)` | How loud it is there, 0 to 1: the louder channel, or channel "left" or "right". |
| `waveform1.quietestNear(ms, range)` | The quietest point within range ms (1000) of a time: to snap a split to. |

## TabPlayer

New ones are named tabs1, tabs2 and so on.

| Property | In code | What it holds | Default |
|---|---|---|---|
| Source | `source` | text |  |
| ViewMode | `viewMode` | Tab / Score / Tab + Score | `Tab` |
| Layout | `layout` | Page / Horizontal | `Page` |
| Zoom | `zoom` | whole number | `100` |
| Theme | `theme` | Light / Dark | `Light` |
| ShowChordDiagrams | `showChordDiagrams` | True or False | True |
| ShowLyrics | `showLyrics` | True or False | True |
| SelectBars | `selectBars` | True or False | True |
| SoundFont | `soundFont` | text |  |
| ScrollMode | `scrollMode` | Smart / Continuous / Off | `Smart` |
| Speed | `speed` | whole number | `100` |
| Transpose | `transpose` | whole number | `0` |
| TransposeNotation | `transposeNotation` | True or False | False |
| CountIn | `countIn` | True or False | False |
| Metronome | `metronome` | True or False | False |
| MetronomeVolume | `metronomeVolume` | whole number | `60` |
| Volume | `volume` | whole number | `80` |
| AutoSwitch | `autoSwitch` | True or False | False |
| BorderStyle | `borderStyle` | None / Single / Sunken | `Sunken` |

| Event | When |
|---|---|
| loaded | The file is read and drawn: tabs1.info, trackList, sections and barCount are known, and tabs1.tracks is [0]. |
| failed | The file can't be opened, or can't be played (no sound output, no SoundFont): tabs1.error says why. |
| rendered | It was drawn again (after a change of view, zoom, tracks or size). |
| beatClicked | A beat was clicked: the cursor is there, tabs1.position { bar, beat, ms, tick }. |
| positionChanged | The cursor moved, about 20 times a second while it plays: tabs1.position { bar, beat, ms, tick }. |
| barChanged | The cursor went into another bar: tabs1.position.bar. |
| selectionChanged | Bars were selected by dragging across them, or the selection cleared by a click: tabs1.selection { start, end }, or null. |
| started | It started playing, or went on after a pause. |
| paused | It was paused: the cursor stays. |
| stopped | It was stopped: the cursor is at the loop's start, or the beginning. |
| finished | It played to the end (never while it loops). |
| loopPassed | It went round the loop: tabs1.loopCount times since it started. |
| trackSwitched | AutoSwitch showed another track: tabs1.tracks. |
| soundFontLoaded | The SoundFont is ready: tabs1.soundFontName (tabs1.soundFontError if the one asked for couldn't be read). |

In code:

| | |
|---|---|
| `tabs1.source` | The tab file it shows, Guitar Pro 3 to 8 or MusicXML: tabs1.source = "~/Music/Tabs/riff.gp". Then its loaded or failed event. |
| `tabs1.load(path)` | As setting source, but the same file is read again. |
| `tabs1.loaded` | True once the file is read. |
| `tabs1.loading` | True while it's being read. |
| `tabs1.error` | Why the file can't be opened, or played ("" if nothing's wrong). |
| `tabs1.info` | The song: { title, subtitle, artist, album, words, music, tabber, copyright, notices, format, tempo, timeSignature, bars, durationMs, instruments }. |
| `tabs1.trackList` | The file's tracks: [{ index, name, shortName, family, strings, tuning, tuningName, tuningLabel, capo, program, percussion, hasLyrics }]. |
| `tabs1.tracks` | The tracks shown, by index: tabs1.tracks = [0, 1]. [0] when a file is loaded. |
| `tabs1.sections` | The song's sections: [{ bar, letter, text }] (bar from 1). |
| `tabs1.barCount` | How many bars it has. |
| `tabs1.duration` | How long it is with its repeats, ms, at the speed set. |
| `tabs1.viewMode` | "Tab", "Score" or "Tab + Score". |
| `tabs1.layout` | "Page" (lines that fill the width) or "Horizontal" (one long line). |
| `tabs1.zoom` | 50 to 200 percent. |
| `tabs1.theme` | "Light" or "Dark". |
| `tabs1.zoomIn()` | The next larger zoom: 50, 75, 90, 100, 110, 125, 150, 200. |
| `tabs1.zoomOut()` | The next smaller one. |
| `tabs1.zoomReset()` | 100. |
| `tabs1.position` | Where the cursor is: { bar, beat, ms, tick } (bar and beat from 1). |
| `tabs1.tempo` | The tempo there, in quarter notes a minute. |
| `tabs1.seekBar(bar)` | The cursor to a bar (from 1). |
| `tabs1.seekMs(ms)` | The cursor to a time. |
| `tabs1.nextBeat()` | The cursor a beat on, round the repeats as they're played. |
| `tabs1.prevBeat()` | A beat back. |
| `tabs1.nextLine()` | The cursor a line down. |
| `tabs1.prevLine()` | A line up. |
| `tabs1.toStart()` | The cursor to the loop's start, or the beginning. |
| `tabs1.play()` | Play from the cursor (from the loop's start, if it's looping and the cursor is outside it; after a bar of clicks with countIn). |
| `tabs1.pause()` | Pause: the cursor stays. |
| `tabs1.toggle()` | Play or pause. |
| `tabs1.stop()` | Stop, and the cursor to the loop's start, or the beginning. |
| `tabs1.isPlaying` | True while it plays. |
| `tabs1.speed` | 25 to 200 percent; the pitch stays. |
| `tabs1.transpose` | -12 to 12 semitones, as it sounds (not drums). |
| `tabs1.transposeNotation` | True: the written notes move by transpose too. |
| `tabs1.countIn` | A bar of clicks before it plays. |
| `tabs1.metronome` | A click on each beat. |
| `tabs1.metronomeVolume` | 0 to 100. |
| `tabs1.volume` | 0 to 100, of all of it. |
| `tabs1.scrollMode` | How it follows the cursor as it plays: "Smart" (when the next bar isn't in view), "Continuous" or "Off". |
| `tabs1.autoSwitch` | When the track shown rests for a bar, show another of the same family that plays (its trackSwitched event). |
| `tabs1.setLoop(start, end)` | Loop these bars (from 1, both included). |
| `tabs1.loopBar()` | Loop the bars selected, or the cursor's. |
| `tabs1.extendLoop(n)` | The loop's end n bars later (-1: earlier; it's never less than a bar). |
| `tabs1.clearLoop()` | No loop. |
| `tabs1.loop` | The loop: { start, end } or null. |
| `tabs1.looping` | Whether it goes round the loop: false plays on, and the loop is kept. |
| `tabs1.loopCount` | Times round the loop since it started playing. |
| `tabs1.setTrackVolume(index, volume)` | A track's volume, 0 to 100. |
| `tabs1.setTrackMute(index, on)` | Mute a track. |
| `tabs1.setTrackSolo(index, on)` | Solo a track: with any soloed, only those are heard. |
| `tabs1.resetMix()` | Every track at 100, none muted or soloed. |
| `tabs1.mix` | The mixer: [{ index, volume, mute, solo }]. |
| `tabs1.soundFont` | The .sf2 or .sf3 file it plays with ("": the one installed). |
| `tabs1.soundFontName` | The one in use, its file's name. |
| `tabs1.soundFontError` | Why the soundFont asked for isn't the one in use ("" if it is). |
| `tabs1.playNote(midi, ms)` | Sound one note, 60 is middle C (several at once: a chord). |
| `tabs1.scrollToCursor()` | Bring the cursor into view. |
| `tabs1.selection` | The bars selected: { start, end } (from 1, both included), or null. |
| `tabs1.selectBarRange(start, end)` | Select bars. |
| `tabs1.clearSelection()` | No bars selected. |
| `tabs1.print(options, done)` | The Print dialog, for the tracks shown as they're shown, black on white in pages. options { tracks, viewMode, paper, landscape, zoom }; done(r): { ok, cancelled, error, pages, printer, path } (without it, what goes wrong is shown in a message box). |
| `tabs1.printChords(options, done)` | The Print dialog, for the chords' diagrams and the words with the chords over them. |
| `tabs1.printToPdf(path, options, done)` | The pages into a PDF: options as print's, and { chords: true } for the chords and words, from and to (pages); done(r): { ok, error, path, bytes, pages, allPages }. |
| `tabs1.exportMidi(path, options, done)` | A MIDI file, a track for each of the song's: options { tracks, onlyPlaying (not the muted ones), speed, transpose }; done(r): { ok, error, path, bytes, tracks }. |
| `tabs1.renderAudio(path, options, progress, done)` | The song as a WAV (16-bit stereo), through the SoundFont: options { speed, transpose, mix, volume, sampleRate (44100) }; progress(fraction); done(r): { ok, error, path, bytes, duration (ms) }. |
| `tabs1.exporting` | True while any of those is being written. |
| `tabs1.cancelExports()` | Stop them: their r.error is "cancelled", and no file is left. |

## Tuner

New ones are named tuner1, tuner2 and so on. It has the appearance properties too.

| Property | In code | What it holds | Default |
|---|---|---|---|
| Device | `device` | text |  |
| Listening | `listening` | True or False | False |
| A4 | `a4` | whole number | `440` |
| Target | `target` | whole number | `-1` |
| ShowNeedle | `showNeedle` | True or False | True |
| Smoothing | `smoothing` | whole number | `4` |
| InTuneCents | `inTuneCents` | whole number | `5` |
| BorderStyle | `borderStyle` | None / Single / Sunken | `Sunken` |

| Event | When |
|---|---|
| pitchChanged | A new reading, about 20 a second while a note is clear: tuner1.note, octave, cents (-50 to 50), frequency, inTune. |
| inTuneChanged | It came into tune, or went out of it: tuner1.inTune. |
| failed | It can't listen, or stopped: tuner1.failure is "noDevice", "unplugged", "noSound" or "format"; tuner1.error says why. |

In code:

| | |
|---|---|
| `tuner1.start()` | Listen (as listening = true): false if it can't (error says why). |
| `tuner1.stop()` | Stop listening. |
| `tuner1.listening` | Whether it's listening. It stops as its form closes. |
| `tuner1.device` | The recording device, its id or name from App.system.sound().inputs ("": the default). |
| `tuner1.deviceName` | The one it's listening to. |
| `tuner1.note` | The nearest note, or the target: "A", "C#" ("": none heard). |
| `tuner1.octave` | Its octave: 2 for A2. |
| `tuner1.midi` | Its MIDI number (-1: none). |
| `tuner1.cents` | How far from it: -50 (flat) to 50 (sharp). |
| `tuner1.frequency` | What it hears, in Hz (0: no clear note). |
| `tuner1.inTune` | Whether it's within inTuneCents. |
| `tuner1.inTuneCents` | How near is in tune: 5. |
| `tuner1.confidence` | How clear the note is, 0 to 1. |
| `tuner1.level` | How loud, 0 to 1. |
| `tuner1.target` | The MIDI note to measure against (a string's: tabs1.trackList[0].tuning[0]), or -1 for the nearest. |
| `tuner1.a4` | What A4 is, 430 to 450 Hz. |
| `tuner1.smoothing` | How many readings are averaged, 0 to 10. |
| `tuner1.noteName(midi)` | A note's name: tuner1.noteName(40) is "E2". |
| `tuner1.frequencyOf(midi)` | Its Hz, at the a4 set. |
| `tuner1.error` | Why it can't listen ("" if it can). |
| `tuner1.failure` | "noDevice", "unplugged", "noSound" or "format", for code to tell apart. |

## Menu and tool bar Actions

A menu item or a tool button can do one of these when it's chosen, with no code (the Menu
Editor's **Action**), before its `itemClicked` event. Code can do the same with
`form.runAction("openForm", "Orders")`.

| Action | What it does |
|---|---|
| `openForm` | Open a form (the item's Form), or bring it to the front. |
| `closeForm` | Close this form. |
| `newRecord` | A new record. |
| `save` | Save the record. |
| `deleteRecord` | Delete the record (asks first). |
| `first, previous, next, last` | Move between the records. |
| `print` | The Print window for the form's first DataGrid (or TabPlayer) that's showing: grid1.print(). |
| `fillFromClipboard` | Claude fills the record from the clipboard's text (form.fillFromText). |
| `showHelp` | The app's help (F1). |
| `quit` | Quit the program. |

## App

| | |
|---|---|
| `App.shared` | The Shared Code's functions and properties (forms' code has them by name too). |
| `App.openForm(name, args)` | Open a form: App.openForm("Orders", { customer: 3 }). It gets args as form.args. |
| `App.showForm(name, args)` | Bring an open form to the front, or open it. |
| `App.form(name)` | An open form, or null. |
| `App.msgBox(text, title, icon, buttons, callback)` | A message box (icon: info, question, warning, error). |
| `App.quit()` | End the program. |
| `App.showHelp(page)` | The app's help in the Markdown Reader (F1 does it too): App.showHelp() the first page, App.showHelp("paying-a-bill") another. False if it has none. |
| `App.helpPages()` | The help's pages: [{ file, title }]. |
| `App.chooseFile(options, function (path) { })` | The Open box: App.chooseFile({ title: "Open", folder: "~/Music", filters: ["Music (*.mp3 *.flac)"] }, function (path) { }). "" if it was cancelled. |
| `App.chooseFiles(options, function (paths) { })` | The Open box, several files at once (Ctrl and Shift): a list, [] if it was cancelled. |
| `App.chooseFolder(options, function (path) { })` | Select Folder: App.chooseFolder({ folder: "~/Music" }, function (path) { }). |
| `App.chooseSaveFile(options, function (path) { })` | Save As (asks before replacing): options name, suffix ("m3u"), folder, filters. |
| `App.listFiles(folder, patterns, recursive)` | The files in a folder that match: App.listFiles("~/Music", "*.mp3 *.flac", true), in order. |
| `App.listFolders(folder)` | The folders in a folder, in order (not hidden ones): [{ name, path }]. |
| `App.fileInfo(path)` | { exists, isFile, isDir, path, name, baseName, suffix, folder, size, modified } |
| `App.readTags(path, function (tags) { })` | A sound's own tags, without playing it: { ok, title, artist, album, albumArtist, genre, trackNumber, trackTotal, discNumber, discTotal, year, label, comment, duration, coverArt, error } (an MP3's ID3v2 frames exactly as written) |
| `App.writeTags(mp3, tags, options, function (r) { })` | An MP3's tags, without waiting (and a Promise): tags { title, artist, albumArtist, album, year, genre, track, trackTotal, disc, discTotal (left out with one disc), label, comment, cover (a JPEG or PNG file) }; options version "2.3" (or "2.4"), encoding "UTF-16", id3v1 (false), replace (true: only these frames). Written to a copy renamed over the file. r { ok, error, path } |
| `App.downloadFile(url, path, options, function (r) { })` | A web address saved to a file, without waiting (and a Promise): options headers, timeout (ms), retries; to PATH.part, renamed when it's all there; redirects followed, a 429 waited out. r { ok, error, status, path, bytes, contentType } |
| `App.removeFile(path)` | Delete one file the app made: { ok, error }. Never a folder, and only in your home folder, the app's data folder or on a mounted USB stick (in a test, only in Test.folder). |
| `App.removeEmptyFolders(path)` | The folders under path with nothing left in them removed, deepest first (path stays): { ok, error, removed }. Where removeFile may delete. |
| `App.writeTextFile(path, text, { encoding, bom })` | A small text file (a playlist), written to PATH.part and renamed, its folders made: { ok, error, path, bytes }. encoding "utf-8" (or "utf-16", "latin1": ? for what it can't hold); bom (false). Where removeFile may delete. |
| `App.readTextFile(path, { encoding })` | A text file read: { ok, error, path, text }. A BOM says its encoding; else UTF-8, or Latin-1 if it isn't UTF-8. 16 MB at most. |
| `App.secret(name)` | A secret's value: the keyring's (Project > Secrets), "" if it isn't set. ${secret:name} in an API's sign-in. |
| `App.setSecret(name, value, function (ok, error) { })` | Keep a value in the keyring, for this program. |
| `App.forgetSecret(name)` | Take a secret out of the keyring. |
| `App.http` | Requests of any web address, without waiting: App.http.get(url, options).then(function (r) { }) |
| `App.clipboard` | The clipboard's text (and set it): App.clipboard = text |
| `App.calendar` | The desktop's Calendar: App.calendar.add({ key, title, start: "2027-01-01", reminder, repeat }) -> { ok, id, error } |
| `App.startAtLogin` | Whether the program starts as the person signs in (and set it): App.startAtLogin = true |
| `App.atLogin` | True when it was started as the person signed in: stay in the tray, say. |
| `App.updateUrl` | Where its newer versions are said (Make Installer's Updates from). |
| `App.checkForUpdate(function (r) { })` | Whether there's a newer version: { ok, newer, version, current, url, notes, error } |
| `App.ws` | WebSockets: var ws = App.ws.connect(url, { onOpen, onMessage: function (m) { m.data }, onClose }); ws.send({ ... }) |
| `App.ai` | Ask Claude from code, no chat needed: App.ai.ask(prompt, { schema: { name: "string" } }).then(function (r) { r.data }) |
| `App.notify(title, text, options, function (action) { })` | A notification in the corner: options actions (["Open"]), icon, urgent, seconds. The function gets the button's text, "" for the notification, null if closed. |
| `App.audio` | Sound files: App.audio.analyze("~/Music/side-a.wav", function (r) { r.gaps, r.noiseFloor, r.envelope }) |
| `App.image` | Pictures: App.image.fit(src, out, { size: 500, maxBytes: 200000 }, function (r) { }): a cover for a car stereo |
| `App.drives` | USB sticks and memory cards: App.drives.list(), watch(fn), mount(id), unmount(id), eject(id), format(id, { type, label }), copyFiles(jobs, options, progress) |
| `App.cd` | Music CDs: App.cd.drives(), watch(fn), read(id), rip(id, track, path, { careful }, progress), cancel(), eject(id) |
| `App.tabs` | Guitar Pro and MusicXML files: App.tabs.readInfo(path, fn), readInfoMany(paths, progressFn, doneFn), cancel(), isTabFile(path), formats, patterns |
| `App.system` | What the computer has, for a System Check: App.system.info({ libraries: ["mp3lame"], paths: ["~/Music"] }, function (info) { }) |
| `App.tray` | An icon in the taskbar's tray: App.tray.show({ icon, toolTip, menu: ["Open", "-", "Quit"] }, function (what) { }); App.tray.hide() |
| `App.onUrl(function (url) { })` | The program's own addresses (Project > Properties > Address: myapp://...) as they're opened, the one it started with too. |
| `App.url` | The address of its own it was started with ("" if none). |
| `App.hasHelp` | True if it has help pages (the Project window's Help). |
| `App.testing` | True in a test run (run_test): message and file boxes are answered by the test. |
| `App.name` | The program's name. |
| `App.title` | The program's title. |
| `App.version` | The program's version. |
| `App.formNames` | Every form's name. |

## App.http

| | |
|---|---|
| `App.http.get(url, options, function (r) { })` | GET, without waiting: App.http.get(url, { query: { page: 2 }, headers: { ... } }).then(function (r) { }) -> { ok, status, data, text, headers, error } |
| `App.http.post(url, body, options, function (r) { })` | POST: an object body goes as JSON, a string as text; options.form as a web form. |
| `App.http.put(url, body, options, function (r) { })` | PUT. |
| `App.http.patch(url, body, options, function (r) { })` | PATCH. |
| `App.http.delete(url, options, function (r) { })` | DELETE. |
| `App.http.head(url, options, function (r) { })` | HEAD. |
| `App.http.request({ method, url, headers, query, body, form, timeout, retries }, function (r) { })` | Any method. |
| `App.http.events(url, { headers, onOpen, onError }, function (e) { })` | Server-sent events, as they come: e { event, data, text, id }; .on("kind", fn), .close(). Connects again by itself. |

## App.ws

| | |
|---|---|
| `App.ws.connect(url, { headers, protocols, reconnect, onOpen, onMessage, onClose, onError })` | A WebSocket: onMessage(m) m { data, text, binary }; .send(text or an object, as JSON), .close(), .open. Connects again by itself after a drop. |

## App.calendar

| | |
|---|---|
| `App.calendar.add({ key, title, start, end, allDay, notes, reminder, repeat, color })` | An event on the desktop's Calendar: { ok, id, error }. The same key again changes that event. |
| `App.calendar.update(key, { title, start, color, reminder... })` | Change one of the program's events, by its key (or id): { ok, error } |
| `App.calendar.remove(key)` | Take one of the program's events off the Calendar. |
| `App.calendar.get(key)` | One of the program's events, {} if there's none. |
| `App.calendar.list(from, to, { all })` | The program's events on those days, one for each day they're on (all: everyone's). |
| `App.calendar.removeAll()` | Every event the program added: how many. |

## App.tray

| | |
|---|---|
| `App.tray.show(options, function (what) { })` | Show the tray icon: options icon, toolTip, menu (["Open", "-", "Quit"]), keepRunning (true). what: "click", "middle" or a menu item's text. |
| `App.tray.hide()` | Take the tray icon away. |
| `App.tray.visible` | Whether the tray icon is shown. |

## App.system

| | |
|---|---|
| `App.system.info({ libraries, paths }, function (info) { })` | What the computer has: info.qt, libraries (mp3lame, tag, avcodec: { found, version, file }), multimedia { backend, decodes, mp3Encoder }, sound { running, server, pulse, inputs, outputs, defaultInput, defaultOutput }, drives { available, removable }, paths (each { exists, writable, free, total, fsType }). |
| `App.system.sound()` | info.sound, now (PipeWire's list once it has answered; read it again before recording, the device may have been pulled out): { running, server, pulse, inputs, outputs, defaultInput, defaultOutput }. |
| `App.system.watch(function (sound) { })` | Called with info.sound whenever a recording or playback device is plugged in or pulled out, or the default changes: refill a device list. .stop() on what it returns. |
| `App.system.setInputVolume(id, volume, muted)` | A recording device's volume (0 to 1) and mute, by its id from info.sound.inputs. |
| `App.system.makeFolder(path)` | Make a folder and the ones it's in (~ for home): true if it's there afterwards. |

## App.audio

| | |
|---|---|
| `App.audio.analyze(path, { minGap, margin }, function (r) { })` | A recorded side's gaps, without waiting (and a Promise): r { ok, error, duration, peak, windowMs, envelope (dBFS each 50 ms), noiseFloor, threshold, leadIn, runOut, gaps: [{ time, start, end, length, depth, score }] }. minGap: ms (800); margin: dB over the floor (6). |
| `App.audio.info(path)` | A WAV's, MP3's or FLAC's { ok, format ("WAV", "MP3", "FLAC"), sampleRate, channels, bits, frames, duration (ms), bitrate (kbps, the average for VBR), mode (an MP3's "CBR", "VBR" or "ABR"), tags: { id3v2 ("2.3", "2.4" or ""), id3v1 }, error }. |
| `App.audio.levelReport(path, { start, end, mains }, function (r) { })` | A WAV measured, without waiting (and a Promise): r { ok, error, peak, truePeak, rms, clipped, dc, noiseFloor (each { left, right }), correlation, lufs, lra, hum: { freq, db, harmonics }, rumble, rumbleLevel, tone: { bass, mid, treble } }. start, end: ms; mains 50 or 60 (0: whichever is stronger). |
| `App.audio.encodeMp3(wav, mp3, options, function (fraction) { }, function (r) { })` | A stretch of a WAV processed into an MP3, queued (and a Promise): options start, end (ms), fadeIn, fadeOut (15 ms), gain, balance (dB), highpass (20: the rumble filter), notch (50 or 60: the hum filter), limit (true), mode "CBR" \| "VBR" \| "ABR", bitrate (320; VBR: the V level 0 to 9), quality (2). r { ok, error, path, bytes, duration, bitrate, mode, peak, clipped, limited } |
| `App.audio.render(wav, out, options, function (r) { })` | The same processing into a WAV (bits 16 or 24) or a FLAC (out ending .flac), queued (and a Promise): r { ok, error, path, bytes, duration, peak, clipped, limited } |
| `App.audio.cancel(path)` | Stop the encode or render writing this file: its answer says error "cancelled", and no file is left. True if there was one. |
| `App.audio.cancelAll()` | Stop every encode and render: how many. |
| `App.audio.pending()` | How many encodes and renders are waiting or going. |

## App.image

| | |
|---|---|
| `App.image.fit(src, out, { size, format, quality, maxBytes }, function (r) { })` | A picture made to fit, without waiting (and a Promise): inside size x size (500; never bigger), a JPEG (format "jpg", or "png") at quality (90), lowered until it's under maxBytes (200000). Reads JPEG, PNG, GIF, BMP. r { ok, error, path, width, height, bytes, quality } |

## App.drives

| | |
|---|---|
| `App.drives.list()` | The removable drives, at once: [{ id, name, device, label, uuid, fsType ("vfat", "exfat", "ntfs", "ext4"; "" unformatted), size, free (null unmounted), mounted, mountPath, readOnly, vendor, model, connection ("usb", "sd") }] |
| `App.drives.watch(function (drives) { })` | Called with the new list whenever one is plugged in, pulled out, mounted or unmounted. .stop() on what it returns. |
| `App.drives.mount(id, function (r) { })` | Mount it as the person, where the desktop does (/media/YOU/LABEL), and a Promise: r { ok, error, mountPath } |
| `App.drives.unmount(id, function (r) { })` | What was written synced, then unmounted (and a Promise): r { ok, error } ("busy: ..." while a file's open on it). |
| `App.drives.eject(id, function (r) { })` | Unmounted and switched off, safe to pull out; it leaves the list (and a Promise): r { ok, error } |
| `App.drives.format(id, { type, label }, function (r) { })` | Erase it and make one filesystem, unmounted first (and a Promise): type "vfat" (FAT32, the default), "exfat", "ntfs", "ext4"; a FAT label 11 capitals at most. r { ok, error }. Ask the person first. |
| `App.drives.copyFiles(jobs, { skipSame, keepTimes, checkRoom }, function (p) { })` | Copy [{ from, to }] to a mounted drive, in order, each to TO.part, synced and renamed (and a Promise). p { index, count, file, bytes, totalBytes }. r { ok, error, copied, skipped, bytes, cancelled, failed: [{ to, error }] }. On FAT, 4 GB files and names with " * : < > ? \ \| refused before anything's copied. |
| `App.drives.cancel()` | Stop the copy going on: the file being written is removed, the ones done stay. True if there was one. |

## App.cd

| | |
|---|---|
| `App.cd.drives()` | The CD drives, at once: [{ id ("sr0"), device, vendor, model, state ("empty", "open", "loading", "audio", "data", "mixed": music and data), problem ("", or why it can't be used) }] |
| `App.cd.watch(function (drives) { })` | Called with the new list when a drive or a CD comes or goes. .stop() on what it returns. |
| `App.cd.read(id, function (r) { })` | What's on the CD (and a Promise): r { ok, error, discId (MusicBrainz's), toc ("1 12 <lead-out> <offset>...", to look it up by), mcn (its barcode or ""), cdText ({ title, artist, tracks: [{ title, artist }] } or null), tracks: [{ number, audio, start, sectors, duration (ms) }] } |
| `App.cd.rip(id, track, path, { careful }, function (p) { }, function (r) { })` | One track into a 44.1 kHz 16-bit stereo WAV: path.part, renamed when it's whole (and a Promise). careful (true): read twice and compared, with retries; false: once. p { fraction, speed (times as fast as it plays), rereads }. r { ok, error, cancelled, path, bytes, duration, crc, badSectors, rereads } |
| `App.cd.cancel()` | Stop the rip going on; nothing of that track is left. True if there was one. |
| `App.cd.eject(id, function (r) { })` | Open the drive (and a Promise): r { ok, error } |

## App.tabs

| | |
|---|---|
| `App.tabs.formats` | What it reads, by the end of the name: ["gp3", "gp4", "gp5", "gpx", "gp", "musicxml", "xml", "mxl"] |
| `App.tabs.patterns` | The same as "*.gp *.gpx *.gp5 ...", for App.listFiles(folder, App.tabs.patterns, true) and App.chooseFiles |
| `App.tabs.isTabFile(path)` | True if the end of its name is one of App.tabs.formats. |
| `App.tabs.readInfo(path, function (r) { })` | What's in a tab file, read without waiting (and a Promise): r { ok, error, path, format ("GP3" "GP4" "GP5" "GPX" "GP7" "GP8" "MusicXML"), title, subtitle, artist, album, words, music, tabber, copyright, tempo, timeSignature ("4/4", the first bar's), bars, sections: [{ bar (from 1), letter, text }], tracks: [{ index, name, shortName, family ("Guitar" "Bass" "Drums" "Keys" "Vocals" "Strings" "Winds" "Other"), strings, tuning (MIDI notes, lowest string first), tuningName ("E A D G B E"), tuningLabel ("Standard", "Drop D"; "" for one without a name), capo, program, percussion }], instruments ("Guitar, Bass, Drums"), embeddedAudio, embeddedSyncPoints, size, modified }. Only ok, error, path, format, size and modified when ok is false. |
| `App.tabs.readInfoMany(paths, function (p) { }, function (r) { })` | readInfo of many files, in turn (and a Promise): p { index, count, path, info } as each is read, info being readInfo's r; r { ok, read, failed: [{ path, error }], cancelled } at the end. A file it can't read is in failed and the rest go on; ok is false only when it was cancelled. |
| `App.tabs.cancel()` | Stop readInfoMany after the current file. True if there was one going on. |

## App.ai

| | |
|---|---|
| `App.ai.ask(prompt, options, function (r) { })` | A question for Claude, without waiting: options system, model, maxTokens, temperature, schema (the answer's shape: { name: "string", price: "number", tags: ["string"] } or a JSON schema) -> { ok, text, data, error, stopReason, usage } |
| `App.ai.stream(prompt, options, function (piece, soFar) { })` | ask, its text coming as it's written; then the whole answer: .then(function (r) { }) |
| `App.ai.check(value, schema)` | Whether a value fits a schema: { ok, errors } |

## Db

| | |
|---|---|
| `Db.databaseFile` | The SQLite file in use ("" for a server's database). |
| `Db.defaultDatabaseFile` | The file the app opens when none has been chosen. |
| `Db.missingDatabaseFile` | The chosen file that wasn't there when the program started ("" if it was): say "Can't find the database" and choose again. |
| `Db.open(path, { create, copy, remember })` | Another SQLite file instead (Settings > Database file): { ok, error, path }. Its tables are made; create (true): a new file if there's none; copy (false): the one in use copied there first, never over a file; remember (true): opened again when the program next starts. |
| `Db.forgetDatabaseFile(now)` | Back to the default file the next time it starts (now: at once). |
| `Db.select(table, options)` | Records: Db.select("Contacts", { where: { Age: { op: ">=", value: 18 } }, orderBy: "Name", limit: 10 }) |
| `Db.get(table, id)` | One record by its id ({} if there's none). |
| `Db.count(table, where)` | How many records (that match `where`). |
| `Db.insert(table, record)` | Validate, then add: { ok, id, errors, messages } |
| `Db.update(table, id, record)` | Validate, then change those fields: { ok, errors, messages } |
| `Db.remove(table, id)` | Delete a record: { ok, error } |
| `Db.validate(table, record)` | Check a record against the table's rules without writing it: { ok, errors } |
| `Db.defaults(table)` | A new record of the fields' defaults. |
| `Db.lookupChoices(table)` | [{ id, label }] for a Lookup's list. |
| `Db.lookupLabel(table, id)` | What a Lookup shows for this id. |
| `Db.tableInfo(table)` | The table's description: { name, fields: [...] } |
| `Db.fieldInfo(table, field)` | A field's description. |
| `Db.tables` | The tables: [{ name, fields }] |
| `Db.lastError` | What went wrong last. |
| `Db.callApi(api, method, path, body)` | A request of one of the project's APIs, signed in: Db.callApi("shop", "GET", "/me") -> { ok, status, data, error } |
| `Db.callApiAsync(api, method, path, body, query, function (r) { })` | callApi without waiting: the answer comes to the function, and the Promise it gives back (.then). |
| `Db.offlineState(table)` | An API table that works offline: { offline (showing its copy), since, queued (changes waiting) } |
| `Db.queued()` | The changes made offline, waiting to be sent: [{ table, method, path, body, at }] |
| `Db.sendQueued()` | Send the changes made offline now (Db.queueSent.connect(function (r) { r.sent, r.waiting, r.refused })). |
| `Db.selectAsync(table, { where, search, orderBy, limit }, function (r) { })` | select without waiting: { ok, rows, more, error } to the function and the Promise it gives back. |
| `Db.graphql(api, query, variables)` | A GraphQL API's query or mutation: { ok, data, errors, error }. |
| `Db.hasMore(table)` | An API table's last select() had a limit, and there are more after. |
| `Db.signIn(api)` | Sign in to an API now (OAuth: the browser, for the user's own). |
| `Db.signOut(api)` | Forget an API's sign-in (the next request signs in again). |

## AppDates

| | |
|---|---|
| `AppDates.display(value, mode, dateFormat, timeFormat, zone)` | A kept date or time as it shows: AppDates.display("2030-01-01", "Date", "dd/MM/yyyy", "") |
| `AppDates.read(text, mode, dateFormat, timeFormat, zone)` | Typed text as it's kept ("" if it can't be read). |
| `AppDates.stored(value, mode)` | Anything that's a date ("today+7", a Date) as it's kept: mode "Date", "Time" or "Date and Time". |
| `AppDates.toZone(value, mode, zone)` | A kept date and time as the time in a zone ("Europe/London"). |
| `AppDates.fromZone(value, mode, zone)` | A zone's time as this computer's. |
| `AppDates.timeZones()` | Every zone's name. |

## Also in code

| | |
|---|---|
| `parseInt(text)` | A whole number from text. |
| `parseFloat(text)` | A number from text. |
| `String(value)` | As text. |
| `Number(value)` | As a number. |
| `isNaN(value)` | Whether it isn't a number. |
| `console.log(value, ...)` | Print to the Output window. |
| `console.warn(value, ...)` | Print a warning. |
| `Math.round(x)` | To the nearest whole number. |
| `Math.floor(x)` | Down to a whole number. |
| `Math.ceil(x)` | Up to a whole number. |
| `Math.abs(x)` | Without its sign. |
| `Math.min(a, b, ...)` | The smallest. |
| `Math.max(a, b, ...)` | The largest. |
| `Math.random()` | A number from 0 up to 1. |
| `Math.sqrt(x)` | Square root. |
| `Math.pow(x, y)` | x to the power y. |
| `Math.PI` | 3.14159... |
| `JSON.stringify(value)` | As JSON text. |
| `JSON.parse(text)` | JSON text into a value. |

Text (`"...".`) and lists (`[...].`) have the usual JavaScript functions:
`length`, `toUpperCase`, `toLowerCase`, `trim`, `indexOf`, `includes`, `startsWith`, `endsWith`, `substring`, `replace`, `split`, `padStart`; `length`, `push`, `pop`, `indexOf`, `includes`, `join`, `map`, `filter`, `forEach`, `find`, `sort`, `slice`.

## Test (in a test)

A test (see [Testing Your App](testing.md)) has `App`, `Db` and the forms, and `Test`:

| | |
|---|---|
| `Test.form(name)` | An open form (it has to be open: the start form is, after it loads). |
| `Test.open(name, args)` | Open a form, as App.openForm does, and give it back. |
| `Test.element(form, name)` | One of a form's elements, by its Name. |
| `Test.click(form, name, item)` | A click, as a person would: a Button, CheckBox, OptionButton, Label, Image or Visualizer; a Menu's or ToolBar's item by its Name (`item`); a DataGrid's row (from 0); a TabPlayer's bar (from 1); a Waveform at a time (`item`, ms). A StatusBar's panel (from 0). An element that isn't Visible or Enabled is an error. |
| `Test.doubleClick(form, name, row)` | A DataGrid's or ListBox's row, or a TreeView's node (as Test.pick), double-clicked; a TabPlayer's bar (from 1): it plays from there. |
| `Test.tabsAdvance(form, name, ms)` | A TabPlayer that's playing, `ms` later: a test makes no sound, and its time stands still between these. |
| `Test.tunerFeed(form, name, sound, ms)` | Sound for a Tuner that's listening: a steady tone's Hz (0: silence) for `ms` (500), or an array of samples (-1 to 1, 44,100 a second). |
| `Test.type(form, name, text, enter)` | Type into a TextBox (or a DateTimePicker): what's there replaced; Enter after it if `enter`. |
| `Test.pick(form, name, what)` | A ComboBox's or ListBox's item, or a TabControl's page (its index from 0, or its text); a Slider's or NumberBox's value; a TreeView's node (its text, or its path: ["Queen", "Jazz"]). |
| `Test.tick(form, name)` | A Timer's timer event, now. |
| `Test.answer(a)` | The next message box's answer: a button's text or index (else its first button). |
| `Test.choose(paths)` | The next file box's answer: a path, or a list of them (else it's cancelled). |
| `Test.messages()` | Every message box's text so far. |
| `Test.lastMessage()` | The last message box's text ("" if none). |
| `Test.notificationAction(a)` | The last notification's button clicked (its text; "" the notification itself; null: closed). |
| `Test.trayChoose(what)` | The tray icon clicked ("click") or one of its menu's items chosen. |
| `Test.mockApi(api, request, data, options)` | An API's answer from the test instead of its server: `Test.mockApi("shop", "GET /products/*", [...])`; options `{ status, headers, delay }`. An API with mocks answers the rest with 501. |
| `Test.mockHttp(request, data, options)` | The same for App.http and `App.downloadFile`, by the whole address or its path; `{ file: "/path/cover.png" }` as the data answers with that file's bytes (and its type). |
| `Test.systemInfo(changes)` | What `App.system.info` says in a test: a made-up healthy computer (a stereo USB interface, the libraries found), with these changes merged in: `Test.systemInfo({ libraries: { mp3lame: { found: false } } })`. |
| `Test.recordFrom(wav, speed)` | The Recorders record from this WAV (a prepared side) instead of a device, `speed` times as fast as it plays (after its end: silence). A test run's Recorder has no device without it. `win95apprun --record-from WAV` does the same for a run. |
| `Test.folder` | The test's own folder: real, made as it starts, deleted when it passes (kept when it fails, and said). Inside it `App.system.makeFolder` really makes folders; anywhere else a test only pretends. |
| `Test.makeSide(name, options)` | A made-up side of a record, a WAV in `Test.folder` (`name`: a file's name): its path, for `Test.recordFrom` or `App.audio.analyze`. Options (ms, dBFS): `length` 26000, `rate` 44100, `bits` 16 or 24, `tracks` [[2000, 8000], [10000, 16000], [17200, 22000]], `dips` [[13000, 13400]], `peak` -6, `noise` -60, `clicks` [100, 9000], `mono`, `clip` (track indexes), `gain` (dB, -40: too quiet), `seed` 95; and, for `App.audio.levelReport` and the filters, `hum` ({ freq: 50 or 60, db: -50 }, dBFS RMS), `rumble` (a 10 Hz tone, dBFS RMS: -30), `dc` (an offset: 0.02). The same options, the same bytes. |
| `Test.makeFile(name, bytes)` | A file of that many bytes in `Test.folder` (`name` may have folders: `"album/01.mp3"`), zeros and sparse, so a 5 GB one takes no room: its path, for `App.drives.copyFiles`. Again with another size changes it. |
| `Test.fakeDrive(options)` | A made-up USB stick that `App.drives.list()` shows, mounted at a folder in `Test.folder` (`Test.folder/media/CAR USB`): its id. mount, unmount, eject (it leaves the list), format (emptied, its label set) and copyFiles (real files, FAT's rules kept) work on it; `free` is its size less what's in its folder. Options: `label` "CAR USB", `uuid`, `fsType` "vfat", `size` (1 GB), `mounted` (true), `vendor`, `model`, `connection` "usb", `speed` (bytes a second it's written at, to try Cancel; as fast as it can). A test run lists no real drives. |
| `Test.unplug(id)` | A fake drive pulled out: it leaves the list, and `App.drives.watch`'s functions are called. |
| `Test.plug(id)` | A fake drive plugged back in (mounted): back in the list, the watchers called. |
| `Test.fakeCd(options)` | A made-up CD drive that `App.cd.drives()` shows, with a CD in it: `{ id, insert(cd), remove() }` (another CD put in, or the same with no `cd`; the CD taken out). Options: `tracks` (their lengths, ms; none: it's empty), `data` (a data track after them), `cdText`, `mcn`, `badSectors` ({ track: how many }), `unreadable` (tracks that fail), `speed` (times as fast as it plays, to try Cancel; as fast as it can), `vendor`, `model`. A track rips as a tone. A test run lists no real drives. |
| `Test.unplugInput(name)` | One of a test run's made-up recording devices ("Scarlett", "Built-in") pulled out: a Recorder recording from it stops (the WAV so far kept, **failed** with `failure` "unplugged"), `start()` on it is false ("noDevice"), and it leaves `App.system.info`'s and the Recorders' lists; `App.system.watch`'s functions are called. |
| `Test.plugInput(name)` | A made-up recording device plugged back in: back in the lists, the watchers called. |
| `Test.calls()` | What was asked of the mocks: [{ api, method, path, query, body }]. |
| `Test.check(ok, what)` | A check: passes if `ok` is true. |
| `Test.equal(got, want, what)` | A check that two values are the same (compared as JSON). |
| `Test.log(value, ...)` | A line in what the test says. |
| `Test.wait(ms, function () { })` | Wait (for a request, a Timer...), then go on in the function. |
| `Test.done()` | The test is over (it also ends by itself when nothing's left to wait for). |
| `App.testHelpShown()` | The help pages App.showHelp (F1) would have shown. |

[Contents](index.md) | Previous: [Plans and Specs](plans.md) | Next: [Testing Your App](testing.md)

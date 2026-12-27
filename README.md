
[CI]: https://github.com/texstudio-org/texstudio/workflows/CI/badge.svg
[Codacy Badge]: https://app.codacy.com/project/badge/Grade/892de515e8c54a7a99bd836743c4510c
[Codacy TeXstudio]: https://app.codacy.com/gh/texstudio-org/texstudio/dashboard?utm_source=gh&utm_medium=referral&utm_content=&utm_campaign=Badge_grade

[Website]: https://www.texstudio.org

[Download]: https://www.texstudio.org/#download
[Releases]: https://github.com/texstudio-org/texstudio/releases/
[News]: https://www.texstudio.org/#news
[Contribute]: https://github.com/texstudio-org/texstudio/wiki/Contribute
[User Manual]: https://texstudio-org.github.io/getting_started.html
[Dev Builds]: https://github.com/texstudio-org/texstudio/actions/workflows/cd.yml


# TeXstudio with Vim keys and an Overleaf-like workflow

This is [TeXstudio](https://www.texstudio.org) 4.9.9 with two additions: a
Vim editing mode, and a save-and-see-the-PDF workflow modelled on Overleaf.
Everything added lives in [`src/plugin`](src/plugin), so the rest of the tree
stays close to upstream and upstream releases can be merged in. It is built
and tested on macOS only. The original TeXstudio README follows below.

## Overleaf-like workflow

| What you do | What happens |
| --- | --- |
| Open the application | The document is built and the PDF opens beside the source |
| **File > Open...** (`Cmd+O`), then choose a folder instead of a file | Switches to that project: finds the main file of the folder (`main.tex`, or else the `.tex` file with `\documentclass`; asks when there are several), closes the files of the previous project, opens the main file, shows the folder in Files, builds and previews. Choosing a file opens it as before |
| Open a chapter without its main file | The main file (the one with `\documentclass` that includes it) is found and loaded, so the chapter builds |
| `Cmd+S`, or `:w` | Builds and shows the PDF, whether or not the text changed |
| A file changes on disk | Reloaded without asking, unless the editor holds unsaved changes |
| Build for the first time | That main file becomes the fixed main file: every later build compiles it, whichever file is in front. Saving a file outside its folder builds nothing |
| Right-click a TeX file in Files, **Set as Main File** | Switches the fixed main file and builds it. It is remembered with the session |
| Click the green **Recompile** button in the PDF toolbar | Builds and refreshes the preview |
| `Cmd+Return` in the source | Jumps to that place in the PDF |
| `Cmd+/` | Comments or uncomments the current line, or the selected lines |
| Double click in the PDF | Jumps to the clicked word in the source, puts its line in the middle of the editor and flashes the whole line yellow for a second. The word is looked up in the source itself, so text that SyncTeX places on the wrong line is found too: text inside `\textcolor{...}{...}` or another macro argument, and the title, abstract and keywords that `\maketitle` typesets |
| `Cmd`+click in the source | Jumps to that place in the PDF and puts it in the middle of the preview |
| `Esc` | No longer closes the PDF preview |
| `Command-P` | Go to File: a search box over the editor. Empty, it lists the files used most recently; typing finds files of the project (the folder of the Files panel) and recent files by name or path, several words narrowing the match. Up and Down choose, Return opens, Escape closes |
| `Control-Shift-Command-P` | Print Source Code, which had `Command-P` |
| **Contents** button in the PDF toolbar (after the zoom button) | Shows or hides the list of sections at the right of the PDF, with their numbers. A click on a section goes there in the PDF and to its `\section` line in the source |
| The **One Sentence per Line** button at the end of the Review toolbar (also in the Edit menu) | Breaks the lines of the file, or of the selection, after every sentence. The PDF stays the same; one undo takes it back. The preamble, comments, verbatim, mathematics and tables are left alone, and so are full stops that do not end a sentence (e.g., et al., Fig., initials) |
| The compile command leaves `<project>.pdf` instead of `main.pdf` | The preview and the jumps use that file. `<project>` is the line `% !TeX pdfname = ...` in the first 20 lines of the main file, or else the name of its folder, with every character that is not a letter or a digit turned into `_`, as in the name of an Overleaf download |

Every line of the source that has text carries a small dot in front of it, so
that the start of a line can be told from the rows a long line wraps into.

The buttons of the PDF toolbar are larger than in stock TeXstudio.
The PDF preview starts with the text selection tool rather than the magnifier,
and its wheel scrolls three times as far as in stock TeXstudio. `Cmd`+wheel zooms
in even steps of five points (90%, 95%, 100%, ...) instead of multiplying by
1.41, the scale menu has 90% and 95% entries, and the Fit to Window button of
the toolbar sets the scale to 90%.

## Files panel

| Key | Action |
| --- | --- |
| `Cmd+Shift+E` from the editor | Opens the side panel if needed and moves to the Files tree |
| `Cmd+Shift+E` in the Files tree | Hides the side panel and returns to the editor |
| `Up` / `Down` | Move between entries |
| `Right` / `Left` | Expand / collapse a folder |
| Typing letters | Jumps to the next visible entry whose name contains them; names starting with them win. Forgotten after one second |
| `Return` | Opens the file, or folds the folder |
| `Esc` | Returns to the editor, leaving the panel open |
| `Shift`+click, `Shift`+`Up`/`Down`, `Cmd`+click | Select several entries |
| `F2` | Rename the selected entry; an open file is reopened under its new name |
| `Cmd+Backspace` | Move the selected entries to the Trash, after asking |
| `Option+Cmd+C` | Copy the full paths of the selected entries, one per line |
| Right click | Open, Set as Main File, New File, New Folder, Rename, Move to Trash, Show in File Manager, Copy Path, Insert filename |

Renaming a file does not update the `\input` lines that mention it.

`Cmd+Shift+E` used to insert `\emph{}`; that shortcut is gone.

## Vim mode

Vim mode is on by default. The full list of supported commands is in
[`src/plugin/vim/README.md`](src/plugin/vim/README.md). On top of that list:

| Key | Action |
| --- | --- |
| Arrow keys | Move like `h` `j` `k` `l` in Normal and Visual mode, and after an operator |
| `Shift+Up` / `Shift+Down` | Five lines up / down |
| `Shift+Left` / `Shift+Right` | Three words back / forward |
| `gj` / `gk`, `g Down` / `g Up` | One line as displayed, through a wrapped paragraph |
| `zz`, `zt`, `zb` | Scroll so the cursor line is in the middle, at the top, or at the bottom |
| `gg` in Visual mode | Extends the selection to the start of the file |
| `Ctrl+C`, `Ctrl+[` | Cancel like `Esc`: leave Insert or Visual mode, drop a pending operator, close the `/` `?` `:` prompt |
| `Esc` or `Ctrl+C` in Normal mode | Also clears the search highlight, like `:noh` |
| `Ctrl+A` / `Ctrl+X` | Add to or subtract from the number under the cursor or the next one on the line; takes a count, handles negative numbers, keeps zero padding, repeats with `.` |
| `x` in Visual mode | Deletes the selection, like `d` |
| `y` `d` `x` `c` | Use the system clipboard, so the text can be pasted in other applications |
| `p` | Pastes the system clipboard, including text copied elsewhere |
| `Cmd+V` | Pastes in Normal mode, and replaces the selection in Visual mode |
| `Ctrl+V` | Visual block (it was `Cmd+V`) |

The Normal-mode block cursor is pale yellow, to tell it apart from the insert
caret and from selections.

Not supported: key remapping, a `.vimrc`, macros, and `g`-motions after an
operator (`dgj`).

## Building on macOS

One command installs the Homebrew packages that are missing, builds, and puts
the result in `/Applications/TeXstudio.app`:

```sh
src/plugin/install-macos.sh
```

Run it again after changing the code or merging upstream; only what changed is
rebuilt. It will not replace a TeXstudio it did not install itself unless
given `--force`.

The same steps by hand, without the install:

```sh
brew install cmake ninja qt hunspell poppler-qt6 pkgconf
export PKG_CONFIG_PATH="$(brew --prefix poppler-qt6)/lib/pkgconfig"
cmake -S . -B build -G Ninja \
  -DCMAKE_PREFIX_PATH="$(brew --prefix qt);$(brew --prefix hunspell)" \
  -DCMAKE_DISABLE_FIND_PACKAGE_QuaZip-Qt6=ON -DCMAKE_DISABLE_FIND_PACKAGE_QuaZip=ON \
  -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build
open build/texstudio.app
```

The Vim tests need a Debug build with `-DTEXSTUDIO_ENABLE_TESTS=ON`; run them
with `python3 src/plugin/vim/run-tests.py <path to the texstudio executable>`.

## How the code is laid out

| Path | Contents |
| --- | --- |
| `src/plugin/plugin.*` | Entry point; the only code that reaches into the main window |
| `src/plugin/autoreload.*` | Reload files changed on disk without asking |
| `src/plugin/buildonsave.*` | Build on save and at start-up |
| `src/plugin/rootfinder.*` | Finding the main file of a chapter |
| `src/plugin/pdfviewer.*` | Recompile button, double click to source, default tool, wheel speed, zoom, list of sections |
| `src/plugin/pdfname.*` | Finds the PDF named after the project |
| `src/plugin/openfolder.*` | File > Open takes a folder |
| `src/plugin/pdfjump.*` | Finds the clicked word of the PDF, and the heading of a section, in the source |
| `src/plugin/quickopen.*` | Go to File (`Command-P`) |
| `src/plugin/linemarker.*` | The dot in front of every source line |
| `src/plugin/sentences.*` | One Sentence per Line |
| `src/plugin/filespanel.*` | The Files panel keys and its file menu |
| `src/plugin/shortcuts.*` | `Cmd+Return`, `Cmd+/` |
| `src/plugin/vim/` | Vim key handling and registers |

Upstream files are changed in five ways only: a few lines that create the
plugin, the hooks Vim mode needs inside the editor classes, one line in
`PDFDocument.cpp` that centres the place a jump from the source lands on,
a hook in `BuildManager::findCompiledFile` that lets the plugin name the PDF,
and a `friend` line in `qdocument_p.h` that lets it widen the left padding.

The Vim mode began as [feiyang-cai/texstudio-vim](https://github.com/feiyang-cai/texstudio-vim).

---

# TeXstudio
![CI] [![Codacy Badge]][Codacy TeXstudio]

**TeXstudio** is a fully featured **LaTeX** editor.

Our goal is to make ***writing LaTeX documents as easy and comfortable*** as possible.

---
#### 〔 [Download] / [Releases] / [Dev Builds] 〕〔 [News] 〕〔 [User Manual] 〕〔 [Contribute] 〕
---


### Features
- Advanced **Syntax Highlighting**
- Live **Reference Checking**
- An integrated **PDF viewer**
- Live **Inline Preview**
- **Latex Commands completion and syntax checking**
- Live **Grammar checking**
- Local and global **structure view**
- **Citations checking and completion**
- **Spellchecking**

<br>

#### Find out more at our [Website].

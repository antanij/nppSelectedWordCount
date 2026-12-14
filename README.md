# Selected Word Count: a Notepad++ plugin

Built in 2 prompts with Claude Opus 5.5, this plugin counts the words in your selection and shows the count in the Notepad++ status bar. It handles normal, column (Alt+drag), and multi-selections (Ctrl+click). With nothing selected, it counts the whole document.

## Install

1. Check whether your Notepad++ is 64-bit or 32-bit: **? > About Notepad++** says so. Most installs are 64-bit.
2. Download the matching zip from the [latest release](https://github.com/antanij/nppSelectedWordCount/releases/latest): `SelectedWordCount_v1.0.1_x64.zip` or `SelectedWordCount_v1.0.1_x86.zip`.
3. Close Notepad++.
4. In Notepad++'s `plugins` folder, create a folder named `SelectedWordCount` and extract the zip into it. The folder name must match the DLL name. The result should look like this:

   ```
   C:\Program Files\Notepad++\plugins\SelectedWordCount\SelectedWordCount.dll
   ```
   Windows will ask for administrator permission to write to `Program Files`.
5. Start Notepad++. A **Plugins > Selected Word Count** menu now appears.

## Use

| Command | How | What it does |
|---|---|---|
| Count Words in Selection | **Ctrl+Alt+Shift+W** | Shows `Selected: 123 words` in the status bar (or `Document: …` if nothing is selected) |
| Word Count Details... | menu | Opens a popup with the words, characters, characters without spaces, and lines for both the selection and the whole document |
| Live Count in Status Bar | menu (toggle) | Updates the count automatically as you select text. Notepad++ remembers this setting between sessions |

You can change or add shortcuts in **Settings > Shortcut Mapper > Plugin commands**. To get a one-click toolbar button, install the free *Customize Toolbar* plugin and add any of these commands to it.

The count goes in the left-hand status-bar section, after the file-type name, for example `Python file  |  Selected: 42 words`. Notepad++ already shows selected characters and lines in the middle section, so the word count goes on the left.

## What counts as a word

- A word is a run of characters between whitespace that has at least one letter or digit, so `well-known`, `don't`, and `e.g.` each count as one word.
- Tokens made only of punctuation or symbols, such as `-`, `--`, `...`, `//`, and `=`, are not counted.
- Each Chinese or Japanese character counts as one word, the same way Microsoft Word counts them.

## Building from source

The source is a single self-contained file, `src/SelectedWordCount.cpp`, with no dependencies beyond the Windows API.

- **MinGW-w64:**
  `x86_64-w64-mingw32-g++ -O2 -std=c++17 -shared -static -municode src/SelectedWordCount.cpp -o SelectedWordCount.dll -luser32`
  (for 32-bit, use `i686-w64-mingw32-g++` and add `-Wl,--kill-at`)
- **Visual Studio:** create an empty DLL project, add the .cpp file, set the character set to Unicode, and build it for x64 or Win32.

Build output is ignored by Git. Compiled DLLs are published on the [Releases](https://github.com/antanij/nppSelectedWordCount/releases) page.

## Changelog

- **1.0.1**: Fixed a bug where counting (with the shortcut or Live Count) changed the selection to run from the start of the document to the cursor.
- **1.0**: First version.

## License

Selected Word Count is free software, released under the [GNU General Public License v3.0](LICENSE). You can use, change, and share it, as long as any version you distribute is also released under GPL v3 with its source code.

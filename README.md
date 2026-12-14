# Selected Word Count: a Notepad++ plugin

Built in 2 prompts with Claude Opus 5.5, this plugin counts the words in your selection and shows the count in the Notepad++ status bar. It handles normal, column (Alt+drag), and multi-selections (Ctrl+click). With nothing selected, it counts the whole document.

## Install

1. Check whether your Notepad++ is 64-bit or 32-bit: **? > About Notepad++** says so. Most installs are 64-bit.
2. Close Notepad++.
3. Copy the matching folder, `x64/SelectedWordCount` or `x86/SelectedWordCount`, into Notepad++'s `plugins` folder. The folder must keep the name `SelectedWordCount`. The result should look like this:

   ```
   C:\Program Files\Notepad++\plugins\SelectedWordCount\SelectedWordCount.dll
   ```
4. Start Notepad++. A **Plugins > Selected Word Count** menu now appears.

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

The source is a single self-contained file, `src/SelectedWordCount.cpp`.

- **MinGW-w64:**
  `x86_64-w64-mingw32-g++ -O2 -std=c++17 -shared -static -municode src/SelectedWordCount.cpp -o SelectedWordCount.dll -luser32`
  (for 32-bit, use `i686-w64-mingw32-g++` and add `-Wl,--kill-at`)
- **Visual Studio:** create an empty DLL project, add the .cpp file, set the character set to Unicode, and build it for x64 or Win32.

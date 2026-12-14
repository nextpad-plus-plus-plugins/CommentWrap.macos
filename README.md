# Comment Wrap – Nextpad++ plugin (macOS)

Wraps comments as you type and continues comments onto new lines. Works with
C-style (`//`, `///`, `/* … */`), Python-style (`#`, `##`, `"""` docstrings),
Lua-style (`--`) and similar comments.

This is the macOS port of the Comment Wrap Notepad++ plugin by Derek
([kered13-notepad-plugins](https://sourceforge.net/projects/kered13-notepad-plugins/)).
The wrapping logic in `src/core` is the upstream code, moved onto plain
integer types; only the plugin shell is rewritten for the Nextpad++ macOS
plugin interface.

Before (Plugins → Comment Wrap → Wrap Current or Selected Lines):
```c
    // Comment Wrap reflows long comments so that they stay inside the wrap column, keeping the indent and the comment marker on every line it creates.
```
After:
```c
    // Comment Wrap reflows long comments so that they stay inside the wrap
    // column, keeping the indent and the comment marker on every line it
    // creates.
```

## Menu commands
| Command | What it does |
|---|---|
| Wrap Current or Selected Lines | Wraps the long comment lines in the selection (or the caret line) at the wrap column. Text that overflows joins the next line when that line continues the same comment. |
| Automatically Wrap Comments | Toggle. Wraps the comment line as you type past the wrap column. |
| Insert New Comment Line | Breaks the line and continues the comment on the new line. Outside a comment it's a plain Enter. |
| Automatically Insert New Comment Lines | Toggle. Pressing Enter inside a comment continues it (`// `, ` * `, `# `, `-- `). |
| Wrap at Column: N | Explains how to set the wrap column, then opens the settings file. |

* Both toggles are off until you turn them on.
* Every wrap is one Undo step (Cmd+Z).
* Line comments (`//`, `#`, `--`) are continued when you press Enter in the
  middle of a comment block. At the end of a block, Enter ends the comment.
  An unclosed `/*` comment is always continued.
* Nextpad++ ignores shortcuts proposed by plugins, so assign your own under
  **Edit → Shortcut Mapper… → Plugin commands**.

### Languages
C, C++, C#, Objective-C, Java, JavaScript, TypeScript, Go, Swift,
ActionScript, resource files, Rust, D, Python, Ruby, Lua, Perl, CSS, and
HTML/XML (including ASP and JSP). Other languages are left alone.

### Settings
`~/Library/Application Support/Nextpad++/plugins/Config/Comment Wrap.ini`,
the same file and keys as on Windows:

```ini
[Settings]
ContinueComments=0
EnableAutoWrap=0
WrapAtColumn=0
```

`WrapAtColumn=0` wraps at the vertical edge column (**Preferences → Margins →
Vertical Edge**). If no vertical edge column is set, it wraps at column 80.
Restart Nextpad++ after editing the file.

### If you also use NppDoxy (DoxyIt)
NppDoxy's *Active commenting* also continues `/** … */` comment blocks when
you press Enter. With both turned on, both plugins react to the same Enter
in such a block and may add the ` * ` prefix twice, so keep one of the two
on.

## Differences from the Windows plugin
* **Objective-C** files are supported. Objective-C now has its own lexer,
  which the Windows plugin doesn't know.
* **No wrapping at column 0.** With no wrap column and no vertical edge set,
  the Windows plugin would put every word of a comment on its own line;
  this port wraps at column 80 instead.
* **Comments of a different kind are never merged.** Upstream inserts the
  overflow into the next comment line of any kind, which can corrupt it. For
  example, a `#` comment followed by a `"""` docstring got text inserted
  inside the quotes. Now a new line is started instead.
* Two upstream memory errors are fixed: reading past the end of a bare ` *`
  line, and a dangling string when continuing a comment.
* Settings are saved as soon as you toggle them, not only at quit.

### Wrapping as you type
The plugin waits for the editor to restyle the text before wrapping, so it
knows the new characters are part of a comment. It asks for those
style-change events with `NPPM_ADDSCNMODIFIEDFLAGS`, the API Notepad++
introduced in 8.7.7. Nextpad++ versions that don't handle that message yet
(1.1.4 and earlier) get a fallback: the plugin restyles the caret's lines
itself on the next UI update and wraps then. Either way it behaves the same.

## Install

**By hand.** Unzip the release archive, move the `CommentWrap` folder into
`~/Library/Application Support/Nextpad++/plugins/`, and restart Nextpad++.

## Build from source

Needs the Xcode command line tools and CMake 3.20 or later. The build uses no
network.

```sh
cmake -S . -B build
cmake --build build
```

That produces `build/CommentWrap.dylib`: universal (Apple Silicon and Intel),
macOS 11 or later, with the version recorded in the file.

```sh
ctest --test-dir build    # core tests (upstream's suite plus the port's), no host needed
cmake --install build     # copy into the Nextpad++ plugins folder; quit Nextpad++ first
```

## License

The upstream project does not state a license; permission to port and
distribute it has been requested from the author. The files in `vendor/`
carry their own licenses (see `vendor/README.md`).

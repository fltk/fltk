# Typed Drag and Drop for FLTK — Implementation Plan

Goal: drag and drop of text, images, and one or more files in both
directions on macOS, Windows, X11, and Wayland, with one consistent API.
Primary use cases: dragging an image out of an FLTK app onto the desktop
or into other apps, and creating one or more files on the desktop by
dragging from an FLTK app.

## 1. Current state

`Fl::dnd()` takes no arguments and drags the contents of selection buffer 0
as text. The `type` argument of `Fl::copy()` is ignored by all DnD code. The
internal `Fl_Screen_Driver::dnd(int use_selection)` only selects the drag
icon (text rendering vs. a generic image).

| | Drag source | Drop target |
|---|---|---|
| macOS (`src/Fl_cocoa.mm`) | One `NSDraggingItem`, `NSPasteboardTypeString` only. Asynchronous: `beginDraggingSession` returns at once. | Files (plain paths, `\n`-separated) or text. Always answers COPY. |
| Windows (`src/fl_dnd_win32.cxx`) | `FLDataObject` serves only `CF_UNICODETEXT`; `EnumFormatEtc` returns `E_NOTIMPL`. Unused `FLEnum` stub and commented `DROPFILES` code. Synchronous (`DoDragDrop`). | Unicode text, then `CF_TEXT`, then `CF_HDROP` (paths). Always answers `MOVE\|COPY`. |
| X11 (`src/fl_dnd_x.cxx`, `src/Fl_x.cxx`) | Synchronous local loop. Announces `text/uri-list` only if the text starts with a URI scheme *and* contains `\r\n`. | Picks the best *text* target; `text/uri-list` is last. File drops arrive raw (`file://`, `%XX`, trailing newline). |
| Wayland (`src/drivers/Wayland/fl_wayland_clipboard_dnd.cxx`) | Asynchronous; text MIME types only. | Text or `text/uri-list`, decoded and stripped of `file://`. |

Cross-platform gaps:

- A drop target cannot see which data types are offered during
  `FL_DND_ENTER` / `FL_DND_DRAG`.
- No copy / move / link negotiation.
- Image drops are ignored, although every backend already decodes images
  for clipboard *paste*.
- `Fl::e_clipboard_type` is not set on macOS and Windows drops (stale value).
- The end of a drag is reported inconsistently (return value on Windows/X11,
  callback on macOS/Wayland).

### Bugs found (by reading, untested)

1. **X11 drag source:** `XdndEnter` can announce `text/uri-list`, but the
   `SelectionRequest` handler neither lists it in `TARGETS` nor serves it.
   For any unmatched target it replies with the property set but unwritten,
   instead of `None`. File drags from FLTK to X11 file managers likely fail.
2. **X11 drag source:** the `text/uri-list` heuristic requires `\r\n`, so a
   single URI without a line ending is sent as plain text.
3. **Windows drag source:** `EnumFormatEtc` returning `E_NOTIMPL` prevents
   many targets (Explorer in particular) from accepting anything beyond the
   simplest drops.

## 2. What each platform offers

Two ways to create a file by dropping:

- **Real file:** the file exists before the drag; its path/URL is offered.
  Works everywhere.
- **Promise:** the target requests the data at drop time and chooses the
  destination; the source suggests a file name.

| | Real file(s) | Promise | Raw image for other apps |
|---|---|---|---|
| macOS | `public.file-url`, one `NSDraggingItem` per file | `NSFilePromiseProvider` (10.12+), one per file; subclass to add PNG/TIFF | `NSPasteboardTypePNG` / `TIFF` |
| Windows | `CF_HDROP` (any number of paths) | `CFSTR_FILEDESCRIPTORW` (`cItems` = n) + `CFSTR_FILECONTENTS` (one per `lindex`) | `CF_DIB` / `CF_DIBV5`, registered `"PNG"` |
| X11 | `text/uri-list` (one URI per line) | XDS (`XdndDirectSave0`), single file only, some file managers | `image/png`, `image/bmp` |
| Wayland | `text/uri-list` | none | `image/png`, `image/bmp` |

Strategy: promises where available; elsewhere FLTK calls the same writer
callback before the drag to create the file(s) in a temporary directory and
offers them as real files. The application code is identical in both cases.

`fl_write_png()` lives in `fltk_images`, so the core library cannot encode
PNG. The application supplies encoded bytes or a file writer callback. For
in-memory images FLTK offers the formats its clipboard code already
produces (TIFF on macOS, DIB on Windows, BMP via `create_bmp` on Unix).

## 3. Multiple files

Multiple files must work in both directions.

**Drag source:** `Fl_Drag_Data::file()` and `file_promise()` can be called
any number of times, and may be mixed. Per platform:

- macOS: one `NSDraggingItem` per file or promise; Finder shows a stacked
  drag image. Text and image representations are attached to the first item.
- Windows: `CF_HDROP` lists all real files. Promises use one
  `FILEGROUPDESCRIPTORW` with `cItems` entries; `GetData(CFSTR_FILECONTENTS,
  lindex = i)` calls writer *i*. When real files and promises are mixed, all
  are offered as promises (real files are copied by the writer).
- X11 / Wayland: one `text/uri-list` with one percent-encoded `file://` URI
  per line, `\r\n`-terminated (RFC 2483). Promises are written to the temp
  directory first. XDS (single file) is used only when exactly one promise
  is dragged.

**Drop target:** `Fl::event_text()` contains all dropped paths, one per
line, decoded UTF-8, without `file://`, without a trailing newline — on
every platform. A helper splits the list:

```cpp
int Fl::dnd_file_count();             // valid during FL_PASTE of clipboard_files
const char *Fl::dnd_file(int i);
```

Promised files received from other apps (macOS `NSFilePromiseReceiver`,
Windows virtual files) are materialized into a temp directory and reported
as normal paths (phase 3).

## 4. Proposed API

```cpp
class FL_EXPORT Fl_Drag_Data {      // name TBD
public:
  typedef int  (*File_Writer)(const char *path, void *user_data);   // 0 = success, like fl_write_png()
  typedef void (*Done_Callback)(int action, void *user_data);       // FL_DND_NONE / COPY / MOVE / LINK

  void text(const char *utf8, int len = -1);
  void data(const char *mime_type, const void *bytes, size_t len);  // copied; e.g. "image/png"
  void image(const Fl_RGB_Image *img);        // offered in platform-native bitmap formats
  void file(const char *path);                // existing local file; call repeatedly for many files
  void file_promise(const char *name, const char *mime_type,
                    File_Writer w, void *user_data);                // repeatable
  void actions(int mask);                     // default FL_DND_COPY
  void drag_image(const Fl_RGB_Image *icon, int hot_x, int hot_y);
  void callback(Done_Callback cb, void *user_data);
};

namespace Fl {
  int dnd(Fl_Drag_Data *d);                     // takes ownership; returns 1 if the drag started
  extern char const * const clipboard_files;    // next to clipboard_plain_text / clipboard_image
  // Drop side, valid during FL_DND_ENTER / FL_DND_DRAG / FL_DND_RELEASE:
  int  dnd_contains(const char *type);          // FLTK type or raw MIME type
  void dnd_accept(const char *type, int action = FL_DND_COPY);
  int  event_dnd_action();                      // action proposed by source + modifiers
  int  dnd_file_count();
  const char *dnd_file(int i);
}
```

Example — drag an image as a picture *and* as `Picture.png`:

```cpp
auto *d = new Fl_Drag_Data;
d->image(img);
d->file_promise("Picture.png", "image/png",
                [](const char *p, void *v) { return fl_write_png(p, (Fl_RGB_Image*)v); }, img);
d->drag_image(thumbnail, 16, 16);
Fl::dnd(d);
```

Example — drag several existing files:

```cpp
auto *d = new Fl_Drag_Data;
for (auto &p : selected_paths) d->file(p.c_str());
d->actions(FL_DND_COPY | FL_DND_MOVE);
d->callback([](int action, void *) { if (action == FL_DND_MOVE) remove_moved_files(); }, nullptr);
Fl::dnd(d);
```

`Fl::dnd()` without arguments remains, as a wrapper that builds an
`Fl_Drag_Data` with the text from selection buffer 0.

**Drop side compatibility:** file drops set
`Fl::event_clipboard_type() == Fl::clipboard_files` and still fill
`Fl::event_text()`, so `Fl_Input_`, `Fl_Text_Editor`, and existing apps
continue to work (they only read `event_text()`). Image and raw-MIME
payloads are delivered only when the widget requested them via
`Fl::dnd_accept()`, so widgets that return 1 on `FL_DND_RELEASE` never get
a payload they don't understand.

## 5. Phases

### Phase 0 — fixes and refactoring (no new public API)

- X11 `SelectionRequest`: serve `text/uri-list` for the Xdnd selection;
  answer `None` for unsupported targets.
- Move the Wayland URI-list decoder into a shared Unix helper (only
  `file:` URIs are decoded and stripped; other URIs are kept verbatim;
  `#` comment lines are dropped). Use it for X11 drops; prefer
  `text/uri-list` when offered, as Wayland does.
- Set `Fl::e_clipboard_type` on every platform's drop.
- Windows: implement `EnumFormatEtc` with `SHCreateStdEnumFmtEtc`.
- Split the clipboard image decoders into functions that take a data blob,
  for reuse by drops.
- Documentation note: X11 file drops are now delivered decoded; apps that
  call `fl_decode_uri()` themselves may double-decode paths containing `%`.

### Phase 1 — typed drop target

- `Fl::clipboard_files`, `dnd_contains()`, `dnd_accept()`,
  `event_dnd_action()`, `dnd_file_count()` / `dnd_file()`.
- Image drops on all platforms.
- Answer one honest drop effect instead of always COPY or MOVE|COPY.
- Native types are known at enter time everywhere (pasteboard types,
  `QueryGetData`, `XdndTypeList`, Wayland offer events).

### Phase 2 — typed drag source

- `Fl_Drag_Data` with text, raw data, image, one or more real files,
  actions, drag icon, done callback.
- MIME mapping: UTType on macOS; `RegisterClipboardFormat` plus a table for
  `CF_DIB` / `"PNG"` / `CF_HDROP` on Windows; atoms / MIME strings on
  X11 and Wayland.
- Drag icon: `setDraggingFrame:contents:` (macOS),
  `IDragSourceHelper::InitializeFromBitmap` (Windows), the existing
  `dnd_icon` surface (Wayland). X11 has no native drag image; a
  borderless window following the pointer is optional.
- Fix the X11 source using `Fl::first_window()` instead of the dragging
  widget's window.

### Phase 3 — file promises

- macOS: `NSFilePromiseProvider` subclass per promise; fallback to temp
  files before 10.12.
- Windows: `FILEGROUPDESCRIPTORW` / `FILECONTENTS` from an `HGLOBAL`, filled
  by the writer callback in `GetData`.
- X11 / Wayland: write all promises to `$TMPDIR/fltk-dnd-<pid>/<n>/` before
  the drag and offer `text/uri-list`. Clean up at the next drag and at exit
  (file managers may copy after the drop finishes). XDS for single promises
  later.
- Receiving promises from other apps (macOS `NSFilePromiseReceiver`,
  Windows virtual files) into a temp directory.

### Phase 4 — documentation and tests

- Rewrite `\ref events_dnd`.
- New `test/` program: drag out text, an image, one file, several files,
  and promises; list incoming types, actions, and files.
- Optional: share the MIME layer with `Fl::copy()` / `Fl::paste()`.

Order: Phase 0 → Phase 2 (files and images) → Phase 3, macOS first, then
Windows, X11, Wayland; Phase 1 afterwards.

## 6. Implementation status (2026-10-18)

| Item | macOS | Windows | X11 | Wayland |
|---|---|---|---|---|
| Phase 0 fixes | done, tested | done, tested | done, built, tested | done, tested |
| `Fl_Drag_Data`, `Fl::dnd(Fl_Drag_Data*)` | done, tested | done, tested | drag out fails under Xwayland (fix pending) | done, tested |
| Multiple real files out | `public.file-url` items | `CF_HDROP` | `text/uri-list` | `text/uri-list` |
| Promised files out | `NSFilePromiseProvider` | virtual files (`FileContents` as `IStream`) | temp files | temp files |
| Image out | PNG + TIFF | `CF_DIB` (24-bit) | `image/bmp` | `image/bmp` |
| Raw MIME data out | UTType from MIME | registered format (+ `"PNG"`) | atom = MIME | MIME |
| Drag image | done | done, **not compiled** (`IDragSourceHelper`) | not planned yet | done, **not compiled** |
| Actions / done callback | done | done | done (Shift = move, Ctrl+Shift = link) | COPY / MOVE |
| Phase 1 (typed drop target) | done, built | done, **not compiled** | done, built, tested | done, **not compiled** |

Notes:

- Phase 0: the split of the clipboard image decoders moved to phase 1, where
  it is used.
- X11 was tested headlessly against XQuartz: `TARGETS`, `text/uri-list`,
  raw MIME data, BMP, unknown targets (`None`), and `XdndTypeList`, plus
  decoding of a received `text/uri-list`.
- macOS needs an interactive test with Finder (`test/dnd`), in particular
  the timing of the done callback for promises, which runs when the last
  `NSFilePromiseProvider` is released.
- X11: `XdndPosition` is now sent only when something changed and after the
  previous `XdndStatus` (XDND rule). Sending it continuously froze the whole
  Wayland session when mutter connected the drag to Wayland clients.
- Raw MIME delivery (`Fl::dnd_request("image/png")`): done on all platforms;
  tested headlessly on X11, not compiled on Windows and Wayland.
- Receiving promised files: macOS (`NSFilePromiseReceiver`, asynchronous) and
  Windows (virtual files, e.g. images from web browsers); not on X11/Wayland.
- X11 drag images would need a pointer-transparent override-redirect window
  following the mouse; not implemented.
- Without a typed drag source on a platform, `Fl_Screen_Driver::dnd_data()`
  falls back to dragging the text or the file paths as text.

## 7. Decisions

0. Image files are not decoded automatically: a drop delivers an image only
   if the source offers image data. Otherwise the widget receives the file
   list and can load the file itself (decided 2026-10-18).

1. Payload object instead of `Fl::copy(type)` overloads — accepted.
2. `Fl::dnd()` returns "started"; the outcome is reported only through the
   done callback.
3. X11 file drops are normalized (small behavior change).
4. X11 / Wayland promises are written before the drag; an opt-out for very
   large files may be added later.

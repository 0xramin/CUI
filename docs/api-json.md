# The API as JSON

`tools/export_api.py` writes CUI's public API as one JSON file: every call, its C functions and parameters, every options and data struct with its fields, every enum with its values, the theme colors and the icons. It is for tools that work with CUI without parsing its headers: visual designers, language bindings, linters, editor schemas.

```sh
python3 tools/export_api.py                    # writes cui-api.json
python3 tools/export_api.py -o api.json        # or another file, or - for stdout
```

It needs Python 3.8 or later and nothing else, compiles nothing, and only reads the headers, with the same parser the docs site uses for its options tables and function reference (`web/tools/gen_catalog.py`). The output is the same on every run: keys sorted, lists in header order, UTF-8, two-space indent, one newline at the end.

Every release after 1.5.0 has the file attached as `cui-api.json`, next to the single-file distribution.

## Versions

- `schema_version` is an integer, 1 for now. It goes up with any change that could break a reader: a key removed or renamed, a value whose type or meaning changes.
- New keys do not change it, so a reader should ignore keys it does not know.
- `cui_version` is the version of CUI the file describes, from `CMakeLists.txt`. Describing a newer CUI changes the content, not the format.

## What it covers

`include/cui/cui.h`, `include/cui/cui_app.h` and `include/cui/cui_render.h`, which are the headers the site's function reference covers, and the icons in `include/cui/cui_icons.h`. `cui_ios_main.h`, the entry point for iOS apps, is not in it.

## The top level

| Key | What it holds |
|---|---|
| `schema_version` | The format's version (see above). |
| `cui_version` | The CUI version, such as `"1.5.0"`. |
| `headers` | The header files it was read from. |
| `calls` | What you write in C, by name: `cui_button`, `cui_dialog`, `cui_heading`. |
| `functions` | The C functions the headers declare, by name: `cui_button_ex`, `cui_dialog_begin`. For bindings. |
| `opts_structs` | Options structs, the ones named arguments fill (`.variant = CUI_BUTTON_PRIMARY`), by name. |
| `data_structs` | Every other struct with fields: data you pass in (`cui_series`, `cui_tree_node`), results you read (`cui_tree_table_events`), and `cui_app_desc`. |
| `enums` | Enums with a type name, by name. |
| `unnamed_enums` | Enums without one, such as the input result flags `CUI_CHANGED` and `CUI_SUBMITTED`, in header order. |
| `colors` | The `CUI_COLOR_*` macros, in header order. |
| `icons` | The `CUI_ICON_*` macros, in header order. |
| `pages` | The component pages of the docs site, by id. |
| `categories` | The site's component categories, in its order. |

## Calls

Every function-like `cui_` macro, and every function that is not the `_ex` function behind a named-argument macro. `cui_button_ex` is not a call, because you write `cui_button(ui, "Save", .variant = CUI_BUTTON_PRIMARY)`; it is in `functions`, and in the `symbols` of `cui_button`. The begin and end functions of a block are calls of their own too, for code that has to leave early.

```json
"cui_button": {
  "block": false,
  "category": "actions",
  "deprecated": false,
  "doc": "",
  "end": null,
  "header": "include/cui/cui.h",
  "opts_struct": "cui_button_opts",
  "page": "button",
  "params": [
    { "name": "ui", "type": "cui_ctx *" },
    { "name": "label", "type": "const char *" }
  ],
  "returns": "bool",
  "section": "Buttons",
  "summary": "",
  "symbols": [ "cui_button_ex" ],
  "variadic": false
}
```

| Key | What it holds |
|---|---|
| `symbols` | The C functions the call comes down to: one, or for a block its begin and end function, `["cui_dialog_begin", "cui_dialog_end"]`. Each is in `functions`. |
| `block` | `true` for a call that takes children in braces: `cui_dialog(ui, "Title", &open) { ... }`. |
| `params` | The arguments you write, in order, as `{ "name", "type" }` with the C type as the header spells it (`const char *const *`, `void (*)(cui_ctx *ui, void *user)`). Named arguments are not among them, and neither is a value the macro fills in itself (`cui_prop_vec3` passes 3 components). |
| `opts_struct` | The options struct whose fields you can add as named arguments after `params`, or `null`. |
| `returns` | The C return type. For a block, what its begin function returns: `bool` means the children only run while it is open. |
| `variadic` | `true` for a printf-style call, whose last parameter is `...` (not in `params`). |
| `end` | For a call that opens something you close yourself, the function that closes it: `cui_dialog_begin` has `cui_dialog_end`, `cui_push_id` has `cui_pop_id`. Taken from the block macros, or else from the name (`cui_tree_table_begin` and `cui_tree_table_end`). `null` for a block, which closes itself. |
| `page` | The id of the docs page that explains it (a key of `pages`), as the site's function reference links it, or `null`. Layout functions are explained in the Layout guide, so they have none. |
| `category` | The category of that page, or `null`. |
| `header`, `section` | The header and the section of it that declares the first of `symbols`. |
| `deprecated` | `true` when its comment starts with "Deprecated". Such a call still builds, but gets no new features. |
| `doc` | The comment beside or right above the first of `symbols` in the header, or, when there is none, the comment above its options struct, where many components are described. Markdown: the comment's own text without its `/*` and `*` markers, with paragraphs, indented code and the header's backticks kept. Empty when the header has neither; the page's `summary` then describes the component. |
| `summary` | The first sentence of `doc`, on one line. |

## Functions

The C functions, by name, for code that cannot use the macros, such as a language binding. Each has `params` (every parameter, the options struct pointer included), `returns`, `variadic`, `header`, `section`, `deprecated`, `doc` and `summary`, with the same meaning as in a call.

## Structs

`opts_structs` and `data_structs` hold the same kind of entry:

| Key | What it holds |
|---|---|
| `header` | The header that declares it. |
| `doc` | The comment right above it, as for a call's `doc`. |
| `fields` | In declaration order, each with `name`, `type` (the C type), `default` and `doc`. |

A field's `doc` is its comment in the header. A field without one gets the description the site gives it: "One of ..." with the values for an enum of up to twelve, and a fixed sentence for fields that mean the same everywhere (`width`, `disabled`, `tooltip`). `default` is what the comment says after "default", as written there (`"320"`, `"\"%.0f\""`, `"the accent"`, `"1080 x 720"`); it is text, not a C expression, and `null` when the comment says nothing. The member `int _` that every options struct starts with is left out. Every options field starts at zero; `default` says what zero stands for.

Members of a struct or union nested inside a struct are not read. No public struct has one now.

## Enums

Each enum in `enums` has `header`, `doc` (the comment right above it) and `values`: its constants in declaration order, each with `name`, `value` (an integer, worked out from the header, so `1 << 3` is 8) and `doc` (the comment on the constant's line, empty when that line holds several constants). `cui_key`, `cui_cursor`, `cui_mod`, `cui_accent` and `cui_token` are here with the component enums.

An entry of `unnamed_enums` has the same keys; its `doc` is only a comment after the closing `};`.

## Colors and icons

A color has `name` (`CUI_COLOR_ACCENT`), `token` (the `cui_token` it stands for, `CUI_TOKEN_ACCENT`, or `null`), `params` (`["n"]` for `CUI_COLOR_SERIES(n)`, otherwise `null`) and `definition` (the macro's C text).

An icon has `name` (`CUI_ICON_TRASH_2`), `lucide` (the name of the Lucide icon it is, `trash-2`) and `codepoint`, the character in CUI's icon font, as an integer (private use area).

## Pages and categories

A page has `title`, `category`, `summary` (the first paragraph of its docs, as plain text) and `url` (its page on the docs site). A category has `id` and `title`.

## What is not in it

- Other macros, such as `CUI_FILL`, `CUI_PX(n)` and `CUI_RGB(hex)`. They are described in [Layout](layout.md) and [Theming](theming.md).
- Line numbers, so that the file only changes when the API does.
- Keyboard support and the live examples of a page. They are on the docs site.

# STYLE

Source and documentation formatting for turner. See AGENTS.md for build/test and tooling, README.md for layout. No
auto-formatter; match surrounding code.

## 1. Baseline

1. Whitespace, encoding, line endings: `.editorconfig` is authoritative. Tabs for indentation, LF, UTF-8, final newline,
   no trailing whitespace.
2. ASCII-only sources; escape required non-ASCII in string literals.
3. Tab width 8; keep lines within 120 columns. Unbreakable data (digests, byte arrays, base64) may exceed it.
4. Braces: Allman everywhere: functions, types, enums, namespaces, control statements, lambda bodies, `requires`
   expressions.
5. Language: C++23, `snake_case` for all names, types and concepts included. Template parameters are the exception:
   CamelCase, spelled out when naming a domain concept (`Protocol`, `Buffers`, `Transport`), a single capital for a bare
   generic (`T`, `F` for a callable, `H` for a handler).

## 2. Constructs

Rules covering cases the baseline does not.

### 2.1 Spacing

1. A space precedes `(` in a function/method declaration or definition and after `if`/`for`/`while`/`switch`. None in a
   call. `operator X` is a function name, so it takes the space too (`operator== (`, `operator-> ()`). None between a
   capture list and its parameters (`[&](auto h)`).
2. A pointer/reference binds to the name: `value_type *head`.
3. No space before an inheritance or enum-base colon (`enum class errc: int`).

### 2.2 Layout

1. One blank line after an opening `namespace` brace and after each access specifier; access specifiers sit at the
   class's own indentation. Close a namespace with nothing but its `// namespace[ name]` comment.
2. Group related one-liners (special members, alias sets) with no blank line; separate multi-line members with one blank
   line.

### 2.3 Line breaking

1. Break only to stay within the column limit. Break after the opening `(`, one argument per line, closing `)` on its
   own line. Exceptions: a function definition joins `)` to the last parameter so the brace stands alone; a call whose
   last argument is a braced initializer keeps the other arguments and the initializer's type, if the language requires
   one, on the call line, opens the brace on its own line at the statement's indent, puts each member on its own line
   with a trailing comma, and closes with `});`, the same shape as a trailing lambda; a `return` of an untyped
   designated initializer with more than one member always breaks, one member per line with a trailing comma. A braced
   construction takes the same shape: type on the statement line, brace on its own line at the statement's indent, one
   element per line. A chain that continues after a closing brace aligns its next call with that brace; otherwise
   chained calls are indented one tab.
2. Lead a continuation with its operator; one operand per line in a broken chain. Put the trailing `;` of a broken
   expression on its own line, aligned with the statement it terminates, when its last line is indented; a last line at
   the statement's indent keeps the `;`.
3. Constructor initializer and inheritance lists start on their own line, indented one tab, each entry led by a comma.
4. A lambda stays on one line if it fits; otherwise it expands with its brace at the owning statement's indent. A stored
   or returned lambda always expands.

### 2.4 Includes

1. Header: `#pragma once`, file comment, then includes. A `.cpp` includes its own header first. A `.test.cpp` that
   uses its module's `test.hpp` includes that before anything else.
2. Order: turner, then pal, then standard, no blank line between; module-local before rest of turner; alphabetical
   within a group.
3. Include a header for each symbol used directly, and only those. Rely on types an interface you use guarantees (e.g.
   `uint16_t` return delivers `<cstdint>`); but do not lean on symbols that merely arrive transitively.

### 2.5 Naming

1. Suffix non-public data members with `_` (`head_`).
2. Prefix internal-only identifiers (macros, headers, helpers) with `__` (`__turner_errc`, `__view.hpp`).

### 2.6 Documentation

1. Document public API with Doxygen `///`; open each header with a `/** \file ... */` block, marking internal ones
   `\internal`. Refer to parameters with `\a`.
2. Do not document `__`-prefixed or internal-namespace symbols, and do not wrap them in `/// \cond` ...
   `/// \endcond`: excluding `__`-prefixed namespaces is the Doxygen configuration's job.

### 2.7 Idioms

1. Every function returning `pal::result<>` is `[[nodiscard]]`; also mark queries and extractors whose point is the
   returned value (`empty`, `head`, `pop`, `release`). Do not blanket-mark: side-effecting returns (`push`, `remove`)
   and free pure helpers are left unmarked.
2. Mark non-throwing functions `noexcept`.
3. Prefer designated initializers for aggregates (`{.ptr = out, .ec = {}}`).
4. Confine anonymous-namespace helpers to the `.cpp`.
5. Wrap tool suppressions in matching markers:
   1. Tidy: `// NOLINTBEGIN`/`END`.
   2. Coverage, lines and their branches: `// LCOV_EXCL_START`/`STOP`.
   3. Coverage, branches only: `// LCOV_EXCL_BR_START`/`STOP`.
   4. Coverage, single line: `// LCOV_EXCL_LINE` or `// LCOV_EXCL_BR_LINE` at its end if it fits within the column
      limit.
6. Preserve the row structure of hand-laid data tables; do not repack them.

## 3. Documentation

Rules for the project's own documentation: `README.md`, `AGENTS.md`, this file, and the `.md` files beside them.
`ninja style-check` reads only C++ sources, so these are held by review rather than by a target.

### 3.1 Layout

1. Wrap prose at the column limit of [Baseline](#1-baseline) item 3. Tables and links may exceed it.
2. Indent with spaces
3. Number every heading below the title, and every list item including nested ones, so that any statement can be cited.
4. Cite a section as a markdown link whose label is the section name and whose anchor carries the number:
   `[Spacing](#21-spacing)`, or `[STYLE 2.1](STYLE.md#21-spacing)` across files. The label reads as part of the
   sentence, and a renumbered heading breaks the anchor visibly instead of leaving a bare number pointing somewhere
   wrong. Cite an individual item as the section link followed by `item N`.
5. Name a whole document as a link too, labelled with its filename: `[STYLE.md](STYLE.md)`.

### 3.2 Prose

1. Cap a paragraph at four sentences or six lines. Longer means it wanted to be a list.
2. Lead with the statement a reader acts on and put the reasoning after it. A reader who already knows why should not
   have to scroll past it.
3. Three or more facts sharing a shape are a table, not a paragraph each.
4. No forward references. Cite the number rather than promising the explanation later.

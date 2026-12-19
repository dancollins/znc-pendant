# Lint

Run from the repository with the workspace venv active:

```sh
pip install -r scripts/requirements-lint.txt
scripts/lint.sh          # check
scripts/lint.sh --fix    # apply clang-format, then check
```

The script checks tracked and untracked (not ignored) files and exits non-zero
on any failure or missing tool.

| Check | Tool | Scope |
|-------|------|-------|
| C formatting | `clang-format` 23.1.3 with the project `.clang-format` | `*.c`, `*.h` |
| Comment ban | `ast-grep` rules in `lint/ast-grep/`, matching tree-sitter `comment` nodes | C, Python, YAML, Bash (shebangs allowed) |
| Comment ban | `scripts/check_comments.py` | devicetree (`//`, `/* */`), Kconfig, CMake, `.conf`, `_defconfig` (`#`) |
| Whitespace, indentation, line length | `editorconfig-checker` with Zephyr's `.editorconfig` | all files |

ast-grep has no bundled tree-sitter grammar for devicetree, Kconfig or CMake,
so those use the line-based checker. It ignores quoted strings, C preprocessor
directives in devicetree, and property names such as `#address-cells`.

`.clang-format` is based on Google style with 4-space indentation, Mozilla
brace placement, one argument or parameter per line when a call or
declaration wraps, and no short single-line blocks, ifs or functions.

`.editorconfig` is copied from upstream Zephyr with two changes:

- `[*.{c,h}]` uses 4-space indentation, to match `.clang-format`.
- `[*.md]` turns off `max_line_length`, because Markdown tables cannot wrap.

Devicetree and Kconfig keep upstream's tab indentation.
`.editorconfig-checker.json` sets `SpacesAfterTabs`, because devicetree
continuation lines are indented with tabs and aligned with spaces.

Markdown files are exempt from the comment ban: they are where documentation
lives.

Kconfig `help` text is not a comment and is allowed (decision 13). `LICENSE`
holds the Apache-2.0 licence text; source files have no licence headers
(decision 12).

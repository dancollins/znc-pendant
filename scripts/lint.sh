#!/usr/bin/env bash
set -euo pipefail

cd "$(dirname "$0")/.."

fix=0
if [[ "${1:-}" == "--fix" ]]; then
    fix=1
fi

status=0
mapfile -t c_files < <(git ls-files --cached --others --exclude-standard '*.c' '*.h')
mapfile -t all_files < <(git ls-files --cached --others --exclude-standard)

if ((${#c_files[@]})); then
    if ((fix)); then
        clang-format -i "${c_files[@]}"
    fi
    echo "clang-format"
    clang-format --dry-run --Werror "${c_files[@]}" || status=1
fi

echo "ast-grep"
ast-grep scan --error || status=1

echo "check_comments"
python3 -I scripts/check_comments.py "${all_files[@]}" || status=1

echo "editorconfig"
ec "${all_files[@]}" || status=1

exit $status

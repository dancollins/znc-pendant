import re
import sys
from pathlib import Path

SLASH = re.compile(r'\.(dts|dtsi|overlay)$')
HASH = re.compile(r'(^|/)(Kconfig[^/]*|CMakeLists\.txt|[^/]*\.cmake|[^/]*\.conf|[^/]*_defconfig)$')
PREPROCESSOR = re.compile(r'\s*#\s*(include|define|undef|if|ifdef|ifndef|elif|else|endif)\b')


def strip_strings(line):
    return re.sub(r'"(\\.|[^"\\])*"', '""', line)


def slash_comments(text):
    for n, line in enumerate(text.splitlines(), 1):
        code = strip_strings(line)
        if '//' in code or '/*' in code:
            yield n


def hash_comments(text):
    for n, line in enumerate(text.splitlines(), 1):
        code = strip_strings(line)
        if re.search(r'(^|\s)#', code) and not PREPROCESSOR.match(code):
            yield n


def main(paths):
    failed = False
    for path in paths:
        if SLASH.search(path):
            check = slash_comments
        elif HASH.search(path):
            check = hash_comments
        else:
            continue
        for n in check(Path(path).read_text()):
            print(f'{path}:{n}: comment not allowed; document in docs/*.md instead')
            failed = True
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))

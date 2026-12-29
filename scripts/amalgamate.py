#!/usr/bin/env python3
"""Generates the single-header distribution of MOJO-8 from include/mojo8/ and src/.

    python3 scripts/amalgamate.py                  write single_header/mojo8.h
    python3 scripts/amalgamate.py --output <path>  write to <path>
    python3 scripts/amalgamate.py --check          exit with 1 if the file is out of date

The output depends only on the contents of the inputs and always uses LF line endings. Anything in
the sources that this script does not know how to handle is an error, never a silent omission.
"""

import argparse
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
DEFAULT_OUTPUT = ROOT / "single_header" / "mojo8.h"

# In dependency order.
PUBLIC_HEADERS = [
    "include/mojo8/types.h",
    "include/mojo8/video.h",
    "include/mojo8/audio.h",
    "include/mojo8/mojo8.h",
]
INTERNAL_HEADER = "src/mojo8_internal.h"
SOURCES = [
    "src/mojo8_context.c",
    "src/mojo8_video.c",
    "src/mojo8_audio.c",
    "src/mojo8_state.c",
]

# Each section includes its system headers once, at its top.
PUBLIC_SYSTEM_HEADERS = ["stdbool.h", "stddef.h", "stdint.h"]
IMPLEMENTATION_SYSTEM_HEADERS = ["stdlib.h", "string.h"]
PROJECT_HEADERS = {"mojo8/types.h", "mojo8/video.h", "mojo8/audio.h", "mojo8/mojo8.h"}

INCLUDE = re.compile(r'^[ \t]*#[ \t]*include\b[ \t]*(.*?)[ \t]*$', re.MULTILINE)
DEFINE = re.compile(r"^[ \t]*#[ \t]*define[ \t]+(\w+)", re.MULTILINE)
UNDEF = re.compile(r"^[ \t]*#[ \t]*undef\b", re.MULTILINE)

EXTERN_C_OPEN = '#ifdef __cplusplus\nextern "C" {\n#endif\n'
EXTERN_C_CLOSE = "#ifdef __cplusplus\n}\n#endif\n"
INTERNAL_DEFAULT = "#ifndef MOJO8_INTERNAL\n#  define MOJO8_INTERNAL\n#endif\n"

BANNER = """\
/*
 * MOJO-8 {version} - hardware-constrained 8-bit video and audio library (single-header build)
 *
 * GENERATED FILE - DO NOT EDIT DIRECTLY. Created by scripts/amalgamate.py from include/mojo8/ and
 * src/ of https://github.com/remyroez/mojo-8. The documents under docs/ that the comments mention
 * are in that repository.
 *
 * Usage: works as C11 and as C++11 or later. Include this file wherever you need the API, and in
 * exactly ONE .c or .cpp file define MOJO8_IMPLEMENTATION first:
 *
 *     #define MOJO8_IMPLEMENTATION
 *     #include "mojo8.h"
 *
 * Optionally, define MOJO8_STATIC as well to make every function static. The API is then private
 * to that file, so define both macros before its first (direct or indirect) include of mojo8.h,
 * and do not define MOJO8_STATIC in files without the implementation:
 *
 *     #define MOJO8_STATIC
 *     #define MOJO8_IMPLEMENTATION
 *     #include "mojo8.h"
 *
{license}
 */
"""


class AmalgamationError(Exception):
    pass


def read(path):
    text = (ROOT / path).read_bytes().decode("utf-8").replace("\r\n", "\n")
    if not text.isascii():
        raise AmalgamationError(f"{path}: contains non-ASCII characters")
    return text


def remove_once(text, block, path):
    if text.count(block) != 1:
        raise AmalgamationError(f"{path}: expected exactly one occurrence of:\n{block}")
    return text.replace(block, "")


def strip_guard(text, guard, path):
    start = f"#ifndef {guard}\n#define {guard}\n"
    end = f"#endif /* {guard} */\n"
    if not text.startswith(start) or not text.endswith(end):
        raise AmalgamationError(f"{path}: expected the include guard {guard} around the whole file")
    return text[len(start) : -len(end)]


def strip_includes(text, project_headers, system_headers, path):
    allowed = {f'"{name}"' for name in project_headers} | {f"<{name}>" for name in system_headers}
    for target in INCLUDE.findall(text):
        if target not in allowed:
            raise AmalgamationError(f"{path}: unexpected #include {target}")
    return re.sub(INCLUDE.pattern + r"\n", "", text, flags=re.MULTILINE)


def section(path, text):
    text = re.sub(r"\n{3,}", "\n\n", text.strip("\n"))
    return f"/* ======== {path} ======== */\n\n{text}\n"


def system_includes(names):
    return "".join(f"#include <{name}>\n" for name in names)


def public_section(path):
    text = strip_guard(read(path), f"MOJO8_{Path(path).stem.upper()}_H", path)
    text = strip_includes(text, PROJECT_HEADERS, PUBLIC_SYSTEM_HEADERS, path)
    text = remove_once(text, EXTERN_C_OPEN, path)
    text = remove_once(text, EXTERN_C_CLOSE, path)
    return section(path, text)


def internal_section():
    path = INTERNAL_HEADER
    text = strip_guard(read(path), "MOJO8_INTERNAL_H", path)
    text = strip_includes(
        text, PROJECT_HEADERS, PUBLIC_SYSTEM_HEADERS + IMPLEMENTATION_SYSTEM_HEADERS, path
    )
    # The generated file defines MOJO8_INTERNAL itself.
    text = re.sub(r"/\*[^\n]*\*/\n(?=" + re.escape(INTERNAL_DEFAULT) + ")", "", text)
    text = remove_once(text, INTERNAL_DEFAULT, path)
    return section(path, text)


def source_section(path):
    text = strip_includes(
        read(path),
        PROJECT_HEADERS | {Path(INTERNAL_HEADER).name},
        PUBLIC_SYSTEM_HEADERS + IMPLEMENTATION_SYSTEM_HEADERS,
        path,
    )
    return section(path, text)


def undef_section(declarations, implementation):
    """#undefs every macro that the implementation defines, so that none reaches the user."""
    if UNDEF.search(implementation):
        raise AmalgamationError("src/: #undef is not supported")
    names = ["MOJO8_INTERNAL"] + DEFINE.findall(implementation)
    public = set(DEFINE.findall(declarations))
    for name in names:
        if names.count(name) > 1:
            raise AmalgamationError(f"src/: macro {name} is defined more than once")
        if name in public:
            raise AmalgamationError(f"src/: macro {name} is also defined by a public header")
        if not name.startswith("MOJO8_"):
            raise AmalgamationError(f"src/: macro {name} lacks the MOJO8_ prefix")
    undefs = "".join(f"#undef {name}\n" for name in names)
    return f"/* Keep the internal macros out of the including file. */\n{undefs}"


def check_file_lists():
    listed = set(PUBLIC_HEADERS + [INTERNAL_HEADER] + SOURCES)
    found = {
        path.relative_to(ROOT).as_posix()
        for directory in ("include", "src")
        for path in (ROOT / directory).rglob("*")
        if path.suffix in (".h", ".c")
    }
    if listed != found:
        names = ", ".join(sorted(listed ^ found))
        raise AmalgamationError(f"update the file lists in scripts/amalgamate.py: {names}")


def banner():
    types = read("include/mojo8/types.h")
    version = []
    for part in ("MAJOR", "MINOR", "PATCH"):
        match = re.search(rf"^#define MOJO8_VERSION_{part} (\d+)$", types, re.MULTILINE)
        if match is None:
            raise AmalgamationError(f"include/mojo8/types.h: MOJO8_VERSION_{part} not found")
        version.append(match.group(1))
    license_text = read("LICENSE").strip("\n")
    if "*/" in license_text:
        raise AmalgamationError("LICENSE: contains a comment terminator")
    license_lines = "\n".join(f" * {line}".rstrip() for line in license_text.split("\n"))
    return BANNER.format(version=".".join(version), license=license_lines)


def generate():
    check_file_lists()
    declarations = "\n".join(public_section(path) for path in PUBLIC_HEADERS)
    implementation = "\n".join([internal_section()] + [source_section(path) for path in SOURCES])
    blocks = [
        banner(),
        "#ifndef MOJO8_MOJO8_H\n#define MOJO8_MOJO8_H\n",
        system_includes(PUBLIC_SYSTEM_HEADERS),
        EXTERN_C_OPEN,
        declarations,
        EXTERN_C_CLOSE,
        "#endif /* MOJO8_MOJO8_H */\n",
        "/* Outside the guard above, so that an earlier plain include does not disable it. */\n"
        "#ifdef MOJO8_IMPLEMENTATION\n"
        "#ifndef MOJO8_IMPLEMENTATION_INCLUDED\n"
        "#define MOJO8_IMPLEMENTATION_INCLUDED\n",
        system_includes(IMPLEMENTATION_SYSTEM_HEADERS),
        "/* MSVC reports unused static functions at the end of the file, so this cannot be undone. */\n"
        "#if defined(MOJO8_STATIC) && defined(_MSC_VER) && !defined(__clang__)\n"
        "#  pragma warning(disable : 4505)\n"
        "#endif\n",
        EXTERN_C_OPEN,
        "#define MOJO8_INTERNAL static\n",
        implementation,
        undef_section(declarations, implementation),
        EXTERN_C_CLOSE,
        "#endif /* MOJO8_IMPLEMENTATION_INCLUDED */\n#endif /* MOJO8_IMPLEMENTATION */\n",
    ]
    return "\n".join(blocks).encode("ascii")


def main():
    parser = argparse.ArgumentParser(description="Generate the MOJO-8 single-header distribution.")
    parser.add_argument(
        "--output", type=Path, default=DEFAULT_OUTPUT, help="default: single_header/mojo8.h"
    )
    parser.add_argument(
        "--check", action="store_true", help="compare the output file instead of writing it"
    )
    args = parser.parse_args()

    try:
        content = generate()
    except (AmalgamationError, OSError, UnicodeDecodeError) as error:
        print(f"amalgamate.py: error: {error}", file=sys.stderr)
        return 1

    if not args.check:
        args.output.parent.mkdir(parents=True, exist_ok=True)
        args.output.write_bytes(content)
        print(f"Wrote {args.output}")
        return 0

    current = args.output.read_bytes() if args.output.is_file() else None
    if current == content:
        print(f"{args.output} is up to date.")
        return 0
    problem = "does not exist" if current is None else "is out of sync with include/ and src/"
    command = "python3 scripts/amalgamate.py"
    if args.output != DEFAULT_OUTPUT:
        command += f" --output {args.output}"
    print(f"{args.output} {problem}. Run `{command}` to regenerate it.", file=sys.stderr)
    return 1


if __name__ == "__main__":
    sys.exit(main())

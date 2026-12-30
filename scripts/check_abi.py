#!/usr/bin/env python3
"""Checks the C ABI of MOJO-8 against the symbol manifest abi/symbols.txt.

    python3 scripts/check_abi.py                                check the public headers and manifest
    python3 scripts/check_abi.py --library <path>...            also check built shared libraries
    python3 scripts/check_abi.py --object <path>...             also check object files, such as the
                                                                compiled single header
    python3 scripts/check_abi.py --object <path> --expect-empty the object must export nothing
                                                                (MOJO8_STATIC)

Exits with 0 if everything matches and with 1 otherwise. A binary must define exactly the symbols of
the manifest. The file format is detected from the contents: DLLs are parsed here without any tool,
ELF and Mach-O files need `nm` or `llvm-nm` (or the one named by the NM environment variable).
"""

import argparse
import os
import re
import shutil
import struct
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
INCLUDE_DIR = ROOT / "include" / "mojo8"
MANIFEST = ROOT / "abi" / "symbols.txt"
PREFIX = "mojo8_"

COMMENT_OR_STRING = re.compile(
    r'/\*.*?\*/|//[^\n]*|"(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])*\'', re.DOTALL
)
DIRECTIVE = re.compile(r"^[ \t]*#(?:[^\n]*\\\n)*[^\n]*", re.MULTILINE)
EXTERN_C_OPEN = re.compile(
    r'^#[ \t]*ifdef[ \t]+__cplusplus[ \t]*\n[ \t]*extern "C" \{[ \t]*\n#[ \t]*endif\b', re.MULTILINE
)
EXTERN_C_CLOSE = re.compile(
    r"^#[ \t]*ifdef[ \t]+__cplusplus[ \t]*\n[ \t]*\}[ \t]*\n#[ \t]*endif\b", re.MULTILINE
)
API = re.compile(r"\bMOJO8_API\b")
# The declared name is the identifier in front of the first parenthesis.
API_FUNCTION = re.compile(r"\bMOJO8_API\b[^;{}()]*?\b([A-Za-z_]\w*)\s*\(")
TYPEDEF_DECL = re.compile(r"\btypedef\b[^;]*;")
PROTOTYPE = re.compile(r"\b([A-Za-z_]\w*)\s*\(")
FORBIDDEN = [
    (re.compile(r"\blong\b"), "`long` has a different size on Windows; use <stdint.h> types"),
    (re.compile(r"\b(?:float|double)\b"), "floating-point types are not allowed"),
    (re.compile(r"#[ \t]*include[ \t]*[<\"]math\.h[>\"]"), "<math.h> is not allowed"),
    (
        re.compile(r"__attribute__\s*\(\(.*?\b(?:packed|__packed__)\b|#[ \t]*pragma[ \t]+pack\b"),
        "compiler-specific structure packing is not allowed",
    ),
]

# Defined by the linker or the C runtime startup files in some ELF shared libraries.
ELF_RUNTIME_SYMBOLS = {"_init", "_fini", "_edata", "_end", "__bss_start"}

MACHO_MAGICS = {b"\xcf\xfa\xed\xfe", b"\xce\xfa\xed\xfe"}
MACHO_FAT_MAGICS = {b"\xca\xfe\xba\xbe", b"\xca\xfe\xba\xbf"}


class AbiError(Exception):
    pass


def display(path):
    path = Path(path)
    return path.relative_to(ROOT).as_posix() if path.is_relative_to(ROOT) else str(path)


def strip_comments(text):
    """Replaces comments with spaces, keeping strings and line numbers."""

    def replace(match):
        token = match.group(0)
        return token if token[0] in "\"'" else " " + "\n" * token.count("\n")

    return COMMENT_OR_STRING.sub(replace, text)


def check_header(path, errors):
    """Returns the names of the MOJO8_API functions that a public header declares."""
    name = display(path)
    text = strip_comments(path.read_bytes().decode("utf-8").replace("\r\n", "\n"))

    def error(position, message):
        errors.append(f"{name}:{text.count(chr(10), 0, position) + 1}: {message}")

    for pattern, message in FORBIDDEN:
        for match in pattern.finditer(text):
            error(match.start(), message)

    # Same length as `text`, so that positions stay valid.
    code = DIRECTIVE.sub(lambda match: re.sub(r"[^\n]", " ", match.group(0)), text)

    opening = list(EXTERN_C_OPEN.finditer(text))
    closing = list(EXTERN_C_CLOSE.finditer(text))
    guarded = range(0)
    if len(opening) == 1 and len(closing) == 1 and opening[0].end() <= closing[0].start():
        guarded = range(opening[0].end(), closing[0].start())
    else:
        errors.append(f'{name}: expected exactly one `#ifdef __cplusplus` / extern "C" {{ }} guard')

    functions = []
    api_name_positions = set()
    for api in API.finditer(code):
        match = API_FUNCTION.match(code, api.start())
        if match is None:
            error(api.start(), "cannot parse this MOJO8_API declaration as a function")
            continue
        function = match.group(1)
        if not function.startswith(PREFIX):
            error(api.start(), f"public function {function} lacks the {PREFIX} prefix")
        if guarded and api.start() not in guarded:
            error(api.start(), f'{function} is declared outside the extern "C" guard')
        functions.append(function)
        api_name_positions.add(match.start(1))
    non_typedef = TYPEDEF_DECL.sub(lambda m: re.sub(r"[^\n]", " ", m.group(0)), code)
    for match in PROTOTYPE.finditer(non_typedef):
        if match.start(1) not in api_name_positions:
            error(match.start(1), f"{match.group(1)} is declared without MOJO8_API")
    return functions


def read_manifest(errors):
    name = display(MANIFEST)
    content = MANIFEST.read_bytes()
    if b"\r" in content:
        errors.append(f"{name}: must use LF line endings")
    if not content.endswith(b"\n"):
        errors.append(f"{name}: must end with a newline")
    symbols = content.decode("ascii").splitlines()
    for symbol in symbols:
        if not re.fullmatch(rf"{PREFIX}\w+", symbol):
            errors.append(f"{name}: invalid symbol {symbol!r}")
    if symbols != sorted(set(symbols)):
        errors.append(f"{name}: must be sorted, without duplicates")
    return set(symbols)


def compare(name, actual, expected, errors):
    missing = sorted(expected - actual)
    unexpected = sorted(actual - expected)
    if missing or unexpected:
        lines = [f"{name}: {len(missing)} missing and {len(unexpected)} unexpected symbol(s)"]
        lines += [f"  - {symbol} (missing)" for symbol in missing]
        lines += [f"  + {symbol} (unexpected)" for symbol in unexpected]
        errors.append("\n".join(lines))


def check_headers(expected, errors):
    paths = sorted(INCLUDE_DIR.rglob("*.h"))
    if not paths:
        raise AbiError(f"no headers found in {INCLUDE_DIR}")
    functions = [function for path in paths for function in check_header(path, errors)]
    for function in sorted(set(functions)):
        if functions.count(function) > 1:
            errors.append(f"include/mojo8: {function} is declared more than once")
    compare(
        f"public headers compared with {display(MANIFEST)}", set(functions), expected, errors
    )
    return len(paths)


def pe_exports(data):
    """Reads the export directory of a PE32 or PE32+ image."""

    def u16(offset):
        return struct.unpack_from("<H", data, offset)[0]

    def u32(offset):
        return struct.unpack_from("<I", data, offset)[0]

    pe = u32(0x3C)
    if data[pe : pe + 4] != b"PE\0\0":
        raise AbiError("invalid PE signature")
    section_count = u16(pe + 6)
    optional = pe + 24
    sections = optional + u16(pe + 20)
    magic = u16(optional)
    if magic not in (0x10B, 0x20B):
        raise AbiError(f"unknown PE optional header magic {magic:#x}")
    directories = optional + (96 if magic == 0x10B else 112)
    if u32(directories - 4) == 0 or u32(directories) == 0:
        return set()

    def file_offset(rva):
        for index in range(section_count):
            section = sections + 40 * index
            start, raw_size, raw_offset = struct.unpack_from("<III", data, section + 12)
            if start <= rva < start + raw_size:
                return raw_offset + rva - start
        raise AbiError(f"RVA {rva:#x} is outside every PE section")

    directory = file_offset(u32(directories))
    function_count, name_count, functions_rva, names_rva, ordinals_rva = struct.unpack_from(
        "<IIIII", data, directory + 20
    )
    symbols = set()
    named = set()
    for index in range(name_count):
        start = file_offset(u32(file_offset(names_rva + 4 * index)))
        symbol = data[start : data.index(b"\0", start)].decode("ascii", "backslashreplace")
        ordinal = u16(file_offset(ordinals_rva + 2 * index))
        if ordinal >= function_count:
            raise AbiError(f"export {symbol!r} references out-of-range ordinal index {ordinal}")
        if u32(file_offset(functions_rva + 4 * ordinal)) == 0:
            raise AbiError(f"export {symbol!r} has a zero RVA")
        symbols.add(symbol)
        named.add(ordinal)
    # Functions may also be exported by ordinal only; a zero address marks an unused ordinal.
    for index in range(function_count):
        if index not in named and u32(file_offset(functions_rva + 4 * index)) != 0:
            symbols.add(f"<ordinal {u32(directory + 16) + index} without a name>")
    return symbols


def nm_symbols(path, flags):
    override = os.environ.get("NM")
    tool = shutil.which(override) if override else shutil.which("nm") or shutil.which("llvm-nm")
    if tool is None:
        raise AbiError(f"{override or 'nm or llvm-nm'} not found")
    # -P prints one "name type value size" line per symbol.
    result = subprocess.run([tool, "-P", *flags, str(path)], capture_output=True, text=True)
    if result.returncode != 0:
        raise AbiError(f"{tool} failed: {result.stderr.strip()}")
    return {line.split()[0] for line in result.stdout.splitlines() if line.strip()}


def exported_symbols(path, is_object):
    data = path.read_bytes()
    if data[:4] == b"\x7fELF":
        relocatable = data[16:18] in (b"\x01\x00", b"\x00\x01")  # ET_REL, in either byte order
        if relocatable != is_object:
            raise AbiError(f"use {'--library' if is_object else '--object'} for this file")
        symbols = nm_symbols(path, ["-g" if is_object else "-D", "--defined-only"])
        symbols = {symbol.split("@")[0] for symbol in symbols}  # Drop symbol versions.
        return symbols if is_object else symbols - ELF_RUNTIME_SYMBOLS
    if data[:4] in MACHO_MAGICS:
        relocatable = data[12:16] == b"\x01\x00\x00\x00"  # MH_OBJECT
        if relocatable != is_object:
            raise AbiError(f"use {'--library' if is_object else '--object'} for this file")
        # C names carry a leading underscore.
        return {symbol.removeprefix("_") for symbol in nm_symbols(path, ["-g", "-U"])}
    if data[:4] in MACHO_FAT_MAGICS:
        raise AbiError("universal binaries are not supported; extract one architecture with lipo")
    if data[:2] == b"MZ" and not is_object:
        return pe_exports(data)
    kind = "ELF or Mach-O object file" if is_object else "ELF, Mach-O, or PE shared library"
    raise AbiError(f"not a supported {kind}")


def main():
    parser = argparse.ArgumentParser(description="Check the C ABI of MOJO-8.")
    parser.add_argument(
        "--library", type=Path, nargs="+", action="extend", default=[], metavar="PATH",
        help="shared libraries (.so, .dylib, .dll) that must export exactly the manifest",
    )
    parser.add_argument(
        "--object", type=Path, nargs="+", action="extend", default=[], metavar="PATH",
        help="object files that must define exactly the manifest",
    )
    parser.add_argument(
        "--expect-empty", action="store_true", help="the --object files must not export anything"
    )
    args = parser.parse_args()
    if args.expect_empty and not args.object:
        parser.error("--expect-empty requires --object")

    errors = []
    passed = []
    try:
        expected = read_manifest(errors)
        header_count = check_headers(expected, errors)
        passed.append(f"{header_count} public headers declare the {len(expected)} symbols of "
                      f"{display(MANIFEST)}")
    except (AbiError, OSError, UnicodeDecodeError) as error:
        print(f"check_abi.py: error: {error}", file=sys.stderr)
        return 1

    binaries = [(path, False) for path in args.library] + [(path, True) for path in args.object]
    for path, is_object in binaries:
        wanted = set() if is_object and args.expect_empty else expected
        try:
            symbols = exported_symbols(path, is_object)
        except (AbiError, OSError, struct.error, ValueError) as error:
            errors.append(f"{path}: {error}")
            continue
        compare(str(path), symbols, wanted, errors)
        passed.append(f"{path} exports exactly {len(wanted)} symbols")

    if errors:
        print("C ABI check failed:", file=sys.stderr)
        for error in errors:
            print(error, file=sys.stderr)
        return 1
    for line in passed:
        print(f"OK: {line}")
    return 0


if __name__ == "__main__":
    sys.exit(main())

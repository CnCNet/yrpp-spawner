"""Extract StringTable::TryFetchString strings into a Ra2CsfFile .csf.ini file.

The C++ extraction is performed by GNU gettext's xgettext. This script only
configures the keyword mapping, reads the emitted PO file, and writes the
Ra2CsfFile text format. The second TryFetchString argument (the default value)
becomes the INI value; the first argument (the CSF label) becomes the INI
section name.
"""

from __future__ import annotations

import argparse
import ast
import os
import re
import shutil
import subprocess
import sys
import tempfile
from dataclasses import dataclass, field
from pathlib import Path
from typing import List, Optional

REPO_ROOT = Path(__file__).resolve().parent.parent
SOURCE_ROOT = REPO_ROOT / "src"
DEFAULT_OUTPUT = REPO_ROOT / "stringtable01.csf.ini"

SOURCE_SUFFIXES = {
    ".c",
    ".cc",
    ".cpp",
    ".cppm",
    ".cxx",
    ".c++",
    ".h",
    ".hh",
    ".hpp",
    ".hxx",
    ".h++",
    ".inl",
    ".ipp",
    ".ixx",
    ".tlh",
    ".tli",
}

INI_HEADER_SECTION = "SadPencil.Ra2CsfFile.Ini"
INI_VERSION = 2
CSF_VERSION = 3
CSF_LANGUAGE = 0

KEYWORD = "TryFetchString:2,1c"
MIN_XGETTEXT_VERSION = (0, 22, 0)

PO_KEYWORD_RE = re.compile(r"^(msgctxt|msgid|msgstr|msgid_plural|msgstr\[\d+\])\s+(.*)$")


class ExtractionError(Exception):
    """A user-facing extraction error."""


@dataclass
class Entry:
    label: str
    value: str
    references: List[str] = field(default_factory=list)


def parse_args(argv: Optional[List[str]] = None) -> argparse.Namespace:
    parser = argparse.ArgumentParser(
        description=(
            "Extract StringTable::TryFetchString labels and default values from "
            "src/ and write them to stringtable01.csf.ini."
        )
    )
    parser.add_argument(
        "-o",
        "--output",
        type=Path,
        default=DEFAULT_OUTPUT,
        help=f"output file (default: {DEFAULT_OUTPUT})",
    )
    parser.add_argument(
        "--xgettext",
        default=os.environ.get("XGETTEXT", "xgettext"),
        help="xgettext executable (default: xgettext from PATH or the XGETTEXT environment variable)",
    )
    return parser.parse_args(argv)


def find_sources() -> List[Path]:
    if not SOURCE_ROOT.is_dir():
        raise ExtractionError(f"source directory not found: {SOURCE_ROOT}")

    sources = sorted(
        (
            path
            for path in SOURCE_ROOT.rglob("*")
            if path.is_file() and path.suffix.lower() in SOURCE_SUFFIXES
        ),
        key=lambda path: path.relative_to(REPO_ROOT).as_posix(),
    )
    if not sources:
        raise ExtractionError(f"no C++ source files found under {SOURCE_ROOT}")
    return sources


def find_xgettext(requested: str) -> str:
    executable = shutil.which(requested)
    if executable is None:
        raise ExtractionError(
            f"xgettext executable not found: {requested!r}. Install GNU gettext "
            "0.22 or newer and make xgettext available in PATH, or pass --xgettext."
        )

    try:
        result = subprocess.run(
            [executable, "--version"],
            capture_output=True,
            text=True,
            encoding="utf-8",
            errors="replace",
        )
    except OSError as exc:
        raise ExtractionError(f"could not run xgettext: {exc}") from exc

    if result.returncode != 0:
        raise ExtractionError(f"xgettext --version failed: {result.stderr.strip()}")

    match = re.search(r"(\d+)\.(\d+)(?:\.(\d+))?", result.stdout)
    if match is None:
        raise ExtractionError(f"could not determine xgettext version from {result.stdout.strip()!r}")

    version = (int(match.group(1)), int(match.group(2)), int(match.group(3) or 0))
    if version < MIN_XGETTEXT_VERSION:
        required = ".".join(map(str, MIN_XGETTEXT_VERSION))
        found = ".".join(map(str, version))
        raise ExtractionError(
            f"xgettext {found} is too old; GNU gettext {required} or newer is "
            'required for wide string (L"...") extraction.'
        )

    return executable


def run_xgettext(xgettext: str, sources: List[Path], po_path: Path) -> None:
    command = [
        xgettext,
        "--language=C++",
        "--from-code=UTF-8",
        "--no-wrap",
        "--sort-by-file",
        "-k",
        f"-k{KEYWORD}",
        "--output",
        str(po_path),
    ]
    command.extend(path.relative_to(REPO_ROOT).as_posix() for path in sources)

    try:
        result = subprocess.run(
            command,
            cwd=REPO_ROOT,
            capture_output=True,
            text=True,
            encoding="utf-8",
            errors="replace",
        )
    except OSError as exc:
        raise ExtractionError(f"could not run xgettext: {exc}") from exc

    if result.returncode != 0:
        message = result.stderr.strip() or result.stdout.strip()
        raise ExtractionError(f"xgettext failed with exit code {result.returncode}: {message}")

    if result.stderr.strip():
        print(result.stderr.rstrip(), file=sys.stderr)


def decode_po_string(text: str, line_number: int) -> str:
    try:
        value = ast.literal_eval(text)
    except (SyntaxError, ValueError) as exc:
        raise ExtractionError(f"invalid PO string on line {line_number}: {text!r}") from exc

    if not isinstance(value, str):
        raise ExtractionError(f"unexpected PO value on line {line_number}: {text!r}")
    return value


def finish_entry(current: Optional[dict]) -> Optional[Entry]:
    if current is None:
        return None

    label = current["msgctxt"]
    value = current["msgid"]
    references = current["references"]

    if label is None and (value is None or value == ""):
        # The PO header.
        return None
    if label is None:
        location = f" ({'; '.join(references)})" if references else ""
        raise ExtractionError(f"found a TryFetchString entry without a msgctxt{location}")
    if value is None:
        location = f" ({'; '.join(references)})" if references else ""
        raise ExtractionError(f"found a TryFetchString entry without a msgid{location}")

    return Entry(label, value, references)


def parse_po(po_path: Path) -> List[Entry]:
    entries: List[Entry] = []
    current: Optional[dict] = None
    current_field: Optional[str] = None

    def start_entry() -> dict:
        return {"msgctxt": None, "msgid": None, "references": []}

    with po_path.open("r", encoding="utf-8") as stream:
        for line_number, raw_line in enumerate(stream, 1):
            line = raw_line.strip()
            if not line:
                entry = finish_entry(current)
                if entry is not None:
                    entries.append(entry)
                current = None
                current_field = None
                continue

            if line.startswith('"'):
                if current is None or current_field is None:
                    raise ExtractionError(f"unexpected PO continuation on line {line_number}")
                value = decode_po_string(line, line_number)
                if current_field in ("msgctxt", "msgid"):
                    current[current_field] = (current[current_field] or "") + value
                continue

            if line.startswith("#"):
                if current is None:
                    current = start_entry()
                if line.startswith("#:"):
                    reference = line[2:].strip()
                    if reference:
                        current["references"].append(reference)
                continue

            match = PO_KEYWORD_RE.match(line)
            if match is None:
                raise ExtractionError(f"unexpected PO line {line_number}: {line!r}")

            keyword = match.group(1)
            value = decode_po_string(match.group(2), line_number)
            if keyword in ("msgctxt", "msgid"):
                if current is None:
                    current = start_entry()
                current[keyword] = value
                current_field = keyword
            else:
                current_field = "ignored"

    entry = finish_entry(current)
    if entry is not None:
        entries.append(entry)
    return entries


def normalize_line_breaks(value: str) -> str:
    if "\r" not in value:
        return value

    result: List[str] = []
    index = 0
    length = len(value)
    while index < length:
        if value[index] != "\r":
            result.append(value[index])
            index += 1
            continue

        carriage_returns = 1
        next_index = index + 1
        while next_index < length and value[next_index] == "\r":
            carriage_returns += 1
            next_index += 1

        if next_index < length and value[next_index] == "\n":
            result.append("\n")
            index = next_index + 1
        else:
            result.append("\n" * carriage_returns)
            index = next_index

    return "".join(result)


def validate_label(label: str, references: List[str]) -> None:
    location = f" ({'; '.join(references)})" if references else ""
    if not label:
        raise ExtractionError(f"empty CSF label{location}")
    if any(ord(character) < 32 or ord(character) >= 127 for character in label):
        raise ExtractionError(f"invalid CSF label {label!r}{location}: labels must be printable ASCII")
    if label.strip().casefold() == INI_HEADER_SECTION.casefold():
        raise ExtractionError(f"CSF label {label!r}{location} conflicts with the INI header section")


def prepare_entries(entries: List[Entry]) -> List[Entry]:
    seen: dict = {}
    result: List[Entry] = []
    for entry in entries:
        validate_label(entry.label, entry.references)
        normalized = entry.label.casefold()
        previous = seen.get(normalized)
        if previous is not None:
            first_location = "; ".join(previous.references) or "unknown location"
            second_location = "; ".join(entry.references) or "unknown location"
            raise ExtractionError(
                f"duplicate CSF label {entry.label!r} (case-insensitive): "
                f"{first_location} has value {previous.value!r}, while "
                f"{second_location} has value {entry.value!r}"
            )
        seen[normalized] = entry
        result.append(entry)
    return result


def render_ini(entries: List[Entry]) -> str:
    lines = [
        f"[{INI_HEADER_SECTION}]",
        f"IniVersion={INI_VERSION}",
        f"CsfVersion={CSF_VERSION}",
        f"CsfLang={CSF_LANGUAGE}",
    ]
    text = "\n".join(lines) + "\n"

    for entry in entries:
        text += f"\n[{entry.label}]\n"
        value_lines = normalize_line_breaks(entry.value).split("\n")
        for index, value_line in enumerate(value_lines, 1):
            key = "Value" if index == 1 else f"ValueLine{index}"
            text += f"{key}={value_line}\n"

    return text


def main(argv: Optional[List[str]] = None) -> int:
    args = parse_args(argv)
    try:
        xgettext = find_xgettext(args.xgettext)
        sources = find_sources()
        with tempfile.TemporaryDirectory(prefix="spawner-csf-") as temp_dir:
            po_path = Path(temp_dir) / "strings.po"
            run_xgettext(xgettext, sources, po_path)
            entries = parse_po(po_path)

        entries = prepare_entries(entries)

        output = args.output
        if not output.is_absolute():
            output = Path.cwd() / output
        output.parent.mkdir(parents=True, exist_ok=True)
        with output.open("w", encoding="utf-8", newline="\n") as stream:
            stream.write(render_ini(entries))

        print(f"Extracted {len(entries)} CSF string(s) to {output}")
    except ExtractionError as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 1

    return 0


if __name__ == "__main__":
    raise SystemExit(main())

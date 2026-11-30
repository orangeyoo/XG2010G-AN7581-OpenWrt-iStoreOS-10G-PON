#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Minify the WIRO recovery page before bin2c embeds it into U-Boot.

Usage: minify-httpd-page.py <input.html> <output.html>

Deterministic, semantics-preserving transforms only (standard library
only, so builds stay reproducible):

* HTML: comments are dropped; whitespace runs between tags collapse
  (runs containing a newline are removed entirely, other runs shrink to
  one space). Text nodes themselves are never rewritten.
* CSS (inside <style>): comments are dropped, whitespace runs collapse
  to one space, and spaces adjacent to {};,:> are removed. Spaces around
  '+'/'-' (calc()) and inside values are preserved.
* JS (inside <script>): every line break is preserved (ASI-safe). Blank
  lines, /* */ comments and full-line // comments are dropped, and each
  remaining line is trimmed. No token is ever rewritten.
"""

import re
import sys


def html_min(text):
    text = re.sub(r"<!--.*?-->", "", text, flags=re.S)

    def collapse(match):
        ws = match.group(1)
        return "><" if "\n" in ws else "> <"

    return re.sub(r">([ \t\r\n\f]+)<", collapse, text)


def css_min(text):
    text = re.sub(r"/\*.*?\*/", "", text, flags=re.S)
    text = re.sub(r"[ \t\r\n\f]+", " ", text)
    text = re.sub(r" ?([{};,:>]) ?", r"\1", text)
    text = re.sub(r";}", "}", text)
    return text.strip()


def js_min(text):
    out = []
    in_block_comment = False
    for line in text.split("\n"):
        stripped = line.strip()
        if in_block_comment:
            if "*/" in stripped:
                in_block_comment = False
                stripped = stripped.split("*/", 1)[1].strip()
            else:
                continue
        if stripped.startswith("/*"):
            if "*/" in stripped:
                stripped = stripped.split("*/", 1)[1].strip()
            else:
                in_block_comment = True
                continue
        if stripped.startswith("//"):
            continue
        if stripped:
            out.append(stripped)
    return "\n".join(out)


def minify(text):
    pattern = re.compile(r"(<style[^>]*>)(.*?)(</style>)|(<script[^>]*>)(.*?)(</script>)", re.S)
    out = []
    pos = 0
    for match in pattern.finditer(text):
        out.append(html_min(text[pos : match.start()]))
        if match.group(1) is not None:
            out.append(match.group(1) + css_min(match.group(2)) + match.group(3))
        else:
            out.append(match.group(4) + js_min(match.group(5)) + match.group(6))
        pos = match.end()
    out.append(html_min(text[pos:]))
    return "".join(out)


def main():
    if len(sys.argv) != 3:
        sys.stderr.write("usage: minify-httpd-page.py <input.html> <output.html>\n")
        return 2
    with open(sys.argv[1], "r", encoding="utf-8") as handle:
        source = handle.read()
    result = minify(source)
    with open(sys.argv[2], "w", encoding="utf-8", newline="\n") as handle:
        handle.write(result)
    return 0


if __name__ == "__main__":
    sys.exit(main())

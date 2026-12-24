"""Ordinary Markdown fence and inline-link grammar shared by qualification tools."""

import re

FENCE = re.compile(r"^ {0,3}(\x60{3,}|~{3,})(.*)$")
LINK = re.compile(r"(?<!!)\[[^\]\n]+\]\(([^()\s<>]+)\)")


def markdown(source):
    """Return non-Mermaid fenced blocks and ordinary prose; reject open fences."""
    blocks, prose = [], []
    opening = None
    content = []
    for line in source.splitlines():
        match = FENCE.match(line)
        if opening is None:
            if match:
                opening = (match[1], match[2].strip())
                content = []
            else:
                prose.append(line)
        elif (match and match[1][0] == opening[0][0]
              and len(match[1]) >= len(opening[0]) and not match[2].strip()):
            if opening[1] != "mermaid":
                blocks.append((opening[1], tuple(content)))
            opening = None
        else:
            content.append(line)
    if opening is not None:
        raise ValueError("Unclosed Markdown fence")
    return blocks, "\n".join(prose)

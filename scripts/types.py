"""Writes docs/types.md from the comments in src/*.h: python scripts/types.py"""
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
GROUPS = [
    ("Shell", ["shell", "types", "ipc", "keys"]),
    ("Windows of the shell", ["window", "panel", "popup"]),
    ("Screens, windows and desktops", ["screens", "toplevels", "workspaces", "capture", "snapshot"]),
    ("Processes and files", ["io", "file"]),
    ("Windows", ["system", "apps", "icons", "tray", "notifications", "power"]),
    ("Sound and media", ["audio", "spectrum", "media"]),
    ("Network", ["network", "bluetooth"]),
    ("Data and looks", ["model", "colors", "qml"]),
]
NAMES = {
    "QString": "string", "QStringList": "list<string>", "QByteArray": "bytes", "qreal": "real", "qint64": "int", "QVariant": "var", "QVariantMap": "var",
    "QVariantList": "list<var>", "QColor": "color", "QUrl": "url", "QRect": "rect", "QRectF": "rect", "QPoint": "point", "QPointF": "point", "QSize": "size", "QSizeF": "size",
    "QObject": "QtObject", "QQmlComponent": "Component", "QQuickItem": "Item", "QJSValue": "var", "QQmlListProperty<QObject>": "list<QtObject>",
    "QDateTime": "date",
}


def type_name(cpp):
    cpp = re.sub(r"^const |[&*]", "", cpp.strip()).strip()
    if inner := re.fullmatch(r"(?:QList|QQmlListProperty)<(.+)>", cpp):
        return f"list<{type_name(inner[1])}>"
    if cpp.endswith(("::Enum", "::Flags")):
        cpp = cpp.rsplit("::", 1)[0]
        return NAMES.get(cpp, cpp[0].upper() + cpp[1:])
    return NAMES.get(cpp, ALIASES.get(cpp, cpp))


def arguments(text):
    out = []
    for part in re.split(r",\s*(?![^<]*>)", text):
        if not part.strip():
            continue
        given, _, default = part.partition("=")
        words = re.fullmatch(r"(.+?[\s&*])(\w+)", given.strip())
        kind, name = (words[1], words[2]) if words else (given, "")
        out.append(f"{name}{'?' if default else ''}: {type_name(kind)}" if name else type_name(kind))
    return ", ".join(out)


def blocks(source):
    """Each class or namespace at the top level, with the comment before it."""
    comment, lines, i = [], source.splitlines(), 0
    while i < len(lines):
        line = lines[i]
        if line.startswith("///"):
            comment.append(line[3:].strip())
        elif head := re.match(r"(class|namespace) (\w+)(?: : public (\w+))?[^;]*\{\s*$", line):
            end = next(n for n in range(i, len(lines)) if lines[n].startswith("}"))
            yield head[1], head[2], head[3], " ".join(comment), lines[i + 1:end]
            comment, i = [], end
        elif line.strip() and not line.startswith("template"):
            comment = []
        i += 1


ALIASES, TYPES = {}, {}
for file in sorted((ROOT / "src").glob("*.h")):
    for kind, name, base, comment, body in blocks(file.read_text(encoding="utf-8")):
        text = "\n".join(body)
        if not re.search(r"\bQML_(NAMED_)?ELEMENT|QML_VALUE_TYPE|QML_NAMED_ELEMENT|QML_ANONYMOUS", text):
            continue
        public = (re.search(r"QML_(?:NAMED_ELEMENT|VALUE_TYPE)\((\w+)\)", text) or [0, name])[1]
        ALIASES[name] = public
        TYPES[name] = dict(file=file.stem, kind=kind, name=public, base=base, comment=comment, body=body, text=text)


def describe(t):
    text, out = t["text"], []
    single = "QML_SINGLETON" in text
    made = re.search(r'QML_UNCREATABLE\("(.*?)"\)', text)
    out.append(f"### {t['name']}\n")
    facts = []
    if single:
        facts.append("Singleton.")
    if made and t["kind"] == "class" and made[1]:
        facts.append(made[1].rstrip(".") + ".")
    if t["base"] in TYPES:
        facts.append(f"Has everything of {TYPES[t['base']]['name']}.")
    if intro := " ".join(filter(None, [t["comment"], *facts])):
        out.append(intro + "\n")

    if t["kind"] == "namespace":
        for values in re.findall(r"enum \w+(?: : \w+)? \{(.*?)\}", text, re.S):
            values = re.sub(r"//.*", "", values)
            out.append(", ".join(f"`{t['name']}.{v.split('=')[0].strip()}`" for v in values.split(",") if v.strip()) + "\n")
        return "\n".join(out)

    for name, values in re.findall(r"enum (\w+)[^{;]*\{(.*?)\}", text, re.S):
        if f"Q_ENUM({name})" in text:
            out.append(f"{name}: " + ", ".join(f"`{t['name']}.{v.split('=')[0].strip()}`" for v in values.split(",") if v.strip()) + "\n")

    rows, comment, signals = [], [], False
    skip = {m + "Changed" for m in re.findall(r"Q_PROPERTY\([^)]*?[\s*&](\w+) (?:READ|MEMBER)", text)} | set(re.findall(r"NOTIFY (\w+)", text))
    for line in t["body"]:
        line = line.strip()
        if line.startswith("///"):
            comment.append(line[3:].strip())
            continue
        note = " ".join(comment)
        if p := re.match(r"Q_PROPERTY\((.+?[\s*&>])(\w+) (READ|MEMBER) (.*)\)", line):
            # Taken so that configurations of Quickshell load, without doing anything.
            if "unusedChanged" not in p[4] and (p[2] not in ("children", "data") or t["name"] == "StdioCollector"):
                fixed = p[3] == "READ" and " WRITE " not in p[4] or "CONSTANT" in p[4] or re.search(r"NOTIFY updated", p[4])
                rows.append((f"`{p[2]}`", f"`{type_name(p[1])}`" + (", read only" if fixed else ""), note))
        elif m := re.match(r"Q_INVOKABLE (.+?[\s*&])(\w+)\((.*?)\)(?: const)?\s*(?:[;{]|$)", line):
            result = type_name(m[1])
            rows.append((f"`{m[2]}({arguments(m[3])})`", "" if result == "void" else f"`{result}`", note))
        elif line.startswith("Q_SIGNALS"):
            signals = True
        elif re.match(r"(public|private|protected):", line):
            signals = False
        elif signals and (m := re.match(r"void (\w+)\((.*?)\);", line)) and m[1] not in skip and not (m[1].endswith("Changed") and not note):
            rows.append((f"`{m[1]}({arguments(m[2])})`", "signal", note))
        comment = []
    if rows:
        out.append("| Name | Type | |\n| --- | --- | --- |")
        out += ["| " + " | ".join(cell.replace("|", "\\|") for cell in row) + " |" for row in rows]
        out.append("")
    return "\n".join(out)


def described_qml(file):
    lines, notes, rows = file.read_text(encoding="utf-8").splitlines(), [], []
    intro = []
    for line in lines:
        s = line.strip()
        if s.startswith("//"):
            (rows and notes or notes).append(s[2:].strip())
        elif not rows and re.match(r"[A-Z]\w* \{", line):
            intro, notes = notes, []
        elif p := re.match(r"    (default |required |readonly )*property (alias|\S+) (\w+)(?:: (.*))?", line):
            kind = "" if p[2] == "alias" else f"`{p[2]}`"
            rows.append((f"`{p[3]}`", kind, " ".join(notes)))
            notes = []
        elif s:
            notes = []
    out = [f"### {file.stem}\n", " ".join(intro) + "\n" if intro else ""]
    if plain := [name for name, kind, note in rows if not kind and not note]:
        out.append("Has " + ", ".join(plain) + ".\n")
    if rows := [row for row in rows if row[1] or row[2]]:
        out.append("| Name | Type | |\n| --- | --- | --- |")
        out += ["| " + " | ".join(r) + " |" for r in rows]
        out.append("")
    return "\n".join(out)


page = ["# Types\n", "All of them come with `import Winshell`. Properties can be written unless it says otherwise.\n"]
for title, files in GROUPS:
    page.append(f"## {title}\n")
    for stem in files:
        if stem == "qml":
            page += [described_qml(f) for f in sorted((ROOT / "src/qml").glob("*.qml")) if f.stem not in ("Notice", "Welcome")]
        page += [describe(t) for t in TYPES.values() if t["file"] == stem]
missing = {t["file"] for t in TYPES.values()} - {f for _, files in GROUPS for f in files}
assert not missing, f"Not in a group: {missing}"
(ROOT / "docs/types.md").write_text(re.sub(r"\n{3,}", "\n\n", "\n".join(page)).strip() + "\n", encoding="utf-8", newline="\n")
print(len(TYPES), "types")

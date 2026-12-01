"""Store distribution notices in the ZIP comment, outside the game's file tree."""
import sys
from pathlib import Path
from zipfile import ZipFile


def write_notices(archive):
    root = Path(__file__).resolve().parents[1]
    common = root / "lib/commonlibsf"
    projects = [
        ("OSF Settings", root / "LICENSE", root / "EXCEPTIONS"),
        ("CommonLibSF", common / "COPYING", common / "EXCEPTIONS"),
        ("CommonLibShared", common / "lib/commonlib-shared/LICENSE", common / "lib/commonlib-shared/EXCEPTIONS"),
    ]
    sections = []
    for heading, index in (("License", 1), ("Exceptions", 2)):
        texts = {}
        for project in projects:
            text = project[index].read_text(encoding="utf-8").strip()
            # Upstream copies of the GPL differ in whitespace.
            names, _ = texts.setdefault(tuple(text.split()), ([], text))
            names.append(project[0])
        for names, text in texts.values():
            sections.append(f"{heading} for {', '.join(names)}\n\n{text}")
    comment = "\n\n".join(sections).encode("utf-8")
    if len(comment) > 65535:
        raise ValueError("Notices exceed the ZIP comment limit")
    with ZipFile(archive, "a") as package:
        package.comment = comment
    with ZipFile(archive) as package:
        if package.comment != comment:
            raise ValueError("ZIP notice verification failed")


if __name__ == "__main__":
    write_notices(sys.argv[1])

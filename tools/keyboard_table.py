"""Read the native keyboard-name table without launching Starfield."""

import mmap


def extract_keyboard_table(executable, destination):
    prefix = "Backspace\t0x08\t8\nTab\t0x09\t9\n".encode("utf-16-le")
    with executable.open("rb") as stream, mmap.mmap(stream.fileno(), 0, access=mmap.ACCESS_READ) as game:
        start = game.find(prefix)
        if start < 0 or start % 2 or game.find(prefix, start + 1) >= 0:
            raise ValueError(f"Cannot uniquely locate Starfield's keyboard-name table: {executable}")
        end = start
        while end + 2 <= len(game) and game[end:end + 2] != b"\0\0":
            end += 2
        if end + 2 > len(game):
            raise ValueError("Unterminated Starfield keyboard-name table")
        destination.write_bytes(game[start:end])

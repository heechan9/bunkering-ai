"""Check that a closed stdout pipe returns the documented I/O error."""
import os
import subprocess
import sys


def main():
    read_fd, write_fd = os.pipe()
    os.close(read_fd)  # Close before spawning so JSON cannot race a pipe reader.
    try:
        result = subprocess.run(
            [sys.argv[1], "20,40", "19,41"],
            stdout=write_fd,
            stderr=subprocess.PIPE,
            check=False,
            timeout=5,
        )
    finally:
        os.close(write_fd)

    if result.returncode != 74 or b"cannot write JSON to stdout" not in result.stderr:
        raise SystemExit(f"Expected I/O error 74; got {result.returncode}: {result.stderr!r}")


if __name__ == "__main__":
    main()

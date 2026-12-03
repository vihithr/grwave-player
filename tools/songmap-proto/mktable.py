import io
import sys

sys.stdout = io.open("out/table.md", "w", encoding="utf-8", newline="\n")
exec(open("table.py", encoding="utf-8").read())

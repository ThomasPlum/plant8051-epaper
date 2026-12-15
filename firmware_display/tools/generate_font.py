"""Build the text tables offline. Extra CLI arguments go to generate_digits.ps1."""
from pathlib import Path
import re
import subprocess
import sys

TOOLS = Path(__file__).resolve().parent
source = (TOOLS.parent / "src/display_view.cpp").read_text(encoding="utf-8")
source = re.sub(r"^\s*#include[^\n]*|//[^\n]*", "", source, flags=re.MULTILINE)
messages = "刷卡成功權限不足正在澆水，詳情請看 LCD"
chars = set("0123456789?時:分" + messages)
for literal in re.findall(r'"([^"\n]*)"', source):
    # Ignore icon rows and printf conversions. Their visible output is covered
    # by display literals, the decimal digits, and the UTF-8 fallback above.
    if set(literal) <= {"#", " "}:
        continue
    chars.update(re.sub(r"%[0-9.]*(?:l)?[us]", "", literal))

# Alert screens draw every reason, including the unknown-code fallback, at 2x.
reason_labels = source.split("const char *reasonLabel(", 1)[1].split("const char *sourceLabel(", 1)[0]
large = set(messages + "# 確認保存等待主控資料0123456789:-")
large.update("".join(re.findall(r'"([^"\n]*)"', reason_labels)))


def generate_tables(*options):
    subprocess.run(["powershell.exe", "-NoProfile", "-ExecutionPolicy", "Bypass",
                    "-File", str(TOOLS / "generate_digits.ps1"), *options], check=True)


def generate_text(*options, extra_chars="", fallback=""):
    fallback_option = ["-SmallFallback", fallback] if fallback else []
    generate_tables("-TextCharacters", "".join(sorted(chars.union(extra_chars))),
                    "-LargeCharacters", "".join(sorted(large)), *fallback_option, *options)


if __name__ == "__main__":
    generate_text(*sys.argv[1:])

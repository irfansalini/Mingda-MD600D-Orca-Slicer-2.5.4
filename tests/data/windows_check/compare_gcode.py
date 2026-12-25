"""Compare the G-code of the Windows build with the reference sliced by the Linux build.

usage: compare_gcode.py reference.gcode.gz result.gcode
"""
import difflib
import gzip
import re
import sys


def load(path):
    opener = gzip.open if path.endswith(".gz") else open
    with opener(path, "rt", encoding="utf-8", errors="replace") as f:
        text = f.read()
    settings = dict(re.findall(r"^; (\w+) = ?(.*)$", text, re.M))
    # Commands without comments: the comments hold the date and the settings.
    lines = [line.split(";")[0].strip() for line in text.splitlines()]
    return [line for line in lines if line], settings


def words(line):
    result = []
    for word in line.split():
        try:
            result.append((word[0], float(word[1:])))
        except ValueError:
            result.append((word, None))
    return result


def same(a, b):
    a, b = words(a), words(b)
    return len(a) == len(b) and all(
        x[0] == y[0] and (x[1] is None) == (y[1] is None) and (x[1] is None or abs(x[1] - y[1]) <= 0.0021)
        for x, y in zip(a, b))


ref, ref_settings = load(sys.argv[1])
new, new_settings = load(sys.argv[2])
progress = [sum(line.startswith("M73") for line in lines) for lines in (ref, new)]
# M73 only sets the shown progress. Its place depends on the last digits of the time estimate.
ref = [line for line in ref if not line.startswith("M73")]
new = [line for line in new if not line.startswith("M73")]
other = [k for k in ref_settings if new_settings.get(k) != ref_settings[k]]
print(f"settings: reference {len(ref_settings)}, different {len(other)}")
for key in other[:20]:
    print(f"  {key}: {ref_settings[key][:80]} | {str(new_settings.get(key))[:80]}")
print(f"commands: reference {len(ref)}, result {len(new)}, progress lines {progress}")
exact = sum(a == b for a, b in zip(ref, new))
different = [(i, a, b) for i, (a, b) in enumerate(zip(ref, new)) if not same(a, b)]
print(f"identical {exact}, beyond rounding {len(different)}")
if different or len(ref) != len(new):
    for line in list(difflib.unified_diff(ref, new, lineterm="", n=2))[:60]:
        print("  " + line)
    sys.exit(1)

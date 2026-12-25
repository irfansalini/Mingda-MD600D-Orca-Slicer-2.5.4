"""Compare the G-code of the Windows build with the reference sliced by the Linux build.

usage: compare_gcode.py reference.gcode.gz result.gcode

The two may print the lines of a layer in another order or direction, because sorting and rounding
differ between compilers. What is printed, how much is extruded, the speeds and all other commands
have to match.
"""
import collections
import gzip
import re
import sys


def load(path):
    opener = gzip.open if path.endswith(".gz") else open
    with opener(path, "rt", encoding="utf-8", errors="replace") as f:
        text = f.read()
    settings = dict(re.findall(r"^; (\w+) = ?(.*)$", text, re.M))
    layers, commands = [], collections.Counter()
    x = y = speed = 0.0
    feature = ""
    layer = None
    for line in text.splitlines():
        if line == ";LAYER_CHANGE":
            layer = {"extruded": collections.Counter(), "length": collections.Counter(), "speed": {}, "travel": 0.0}
            layers.append(layer)
        elif line.startswith(";TYPE:"):
            feature = line[6:]
        code = line.split(";")[0].strip()
        if not code:
            continue
        if not re.match(r"G[01] ", code):
            if not code.startswith("M73"):  # only the shown progress
                commands[code] += 1
            continue
        words = {w[0]: float(w[1:]) for w in code.split()[1:]}
        speed = words.get("F", speed)
        nx, ny, e = words.get("X", x), words.get("Y", y), words.get("E", 0.0)
        distance = ((nx - x) ** 2 + (ny - y) ** 2) ** 0.5
        if layer is not None:
            if e > 0 and distance > 0:
                layer["extruded"][feature] += e
                layer["length"][feature] += distance
                low, high = layer["speed"].get(feature, (speed, speed))
                layer["speed"][feature] = (min(low, speed), max(high, speed))
            elif e == 0:
                layer["travel"] += distance
        x, y = nx, ny
    return settings, layers, commands


def total(layers, key):
    result = collections.Counter()
    for layer in layers:
        result.update(layer[key])
    return result


failed = False
(ref_settings, ref, ref_commands), (new_settings, new, new_commands) = load(sys.argv[1]), load(sys.argv[2])
other = [k for k in ref_settings if new_settings.get(k) != ref_settings[k]]
print(f"settings: {len(ref_settings)}, different {len(other)}")
for key in other[:20]:
    failed = True
    print(f"  {key}: {ref_settings[key][:80]} | {str(new_settings.get(key))[:80]}")

print(f"layers: {len(ref)} | {len(new)}")
failed |= len(ref) != len(new)
for key, unit in (("extruded", "mm of filament"), ("length", "mm of lines")):
    a, b = total(ref, key), total(new, key)
    for feature in sorted(set(a) | set(b)):
        change = abs(a[feature] - b[feature]) / max(a[feature], b[feature])
        print(f"  {feature}: {a[feature]:.2f} | {b[feature]:.2f} {unit} ({change:.2%})")
        failed |= change > 0.005
worst = max(abs(sum(a["extruded"].values()) / sum(b["extruded"].values()) - 1) for a, b in zip(ref, new))
print(f"largest difference of the filament of a layer: {worst:.2%}")
failed |= worst > 0.01

ranges = [{}, {}]
for layers, result in zip((ref, new), ranges):
    for layer in layers:
        for feature, (low, high) in layer["speed"].items():
            l, h = result.get(feature, (low, high))
            result[feature] = (min(l, low), max(h, high))
for feature in sorted(ranges[0]):
    a, b = ranges[0][feature], ranges[1].get(feature, (0, 0))
    print(f"  {feature}: {a[0] / 60:.0f}-{a[1] / 60:.0f} | {b[0] / 60:.0f}-{b[1] / 60:.0f} mm/s")
    failed |= b[1] > a[1] * 1.1
print(f"travel: {sum(l['travel'] for l in ref):.0f} | {sum(l['travel'] for l in new):.0f} mm")

for command in sorted(set(ref_commands) | set(new_commands)):
    a, b = ref_commands[command], new_commands[command]
    if a != b:
        print(f"  count {a} | {b}: {command[:100]}")
        # Only the number of acceleration changes may depend on the order of the lines.
        failed |= a == 0 or b == 0 or not command.startswith("SET_VELOCITY_LIMIT")
print("FAILED" if failed else "OK")
sys.exit(failed)

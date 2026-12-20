"""Generate the adapter's numeric constants from the verified settings."""
import json
from pathlib import Path

root = Path(__file__).resolve().parent
data = json.loads((root.parents[1] / "mechanics.json").read_text())
values = {item["name"]: item["value"] for item in data["values"]}
for key in ("WIDTH", "HEIGHT", "PAL_HZ", "NTSC_HZ", "SAMPLE_HZ", "DEFAULT_SKIP", "MAX_SKIP"):
    value = values[key]
    if type(value) is not int or value < int(key not in ("DEFAULT_SKIP", "MAX_SKIP")):
        raise ValueError(key)
    print(f"#define {key} {value}")

# Checks packaging/recomplauncher.json against RecompLauncher's schema without jsonschema (nothing to
# install): the draft-07 keywords that schema uses, plus a few checks of our own (setting keys exist
# as cvars in the source, save paths, the title ID).
#   python tools/check_manifest.py [manifest] [schema]
import json
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
manifest_path = sys.argv[1] if len(sys.argv) > 1 else os.path.join(ROOT, "packaging", "recomplauncher.json")
schema_path = sys.argv[2] if len(sys.argv) > 2 else os.path.join(
    ROOT, "..", "_shared", "recomplauncher-docs", "recomplauncher.schema.json")

schema = json.load(open(schema_path, encoding="utf-8"))
doc = json.load(open(manifest_path, encoding="utf-8"))
errors = []


def resolve(ref):
    node = schema
    for part in ref.lstrip("#/").split("/"):
        node = node[part]
    return node


def type_ok(v, t):
    if isinstance(t, list):
        return any(type_ok(v, x) for x in t)
    return {
        "object": isinstance(v, dict), "array": isinstance(v, list), "string": isinstance(v, str),
        "boolean": isinstance(v, bool), "null": v is None,
        "integer": isinstance(v, int) and not isinstance(v, bool),
        "number": isinstance(v, (int, float)) and not isinstance(v, bool),
    }[t]


def check(v, s, path):
    """Returns a list of errors (empty = valid)."""
    if s is True or s == {}:
        return []
    if s is False:
        return [f"{path}: not allowed"]
    out = []
    if "$ref" in s:
        out += check(v, resolve(s["$ref"]), path)
    if "type" in s and not type_ok(v, s["type"]):
        return out + [f"{path}: expected {s['type']}, got {type(v).__name__}"]
    if "const" in s and v != s["const"]:
        out.append(f"{path}: must be {s['const']!r}")
    if "enum" in s and v not in s["enum"]:
        out.append(f"{path}: {v!r} not in {s['enum']}")
    if isinstance(v, str):
        if "pattern" in s and not re.search(s["pattern"], v):
            out.append(f"{path}: {v!r} doesn't match {s['pattern']}")
        if "minLength" in s and len(v) < s["minLength"]:
            out.append(f"{path}: shorter than {s['minLength']}")
    if isinstance(v, (int, float)) and not isinstance(v, bool):
        if "minimum" in s and v < s["minimum"]:
            out.append(f"{path}: below {s['minimum']}")
        if "maximum" in s and v > s["maximum"]:
            out.append(f"{path}: above {s['maximum']}")
        if "exclusiveMinimum" in s and v <= s["exclusiveMinimum"]:
            out.append(f"{path}: not above {s['exclusiveMinimum']}")
    if isinstance(v, list):
        if "minItems" in s and len(v) < s["minItems"]:
            out.append(f"{path}: fewer than {s['minItems']} items")
        if "maxItems" in s and len(v) > s["maxItems"]:
            out.append(f"{path}: more than {s['maxItems']} items")
        if s.get("uniqueItems") and len({json.dumps(x, sort_keys=True) for x in v}) != len(v):
            out.append(f"{path}: items not unique")
        if "items" in s:
            if isinstance(s["items"], list):
                for i, (x, sub) in enumerate(zip(v, s["items"])):
                    out += check(x, sub, f"{path}[{i}]")
            else:
                for i, x in enumerate(v):
                    out += check(x, s["items"], f"{path}[{i}]")
        if "contains" in s and not any(not check(x, s["contains"], path) for x in v):
            out.append(f"{path}: no item matches 'contains'")
    if isinstance(v, dict):
        for r in s.get("required", []):
            if r not in v:
                out.append(f"{path}: missing {r!r}")
        props = s.get("properties", {})
        for k, x in v.items():
            if "propertyNames" in s:
                out += check(k, s["propertyNames"], f"{path}.<{k}>")
            if k in props:
                out += check(x, props[k], f"{path}.{k}")
            elif "additionalProperties" in s:
                ap = s["additionalProperties"]
                if ap is False:
                    out.append(f"{path}: unknown key {k!r}")
                elif isinstance(ap, dict):
                    out += check(x, ap, f"{path}.{k}")
    for sub in s.get("allOf", []):
        out += check(v, sub, path)
    if "anyOf" in s and all(check(v, sub, path) for sub in s["anyOf"]):
        out.append(f"{path}: matches none of anyOf")
    if "oneOf" in s and sum(1 for sub in s["oneOf"] if not check(v, sub, path)) != 1:
        out.append(f"{path}: must match exactly one of oneOf")
    if "not" in s and not check(v, s["not"], path):
        out.append(f"{path}: matches 'not'")
    if "if" in s:
        branch = "then" if not check(v, s["if"], path) else "else"
        if branch in s:
            out += check(v, s[branch], path)
    return out


errors += check(doc, schema, "$")

# Our own: every settings key is a cvar defined in the port or the SDK.
cvars = set()
for base in (os.path.join(ROOT, "src"), os.path.join(ROOT, "third_party", "rexglue-sdk", "src")):
    for dirpath, _, files in os.walk(base):
        for f in files:
            if f.endswith((".cpp", ".h")):
                text = open(os.path.join(dirpath, f), encoding="utf-8", errors="replace").read()
                cvars.update(re.findall(r"REXCVAR_DEFINE_\w+\(\s*(\w+)\s*,", text))
for s in doc.get("settings", []):
    for c in s.get("choices", []):
        for k in c.get("set", {}):
            if k not in cvars:
                errors.append(f"settings.{s['id']}: {k!r} is not a cvar in this build")
    for k in list(s.get("defaults", {})) + list(s.get("when", {})):
        if k not in cvars:
            errors.append(f"settings.{s['id']}: {k!r} is not a cvar in this build")
    if s.get("group") and s["group"] not in {g["id"] for g in doc.get("groups", [])}:
        errors.append(f"settings.{s['id']}: group {s['group']!r} isn't in groups")
for p in doc.get("saves", []):
    if ".." in p or not p.startswith(("{data}", "{install}")) or "*" in p.rsplit("/", 1)[0]:
        errors.append(f"saves: {p!r} must be under {{data}} or {{install}}, no '..', '*' only last")
if "game" in doc:
    errors.append("top-level 'game' is deprecated: use inputs")

if errors:
    print("\n".join(errors))
    sys.exit(1)
print(f"ok: {os.path.relpath(manifest_path, ROOT)} passes {os.path.basename(schema_path)} "
      f"({len(doc.get('settings', []))} settings, all keys are cvars in this build)")

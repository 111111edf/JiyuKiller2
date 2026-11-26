import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
WORK = os.path.join(HERE, "json_verify_work")
failures = 0


def check(name, condition, detail=""):
    global failures
    if not condition:
        failures += 1
        print("FAIL", name, detail)


def load(name, encoding="utf-8"):
    path = os.path.join(WORK, name)
    with open(path, "r", encoding=encoding) as handle:
        return json.load(handle)


def main():
    all_types = load("all_types.json")
    check("all_types null", all_types["null"] is None)
    check("all_types true", all_types["bool_true"] is True)
    check("all_types false", all_types["bool_false"] is False)
    check("all_types int", all_types["int"] == -42)
    check("all_types int min", all_types["int_min"] == -(2**63))
    check("all_types uint", all_types["uint"] == 2**64 - 1)
    check("all_types float", all_types["float"] == 1.25)
    check(
        "all_types string",
        all_types["string"] == "text 中文 😀 \n",
    )
    check("all_types array", all_types["array"][:4] == [1, False, None, "x"])
    check("all_types array object", all_types["array"][4] == {"k": "v"})
    check(
        "all_types object",
        all_types["object"] == {"a": 1, "b": [True, False], "empty": {}},
    )
    check(
        "all_types key order",
        list(all_types.keys())
        == [
            "null",
            "bool_true",
            "bool_false",
            "int",
            "int_min",
            "uint",
            "float",
            "string",
            "array",
            "object",
        ],
    )

    unicode = load("中文.json")
    check(
        "unicode title",
        unicode["title"] == "测试",
    )
    check("unicode count", unicode["count"] == 3)
    check("unicode items", unicode["items"] == ["一", "二"])
    check(
        "unicode key order",
        list(unicode.keys()) == ["title", "count", "items"],
    )

    with open(os.path.join(WORK, "compact.json"), "rb") as handle:
        compact = handle.read()
    check("compact no trailing newline", not compact.endswith(b"\n"))
    check("compact no newline", b"\n" not in compact)

    with open(os.path.join(WORK, "ascii.json"), "rb") as handle:
        ascii_data = handle.read()
    check("ascii is ascii", all(byte < 0x80 for byte in ascii_data))
    check("ascii escaped", b"\\u6d4b" in ascii_data)
    check("ascii parse", json.loads(ascii_data.decode("ascii"))["count"] == 3)

    bom = load("bom.json", encoding="utf-8-sig")
    check("bom equals", bom == unicode)

    if failures == 0:
        print("ALL JSON CROSS-CHECKS PASSED")
        return 0
    print(f"{failures} JSON CROSS-CHECK(S) FAILED")
    return 1


if __name__ == "__main__":
    sys.exit(main())

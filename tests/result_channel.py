"""Capture exactly the printed values from Hajimu, not only one console transport.

Old Windows CLI runners sometimes exit 0 and generate valid files while their
captured stdout pipe is empty. Every test still requires a new result document;
a nonempty console transcript must agree exactly with it.
"""
import json
import os
import re
import subprocess
import uuid
from pathlib import Path


def observe_lines(exe, script, code, work, timeout):
    """Return display lines independently of the MSYS2/Win32 stdout bridge."""
    work = Path(work)
    receipt = work / ("result-" + uuid.uuid4().hex + ".json")
    # Tests exclusively print whole values at the start of lines. Preserve the
    # call and record its value before printing; calls with side effects run once.
    instrumented, count = re.subn(r"(?m)^(\s*)(表示|print)\(", r"\1test_record(", code)
    if count == 0 or receipt.exists():
        raise AssertionError("test must record new native results")
    prelude = '''var test_lines=[]
function test_record(value):
    push(test_lines,to_string(value))
    print(value)
end
'''
    script.write_text(prelude + instrumented + '\nwrite_file(' +
                      json.dumps(receipt.name) + ',json_encode(test_lines))\n',
                      encoding="utf-8")
    result = subprocess.run([exe, script], cwd=work, capture_output=True,
                            encoding="utf-8", timeout=timeout)
    if result.returncode != 0 or not receipt.is_file():
        raise AssertionError(("native test did not finish", result.returncode,
                              result.stdout, result.stderr))
    lines = json.loads(receipt.read_text(encoding="utf-8"))
    if (type(lines) is not list or len(lines) != count or
            any(type(v) is not str for v in lines)):
        raise AssertionError("missing native display records")
    console = result.stdout.splitlines()
    if console != lines:
        if os.name != "nt" or console:
            raise AssertionError(("console/result mismatch", console, lines))
        print("Windows: empty console pipe; all values read from new runtime result file",
              flush=True)
    return lines

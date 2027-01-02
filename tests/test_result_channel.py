"""Check that the Windows console workaround never substitutes fake results."""
import json
import subprocess
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch
from types import SimpleNamespace
from result_channel import observe_lines


class ResultTests(unittest.TestCase):
    def check(self, console, payload, rc=0, permitted=False):
        with tempfile.TemporaryDirectory() as folder:
            directory=Path(folder)
            script=directory/"example.jp"
            def invoke(*args,**kwargs):
                if payload is not None:
                    # Extract the new filename chosen by the instrumenter. It
                    # must not exist yet, otherwise old output could be reused.
                    text=script.read_text(encoding="utf-8")
                    dest=json.loads(text.split('write_file(')[-1].split(',')[0])
                    p=directory/dest
                    assert not p.exists()
                    p.write_text(json.dumps(payload),encoding="utf-8")
                return subprocess.CompletedProcess(args[0],rc,console,"")
            with patch("result_channel.subprocess.run",side_effect=invoke):
                # Only simulates the Windows empty-console bridge; the actual
                # PDF test invokes a real runtime and never mocks its results.
                if permitted:
                    with patch("result_channel.os",SimpleNamespace(name="nt")):
                        return observe_lines("runtime",script,"print(true)\nprint(false)",directory,1)
                return observe_lines("runtime",script,"print(true)\nprint(false)",directory,1)

    def test_native_results(self):
        # Fake process output is used only for testing the channel checker.
        self.assertEqual(self.check("真\n偽\n",["真","偽"]),["真","偽"])
        self.assertEqual(self.check("",["真","偽"],permitted=True),["真","偽"])
        for stdout,result,status in [
            ("x\n",["真","偽"],0),("",None,0),("",["真"],0),
            ("",["真",False],0),("",["真","偽"],1),
        ]:
            with self.subTest(stdout=stdout,result=result,status=status):
                with self.assertRaises(AssertionError):
                    self.check(stdout,result,status,permitted=True)


if __name__=="__main__":unittest.main()

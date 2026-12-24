"""Check byte-exact, deterministic embedding; use only a synthetic directory."""
from pathlib import Path
import subprocess
import sys
import tempfile

source, compiler = sys.argv[1:]
with tempfile.TemporaryDirectory(prefix="studium-embedding-") as d:
    root = Path(d)
    for part in ("templates", "editors", "shell"):
        (root / part).mkdir()
    path = 'templates/ficha "á" \n \\.org'
    content = b'fim )STUDIUM~"\x00\xff\n'
    (root / path).write_bytes(content)
    out = root / "generated"
    cmd = ["sh", str(Path(source) / "tools/embed.sh"), d, str(out)]
    subprocess.run(cmd, check=True)
    first = (out / "embedded.cpp").read_bytes()
    subprocess.run(cmd, check=True)
    assert first == (out / "embedded.cpp").read_bytes()
    # Compare exact bytes, not just syntactic validity.
    def lit(s):
        return '"' + ''.join("\\%03o" % b for b in s) + '"'
    key = path.encode()
    probe = root / "check.cpp"
    probe.write_text(
        '#include "embedded.hpp"\n'
        'int main(){return studium::embedded::find(std::string_view('
        f'{lit(key)}, {len(key)})) == std::string_view({lit(content)}, {len(content)}) ? 0 : 1;}}\n'
    )
    subprocess.run([compiler, "-std=c++20", "-I", str(out), str(probe),
                    str(out / "embedded.cpp"), "-o", str(root / "check")], check=True)
    subprocess.run([str(root / "check")], check=True)
    # A symlink in resources must abort before replacing the valid output.
    (root / "templates" / "link").symlink_to(root / path)
    failed = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    assert failed.returncode != 0 and first == (out / "embedded.cpp").read_bytes()

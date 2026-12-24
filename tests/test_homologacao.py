"""Integration smoke test with a real Studium executable and private synthetic files."""
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile


def run(*args, succeeds=True):
    p = subprocess.run([sys.executable, script, *map(str, args)], text=True,
                       stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=90)
    if (p.returncode == 0) != succeeds:
        raise AssertionError(p.stdout)
    return p.stdout


script, exe = sys.argv[1:]
with tempfile.TemporaryDirectory(prefix="studium-campo-teste-") as tmp:
    base = Path(tmp)
    fake = base / "falsa"
    fake.mkdir()
    # Do not rely on a machine's real HOME. A sentinel records accidental access.
    sentinel = base / "pessoal/Studium"
    sentinel.mkdir(parents=True)
    (sentinel / "intacto").write_text("pesquisa particular", encoding="utf-8")
    os.environ["HOME"] = str(sentinel.parent)
    os.environ["STUDIUM_HOME"] = str(sentinel)
    execution = base / "execucao"
    run("relatorio", "--execucao", fake, succeeds=False)
    run("preparar", "--binario", exe, "--saida", execution)
    run("preparar", "--binario", exe, "--saida", execution, succeeds=False)
    state = json.loads((execution / "estado.json").read_text(encoding="utf-8"))
    assert not state["casos"]
    base_data = json.loads((execution / "base.json").read_text(encoding="utf-8"))
    assert ".studium/origem.json" in base_data["pesquisa"]
    assert any("Fontes/" in p for p in base_data["pesquisa"])
    assert any("nota-campo.org" in p for p in base_data["pesquisa"])
    run("migracao", "--execucao", execution, "--binario", exe)
    run("snapshot", "--execucao", execution, "antes")
    run("snapshot", "--execucao", execution, "depois")
    run("snapshot", "--execucao", execution, "antes", succeeds=False)
    run("escala", "--execucao", execution, "--quantidades", 100, "--amostras", 2)
    run("registrar", "--execucao", execution, "--caso", "terminal", "--resultado", "reprovado",
        "--observacao", "teste de relatório")
    run("relatorio", "--execucao", execution)
    report = (execution / "RELATORIO.md").read_text(encoding="utf-8")
    assert "reprovado" in report and "pendente" in report
    manuscript = execution / "casa/Studium/Proiecta/campo/Scriptorium/capitulo-campo.org"
    manuscript.write_text("Alteração de teste", encoding="utf-8")
    run("snapshot", "--execucao", execution, "depois", succeeds=False)
    run("migracao", "--execucao", execution, "--binario", exe, succeeds=False)
    assert (sentinel / "intacto").read_text(encoding="utf-8") == "pesquisa particular"
    assert len(list(sentinel.iterdir())) == 1
    (execution / "casa/atalho").symlink_to(sentinel, target_is_directory=True)
    run("relatorio", "--execucao", execution, succeeds=False)
print("Roteiro: isolamento, backup, migração de mesma versão, escala, relatório e divergências OK")

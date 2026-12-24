#!/usr/bin/env python3
"""Homologação local: usa exclusivamente uma casa sintética criada pelo próprio roteiro."""
import argparse
import datetime
import hashlib
import json
import math
import os
from pathlib import Path
import shutil
import signal
import statistics
import subprocess
import sys
import tempfile
import time

CASOS = {
    "terminal": "Cinnamon: dimensões, redimensionamento, F1/F3 e cancelamento",
    "emacs": "Emacs interativo: posição, edição e versão",
    "vim": "Vim interativo: posição, edição e versão",
    "nvim": "Neovim interativo: posição, edição e versão",
    "acessibilidade": "Leitor de tela, ASCII, NO_COLOR e estados vazios",
    "fat": "Conflitos em FAT/exFAT real",
    "disco-cheio": "ENOSPC real em volume descartável",
    "recuperacao": "Interrupção e recuperação de operação",
    "escala": "Escala: tempo p95, RSS e orçamento de draw",
    "vm-instalacao": "Instalação Debian no Mint limpo",
    "vm-atualizacao": "Atualização de pacote 0.19 (não apenas migração)",
    "vm-remocao": "Remoção Debian preservando pesquisa",
    "matriz": "Revisão P0/P1 e requisitos restantes da matriz",
}
MARKER = "studium-homologacao-1"


def json_write(path, value):
    fd, name = tempfile.mkstemp(prefix=".estado-", dir=path.parent)
    try:
        with os.fdopen(fd, "w", encoding="utf-8") as f:
            json.dump(value, f, ensure_ascii=False, indent=2)
            f.write("\n")
            f.flush()
            os.fsync(f.fileno())
        os.replace(name, path)
    finally:
        if os.path.exists(name):
            os.unlink(name)


def digest(path):
    with path.open("rb") as f:
        h = hashlib.sha256()
        for block in iter(lambda: f.read(1024 * 1024), b""):
            h.update(block)
        return h.hexdigest()


def timestamp():
    return datetime.datetime.now().astimezone().isoformat(timespec="seconds")


def binary(value):
    p = Path(shutil.which(value) or value).expanduser().resolve()
    if not p.is_file() or not os.access(p, os.X_OK):
        raise ValueError(f"Binário indisponível: {p}")
    return p


def environment(home, editor=None, no_color=False):
    env = {k: v for k, v in os.environ.items()
           if not k.startswith(("STUDIUM_", "GIT_", "XDG_"))
           and k not in ("SSH_AUTH_SOCK", "EDITOR", "VISUAL", "NO_COLOR", "VIMINIT", "EXINIT")}
    env.update(HOME=str(home), GIT_CONFIG_GLOBAL="/dev/null", GIT_CONFIG_SYSTEM="/dev/null",
               GIT_CONFIG_NOSYSTEM="1", STUDIUM_SSH=str(home / "ssh"))
    for key, sub in (("CONFIG", "config"), ("DATA", "data"), ("STATE", "state"), ("CACHE", "cache")):
        env[f"XDG_{key}_HOME"] = str(home / sub)
    env["XDG_RUNTIME_DIR"] = str(home / "runtime")
    (home / "runtime").mkdir(mode=0o700, exist_ok=True)
    if editor:
        env["STUDIUM_EDITOR"] = editor
    if no_color:
        env["NO_COLOR"] = "1"
    return env


def call(exe, home, args, log, expected=None):
    command = [str(exe), "--root", str(home / "Studium"), *args]
    proc = subprocess.run(command, env=environment(home, "true"), stdout=subprocess.PIPE,
                          stderr=subprocess.STDOUT, text=True, errors="replace", timeout=180)
    with log.open("a", encoding="utf-8") as out:
        out.write(f"\n$ {args!r}\n{proc.stdout}\nexit={proc.returncode}\n")
    if proc.returncode or (expected and expected not in proc.stdout):
        raise RuntimeError(f"Falha em {args!r}; veja {log}.")
    return proc.stdout


def setup(exe, home, log, large=False):
    home.mkdir(mode=0o700)
    source = home / "fonte-campo.txt"
    source.write_text("Fonte sintética, sem dados pessoais.\n", encoding="utf-8")
    if large:
        with source.open("ab") as f:
            for _ in range(8):
                f.write(b"x" * (1024 * 1024))
    for cmd in (
        ["iniciar", "--autor", "Pessoa de homologação"],
        ["projeto", "novo", "Pesquisa sintética", "--id", "campo"],
        ["referencia", "nova", "Fonte sintética", "--chave", "fontecampo", "--autor",
         "Pessoa de homologação", "--data", "2024", "--arquivo", str(source), "-p", "campo"],
        ["notae", "nova", "Nota de homologação", "--id", "nota-campo", "--texto",
         "marcador-nota-campo", "--referencia", "fontecampo", "-p", "campo"],
        ["scriptorium", "nova", "Capítulo de homologação", "--id", "capitulo-campo",
         "--formato", "capitulo", "-p", "campo"],
        ["agenda", "nova", "Reunião sintética", "2030-04-15", "--reuniao", "-p", "campo"],
    ):
        call(exe, home, cmd, log)
    manuscript = home / "Studium/Proiecta/campo/Scriptorium/capitulo-campo.org"
    with manuscript.open("a", encoding="utf-8") as f:
        f.write("\nTexto sintético para conferência e exportação @fontecampo.\n")
    call(exe, home, ["versao", "registra", "Homologação: dados sintéticos", "-p", "campo"], log)


def tree_snapshot(root):
    """Inclui todos os arquivos regulares, inclusive estado e histórico Git."""
    result = {}
    if not root.is_dir() or root.is_symlink():
        raise ValueError(f"Raiz ausente ou simbólica: {root}")
    for current, dirs, names in os.walk(root, followlinks=False):
        directory = Path(current)
        for name in dirs + names:
            p = directory / name
            if p.is_symlink():
                raise ValueError(f"Vínculo simbólico fora do contrato sintético: {p}")
        for name in names:
            p = directory / name
            rel = p.relative_to(root)
            if p.is_file():
                result[str(rel)] = digest(p)
            else:
                raise ValueError(f"Arquivo não regular: {p}")
    return result


def project_truth(home):
    """Dados de pesquisa completos, sem índices derivados no .studium e sem objetos Git."""
    project = home / "Studium/Proiecta/campo"
    if not project.is_dir():
        raise ValueError("Projeto sintético ausente")
    data = tree_snapshot(project)
    return {p: h for p, h in data.items()
            if ".git" not in Path(p).parts
            and (".studium" not in Path(p).parts or p == ".studium/origem.json")}


def git_head(home):
    project = home / "Studium/Proiecta/campo"
    return subprocess.check_output(["git", "-C", str(project), "rev-parse", "HEAD"],
                                   env=environment(home), text=True, timeout=20).strip()


def session(value):
    path = Path(value).expanduser().resolve()
    state = json.loads((path / "estado.json").read_text(encoding="utf-8"))
    if state.get("marca") != MARKER or state.get("execucao") != str(path):
        raise ValueError("Diretório não foi criado por este roteiro.")
    for name in ("casa", "casa/Studium", "evidencias", "backups"):
        p = path / name
        if p.is_symlink() or not p.is_dir() or p.resolve() != p:
            raise ValueError(f"Diretório inválido: {p}")
    if path / "casa/Studium" == Path.home().resolve() / "Studium":
        raise ValueError("Recusado: espaço pessoal.")
    for current, dirs, names in os.walk(path / "casa", followlinks=False):
        for name in dirs + names:
            p = Path(current) / name
            if p.is_symlink():
                raise ValueError(f"Vínculo simbólico recusado: {p}")
    return path, state


def prepare(args):
    exe = binary(args.binario)
    if args.saida:
        path = Path(args.saida).expanduser().absolute()
        path.mkdir(mode=0o700)
        path = path.resolve()
    else:
        path = Path(tempfile.mkdtemp(prefix="studium-campo-")).resolve()
    print(f"Execução: {path}", flush=True)
    (path / "evidencias").mkdir(mode=0o700)
    home = path / "casa"
    setup(exe, home, path / "evidencias/preparar.log")
    version = subprocess.check_output([str(exe), "--version"], env=environment(home), text=True).strip()
    backups = path / "backups"
    backups.mkdir(mode=0o700)
    call(exe, home, ["backup", "cria", str(backups)], path / "evidencias/preparar.log")
    archives = list(backups.glob("*.tar.gz"))
    if len(archives) != 1:
        raise RuntimeError(f"Esperado um arquivo de backup; encontrados {len(archives)} em {backups}")
    call(exe, home, ["backup", "verifica", str(archives[0])], path / "evidencias/preparar.log")
    json_write(path / "base.json", {"pesquisa": project_truth(home), "git_head": git_head(home),
                                   "backups": tree_snapshot(backups)})
    state = {"marca": MARKER, "execucao": str(path), "criado": timestamp(),
             "sistema": Path("/etc/os-release").read_text(encoding="utf-8"),
             "arquitetura": os.uname().machine, "binario": str(exe), "versao": version,
             "sha256_binario": digest(exe), "casos": {}, "medicoes": {}}
    json_write(path / "estado.json", state)
    print(f"Versão de origem: {version}\nProjeto sintético, histórico e backup conferido criados.")


def launch(args):
    path, state = session(args.execucao)
    exe = binary(args.binario or state["binario"])
    home = path / "casa"
    log = path / "evidencias/abrir.log"
    call(exe, home, ["config", "define", "simbolos", "ascii" if args.ascii else "auto"], log)
    if args.editor and not shutil.which(args.editor):
        raise ValueError(f"Editor não encontrado: {args.editor}")
    env = environment(home, args.editor, args.sem_cor)
    return subprocess.call([str(exe), "--root", str(home / "Studium")], env=env)


def register(args):
    path, state = session(args.execucao)
    if not args.observacao.strip():
        raise ValueError("Registre observação ou caminho da evidência.")
    record = {"resultado": args.resultado, "observacao": args.observacao,
              "origem": "registro manual", "data": timestamp()}
    state.setdefault("historico_casos", []).append({"caso": args.caso, **record})
    state["casos"][args.caso] = record
    json_write(path / "estado.json", state)


def diff_snapshot(old, new):
    return sorted(k for k in old.keys() | new.keys() if old.get(k) != new.get(k))


def migration(args):
    path, state = session(args.execucao)
    exe = binary(args.binario)
    home = path / "casa"
    base = json.loads((path / "base.json").read_text(encoding="utf-8"))
    log = path / "evidencias/migracao.log"
    for cmd, expected in (
        (["projeto", "mostra", "campo"], "campo"),
        (["referencia", "lista", "-p", "campo"], "fontecampo"),
        (["notae", "lista", "-p", "campo"], "nota-campo"),
        (["scriptorium", "listar", "-p", "campo"], "capitulo-campo"),
        (["agenda", "lista", "-p", "campo"], "Reunião sintética"),
        (["versao", "lista", "-p", "campo"], None),
    ):
        call(exe, home, cmd, log, expected)
    changes = diff_snapshot(base["pesquisa"], project_truth(home))
    backup_changes = diff_snapshot(base["backups"], tree_snapshot(path / "backups"))
    if git_head(home) != base["git_head"]:
        changes.append("HEAD Git")
    subprocess.run(["git", "-C", str(home / "Studium/Proiecta/campo"), "fsck", "--no-dangling"],
                   env=environment(home), check=True, timeout=60, stdout=subprocess.DEVNULL)
    for archive in (path / "backups").glob("*.tar.gz"):
        call(exe, home, ["backup", "verifica", str(archive)], log)
    # Export in an independent copy, so the preservation comparison is not contaminated.
    if not changes and not backup_changes:
        copy = Path(tempfile.mkdtemp(prefix="exportacao-", dir=path / "evidencias")) / "casa"
        shutil.copytree(home / "Studium", copy / "Studium")
        call(exe, copy, ["scriptorium", "exportar", "Scriptorium/capitulo-campo.org", "-p", "campo"], log)
        exported = copy / "Studium/Proiecta/campo/Scriptorium/Exportacoes/capitulo-campo.org"
        if "Texto sintético para conferência" not in exported.read_text(encoding="utf-8"):
            raise RuntimeError("Exportação não contém o texto de teste.")
    target_version = subprocess.check_output([str(exe), "--version"], text=True).strip()
    result = {"origem": state["versao"], "destino": target_version,
              "sha256_destino": digest(exe), "data": timestamp(),
              "alteracoes": changes, "alteracoes_backup": backup_changes,
              "escopo": "leitura, histórico, backup e exportação Org em cópia; não implica atualização APT",
              "resultado": "revisar" if changes or backup_changes else "preservado"}
    json_write(path / "evidencias/migracao.json", result)
    print(json.dumps(result, ensure_ascii=False, indent=2))
    return 1 if changes or backup_changes else 0


def snapshot(args):
    path, state = session(args.execucao)
    manifest = path / "evidencias/remocao-antes.json"
    actual = {"pesquisa": tree_snapshot(path / "casa/Studium"),
              "backups": tree_snapshot(path / "backups")}
    if args.acao == "antes":
        if manifest.exists():
            raise ValueError("Snapshot anterior já existe; não será sobrescrito.")
        json_write(manifest, actual)
        print("Snapshot anterior gravado; feche o Studium até a conferência.")
        return 0
    previous = json.loads(manifest.read_text(encoding="utf-8"))
    differences = {k: diff_snapshot(previous[k], actual[k]) for k in actual}
    json_write(path / "evidencias/remocao-depois.json", differences)
    print(json.dumps(differences, ensure_ascii=False, indent=2))
    return int(any(differences.values()))


def measured(exe, home, args, output, expected):
    cmd = [str(exe), "--root", str(home / "Studium"), *args]
    start = time.monotonic()
    with output.open("wb") as out:
        proc = subprocess.Popen(cmd, env=environment(home, "true", True),
                                stdout=out, stderr=subprocess.STDOUT, start_new_session=True)
        try:
            while True:
                pid, status, usage = os.wait4(proc.pid, os.WNOHANG)
                if pid:
                    proc.returncode = os.waitstatus_to_exitcode(status)
                    break
                if time.monotonic() - start > 180:
                    raise TimeoutError(f"Tempo excedido: {args!r}")
                time.sleep(0.002)
        except BaseException:
            os.killpg(proc.pid, signal.SIGKILL)
            proc.wait()
            raise
    elapsed = (time.monotonic() - start) * 1000
    if proc.returncode or expected not in output.read_text(encoding="utf-8", errors="replace"):
        raise RuntimeError(f"Medição inválida; veja {output}")
    return {"ms": round(elapsed, 3), "rss_kib": usage.ru_maxrss}


def stats(samples):
    values = sorted(s["ms"] for s in samples)
    return {"p50_ms": statistics.median(values), "p95_ms": values[math.ceil(len(values) * .95) - 1],
            "rss_max_kib": max(s["rss_kib"] for s in samples), "amostras": samples}


def scale(args):
    path, state = session(args.execucao)
    exe = binary(args.binario or state["binario"])
    out = Path(tempfile.mkdtemp(prefix="escala-", dir=path / "evidencias"))
    results = {"data": timestamp(), "binario": str(exe), "sha256": digest(exe),
               "metodo": "latência de processo CLI, incluindo abertura; RSS Linux KiB; "
                         "primeira consulta em acervo novo, sem limpar cache do sistema; não é draw()",
               "registros_adicionais_por_modulo": True, "quantidades": {}}
    for count in dict.fromkeys(args.quantidades):
        home = out / str(count)
        setup(exe, home, out / f"preparar-{count}.log", large=True)
        root = home / "Studium/Proiecta/campo"
        for i in range(count):
            key = f"campo{i:05d}"
            folder = root / "Bibliotheca/Referencias" / key
            folder.mkdir(parents=True)
            (folder / "registro.json").write_text(json.dumps(
                {"schema": 1, "title": f"Referência {key}", "author": "Silva, Ana",
                 "type": "article", "date": "2024"}), encoding="utf-8")
            (root / "Notae" / f"{key}.org").write_text(
                f"#+TITLE: Nota {key}\n\nObservação sintética {key}\n", encoding="utf-8")
        last = f"campo{count-1:05d}"
        measurements = {}
        for label, cmd, expected in (
            ("bibliotheca", ["referencia", "lista", "--busca", last, "-p", "campo"], last),
            ("busca", ["busca", last, "-p", "campo"], last),
            ("notae", ["notae", "lista", "--busca", last, "-p", "campo"], last),
        ):
            print(f"{count}: {label}", flush=True)
            first = measured(exe, home, cmd, out / f"{count}-{label}-primeira.txt", expected)
            samples = [measured(exe, home, cmd, out / f"{count}-{label}-{i:02d}.txt", expected)
                       for i in range(args.amostras)]
            measurements[label] = {"primeira": first, **stats(samples)}
        results["quantidades"][str(count)] = measurements
        json_write(out / "medicoes.json", results)
    print(f"Medições: {out / 'medicoes.json'}")
    for n, groups in results["quantidades"].items():
        for label, group in groups.items():
            print(f"{n:>5} {label:12} p95 {group['p95_ms']:9.2f} ms; RSS {group['rss_max_kib']} KiB")
    state["medicoes"]["escala"] = str(out / "medicoes.json")
    json_write(path / "estado.json", state)


def report(args):
    path, state = session(args.execucao)
    lines = ["# Homologação de campo — Studium", "", f"Origem: {state['versao']}",
             f"Execução: `{path}`", f"Gerado: {timestamp()}", "",
             "| Caso | Resultado | Evidência registrada |", "|---|---|---|"]
    for key, title in CASOS.items():
        record = state["casos"].get(key, {})
        comment = record.get("observacao", "").replace("|", "\\|").replace("\n", " ")
        lines.append(f"| {key}: {title} | {record.get('resultado', 'pendente')} | {comment} |")
    lines += ["", "## Medições automatizadas", "",
              *[f"- {k}: `{v}`" for k, v in state["medicoes"].items()],
              "", "Logs de migração e preservação estão em evidencias/, quando executados.",
              "Nenhuma medição substitui a aprovação manual; não equivale à liberação da versão 1.0.", ""]
    dest = path / "RELATORIO.md"
    dest.write_text("\n".join(lines), encoding="utf-8")
    print(dest)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest="command", required=True)
    p = sub.add_parser("preparar", help="cria uma pesquisa sintética e um backup conferido")
    p.add_argument("--binario", default="build/studium")
    p.add_argument("--saida", help="diretório novo, não existente")
    p.set_defaults(run=prepare)
    for name, handler in (("abrir", launch), ("registrar", register), ("relatorio", report),
                          ("migracao", migration), ("snapshot", snapshot), ("escala", scale)):
        p = sub.add_parser(name)
        p.add_argument("--execucao", required=True)
        p.set_defaults(run=handler)
        if name in ("abrir", "migracao", "escala"):
            p.add_argument("--binario", required=name == "migracao")
        if name == "abrir":
            p.add_argument("--editor", choices=("emacs", "vim", "nvim"))
            p.add_argument("--sem-cor", action="store_true")
            p.add_argument("--ascii", action="store_true")
        elif name == "registrar":
            p.add_argument("--caso", choices=CASOS, required=True)
            p.add_argument("--resultado", choices=("aprovado", "reprovado", "pendente"), required=True)
            p.add_argument("--observacao", required=True)
        elif name == "snapshot":
            p.add_argument("acao", choices=("antes", "depois"))
        elif name == "escala":
            p.add_argument("--quantidades", nargs="+", choices=(100, 1000, 10000), type=int,
                           default=[100, 1000, 10000])
            p.add_argument("--amostras", type=int, default=20)
    args = parser.parse_args()
    if args.command == "escala" and not 1 <= args.amostras <= 100:
        parser.error("--amostras deve estar entre 1 e 100; use >=20 para homologação")
    try:
        return args.run(args) or 0
    except (OSError, ValueError, RuntimeError, subprocess.SubprocessError) as error:
        print(f"Erro: {error}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())

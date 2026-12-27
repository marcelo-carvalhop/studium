// The isolated execution of the code of a note and the rendering of a formula (TUT-002), through the common
// executor of core/isolamento, and the results they leave in Notae/Resultados.
// Project-local note catalogue. Text bodies remain ordinary editor files.
#include "core/notae.hpp"
#include "core/alteracao.hpp"
#include "core/isolamento.hpp"
#include "core/markup.hpp"
#include "core/bibliotheca.hpp"
#include "base/files.hpp"
#include "base/transaction.hpp"
#include "base/process.hpp"
#include <cstdlib>
#include <charconv>
#include "base/text.hpp"
#include <algorithm>
#include <cstdio>
#include <map>
#include <set>

#include "core/notae_interno.hpp"

namespace studium::notae {

namespace {

// The runner receives exactly one note body. No project directory is mounted.
// All writable files live in a bounded tmpfs; only bounded logs and selected artifacts leave it.
struct Temporary {  // in the private area, not in a /tmp shared by every user
    files::Temporary area;
    const std::string& path = area.path();
};
std::string code_body(const Note& n, const std::string& body, std::string lang) {
    std::string code;
    bool inside = false, found = false;
    std::string end;
    for (auto& line : text::split(body, '\n')) {
        auto t = text::fold(text::trim(line));
        if (inside) {
            if (t == end) {
                inside = false;
                continue;
            }
            code += line + "\n";
            continue;
        }
        bool open = false;
        std::string label;
        if (n.format == "org" && text::starts_with(t, "#+begin_src")) {
            open = true;
            label = text::trim(t.substr(11));
            end = "#+end_src";
        } else if (n.format == "markdown" && (text::starts_with(t, "```") || text::starts_with(t, "~~~"))) {
            size_t len = 0;
            while (len < t.size() && t[len] == t[0]) ++len;
            open = true;
            label = text::trim(t.substr(len));
            end = t.substr(0, len);
        } else if (n.format == "latex" && t == "\\begin{verbatim}") {
            open = true;
            end = "\\end{verbatim}";
        }
        if (open) {
            if (found) throw Error("Use exatamente um bloco de código por execução.");
            if (!label.empty() && label != lang && !(lang == "python" && label == "python3"))
                throw Error("Linguagem do bloco incompatível.");
            found = true;
            inside = true;
        }
    }
    if (inside || !found || text::trim(code).empty())
        throw Error("Crie um único bloco de código completo no formato da nota.");
    return code;
}
std::string latex_body(const Note& n, const std::string& body) {
    auto raw = text::trim(body);
    if (n.format == "markdown" && text::starts_with(raw, "$$") && raw.ends_with("$$") && raw.size() > 4)
        raw = "\\[" + raw.substr(2, raw.size() - 4) + "\\]";
    if (!text::starts_with(raw, "\\[") || !raw.ends_with("\\]"))
        throw Error("A renderização recebe uma fórmula isolada entre \\[ e \\] (ou $$ no Markdown).");
    return "\\documentclass{article}\n\\usepackage{amsmath,amssymb}\n\\pagestyle{empty}\n\\begin{document}\n" + raw +
           "\n\\end{document}\n";
}
std::string unhex(std::string_view s) {
    if (s.size() % 2 || s.size() > 16 * 1024 * 1024) throw Error("Artefato isolado inválido.");
    auto digit = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        return -1;
    };
    std::string out;
    out.reserve(s.size() / 2);
    for (size_t i = 0; i < s.size(); i += 2) {
        int a = digit(s[i]), b = digit(s[i + 1]);
        if (a < 0 || b < 0) throw Error("Artefato inválido.");
        out += char(a * 16 + b);
    }
    return out;
}
}  // namespace

Result run_note(Context& c, const Arguments& a, bool formula) {
    auto root = project(c);
    auto n = get_managed(root, a.word(0));
    if (n.archived || n.missing || n.type != (formula ? "formula" : "codigo"))
        throw Error("Tipo de nota incompatível ou conteúdo indisponível.");
    auto lang = formula ? "latex" : text::plain(a.get("linguagem", "python"));
    if (lang != "python" && lang != "r" && lang != "latex") throw Error("Linguagem: python ou r.");
    if (!formula && lang == "latex") throw Error("Use notae renderiza para fórmula.");
    auto code = formula ? latex_body(n, read_body(root, n)) : code_body(n, read_body(root, n), lang);
    if (const std::string why = isolamento::missing(); !why.empty())
        throw Error("A execução isolada não é possível: " + why + ". Nenhum código foi executado.");
    if (process::which("/usr/bin/python3").empty()) throw Error("Execução isolada exige o Python 3 do sistema.");
    auto runner = lang == "python" ? "/usr/bin/python3" : lang == "r" ? "/usr/bin/Rscript" : "/usr/bin/pdflatex";
    if (process::which(runner).empty())
        throw Error("Interpretador opcional não instalado: " + std::string(runner) + ".");
    // The common executor of the Investigatio (core/isolamento): the network cut, no home, the system read-only;
    // only the folder of the run is written, and the code and this runner only read.
    Temporary tmp;
    const std::string work = tmp.path + "/trabalho", input = tmp.path + (formula ? "/entrada.tex" : "/entrada");
    files::make_directories(work);
    files::write_new(input, code);
    const std::string helper = R"PY(
import os, stat, sys, json, subprocess, resource
resource.setrlimit(resource.RLIMIT_CPU, (10, 10))
resource.setrlimit(resource.RLIMIT_AS, (768*1024*1024, 768*1024*1024))
resource.setrlimit(resource.RLIMIT_FSIZE, (8*1024*1024, 8*1024*1024))
resource.setrlimit(resource.RLIMIT_NOFILE, (64, 64))
language, work, source = sys.argv[1], sys.argv[2], sys.argv[3]
os.chdir(work)
if language=='python':
    cmd=['/usr/bin/python3','-I','-B',source]
elif language=='r':
    cmd=['/usr/bin/Rscript','--vanilla',source]
else:
    cmd=['/usr/bin/pdflatex','-no-shell-escape','-halt-on-error','-interaction=nonstopmode','-jobname=formula',source]
with open(os.path.join(work,'stdout.log'),'wb') as out, open(os.path.join(work,'stderr.log'),'wb') as err:
    p=subprocess.run(cmd,stdin=subprocess.DEVNULL,stdout=out,stderr=err,timeout=10)
def read_file(path, maximum):
    fd=os.open(path,os.O_RDONLY|os.O_NOFOLLOW|os.O_NONBLOCK)
    with os.fdopen(fd,'rb') as f:
        info=os.fstat(f.fileno())
        if not stat.S_ISREG(info.st_mode) or info.st_size>maximum:
            raise ValueError('arquivo excessivo ou não regular')
        return f.read(maximum+1)
report={'code':p.returncode,'stdout':'','stderr':'','files':[]}
for name in ('stdout','stderr'):
    try:
        fd=os.open(os.path.join(work,name+'.log'),os.O_RDONLY|os.O_NOFOLLOW|os.O_NONBLOCK)
        with os.fdopen(fd,'rb') as f:
            if stat.S_ISREG(os.fstat(f.fileno()).st_mode):
                report[name]=f.read(65536).decode('utf-8','replace')
    except OSError: pass
total=0
if p.returncode==0:
    for name in sorted(os.listdir(work)):
        if not (name.endswith('.png') or (language=='latex' and name=='formula.pdf')): continue
        if len(report['files'])>=8: break
        try:
            data=read_file(os.path.join(work,name),8*1024*1024)
            if not (data.startswith(b'\x89PNG\r\n\x1a\n') and name.endswith('.png') or data.startswith(b'%PDF-') and name=='formula.pdf'): continue
            total+=len(data)
            if total>8*1024*1024: break
            report['files'].append({'name':name,'hex':data.hex()})
        except (OSError, ValueError): pass
print(json.dumps(report,ensure_ascii=True))
)PY";
    files::write_new(tmp.path + "/runner.py", helper);
    isolamento::Job job;
    job.argv = {"/usr/bin/python3", "-I", "-B", tmp.path + "/runner.py", lang, work, input};
    job.work = work;
    job.read_only = {tmp.path + "/runner.py", input};
    job.env = {{"LC_ALL", "C.UTF-8"}, {"MPLBACKEND", "Agg"}, {"OPENBLAS_NUM_THREADS", "1"}, {"OMP_NUM_THREADS", "1"}};
    job.limits.wall = std::chrono::seconds(15);
    job.limits.cpu_seconds = 15;
    job.limits.memory = 1ull << 30;
    job.limits.file = 32ull << 20;
    job.limits.descriptors = 256;
    job.max_output = 18u << 20;
    const process::Output o = isolamento::run(job);
    if (o.ending == process::Ending::timed_out)
        throw Error("A execução passou de 15 segundos e foi encerrada; nada foi gravado no projeto.");
    if (!o.ok() || o.truncated)
        throw Error(
            "Isolamento/execução indisponível ou limite excedido; nenhum código foi executado fora da sandbox. " +
            text::clip(text::printable(o.err), 240));
    Json report;
    try {
        report = Json::parse(o.out);
    } catch (...) {
        throw Error("Resposta inválida do executor isolado.");
    }
    if (!report.is_object() || !report.has("code")) throw Error("Resposta do executor incompleta.");
    // Prepare and validate artifact contents before writing any project files.
    std::vector<std::pair<std::string, std::string>> assets;
    if (auto j = report.find("files")) {
        if (j->items().size() > 8) throw Error("Muitos artefatos.");
        size_t total = 0;
        for (auto& v : j->items()) {
            auto name = v.str("name"), data = unhex(v.str("hex"));
            if (name != files::name(name) || name.empty() || name.front() == '.' ||
                name.find_first_of("/\\\r\n") != std::string::npos)
                throw Error("Nome de artefato inválido.");
            if (!(files::extension(name) == ".png" && data.starts_with("\x89PNG\r\n\x1a\n")) &&
                !(formula && name == "formula.pdf" && data.starts_with("%PDF-")))
                throw Error("Tipo de artefato inválido.");
            total += data.size();
            if (total > 8 * 1024 * 1024) throw Error("Limite de dados excedido.");
            assets.emplace_back(name, std::move(data));
        }
    }
    auto stdout_text = report.str("stdout"), stderr_text = report.str("stderr");
    if (stdout_text.size() > 262144 || stderr_text.size() > 262144) throw Error("Log excessivo.");
    auto base = "Notae/Resultados/" + n.id;
    files::make_directories(safe(root, base));
    std::string dir;
    for (int i = 1; i <= 9999; ++i) {
        dir = base + "/exec-" + std::to_string(i);
        if (files::make_directory(safe(root, dir))) break;
        if (i == 9999) throw Error("Limite de execuções.");
    }
    std::vector<std::string> paths;
    auto write = [&](std::string file, std::string data) {
        auto rel = dir + "/" + file;
        files::write_new(safe(root, rel), data);
        paths.push_back(rel);
    };
    try {
        write("stdout.txt", stdout_text);
        write("stderr.txt", stderr_text);
        Json produced = Json::array();
        for (auto& [name, data] : assets) {
            write(name, data);
            produced.push(dir + "/" + name);
        }
        auto j = Json::object()
                     .set("date", iso_now())
                     .set("language", lang)
                     .set("code", report.num("code"))
                     .set("note_sha256", digest(read_body(root, n)))
                     .set("files", produced);
        write("execucao.json", j.dump() + "\n");
        Json history = Json::array();
        if (auto prev = n.data.find("runs")) history = *prev;
        history.push(j.set("path", dir));
        n.data.set("runs", history);
        save(root, n, "Execução isolada " + lang + ": " + dir + " (código " + std::to_string(report.num("code")) + ")");
    } catch (...) {
        files::remove_tree(safe(root, dir));
        throw;
    }
    paths.push_back(metadata(n.id));
    record_change(c, "Notae: execução isolada de " + n.id, paths);
    Result r;
    r.changed = true;
    r.message = "Execução isolada " + std::string(report.num("code") == 0 ? "concluída" : "com erro") +
                "; resultados em " + dir;
    r.text = stdout_text;
    r.status = report.num("code") == 0 ? 0 : 1;
    r.json = Json::object().set("path", dir).set("code", report.num("code"));
    if (formula && a.has("abrir") && r.status == 0 && files::is_file(safe(root, dir + "/formula.pdf")))
        r.view = safe(root, dir + "/formula.pdf");
    return r;
}

namespace {}  // namespace

Result open_result(Context& c, const Arguments& a) {
    auto root = project(c);
    auto n = get_managed(root, a.word(0));
    auto runs = n.data.find("runs");
    const Json* found = nullptr;
    if (runs)
        for (auto& j : runs->items())
            if (files::name(j.str("path")) == a.word(1)) found = &j;
    if (!found) throw Error("Execução não encontrada.");
    auto dir = found->str("path");
    if (dir != "Notae/Resultados/" + n.id + "/" + check_id(a.word(1))) throw Error("Caminho de execução inválido.");
    auto name = a.word(2, "stdout.txt");
    if (name != files::name(name) || name.empty()) throw Error("Nome de arquivo inválido.");
    auto path = dir + "/" + name;
    bool allowed = name == "stdout.txt" || name == "stderr.txt" || name == "execucao.json";
    if (auto files = found->find("files"))
        for (auto& f : files->items())
            if (f.text() == path) allowed = true;
    if (!allowed || !files::is_file(safe(root, path))) throw Error("Resultado indisponível.");
    Result r;
    if (name.ends_with(".txt") || name.ends_with(".json")) {
        if (c.interactive && name.ends_with(".txt"))
            r.open = c.project + "/" + path;
        else
            r.text = files::read(safe(root, path));
    } else
        r.view = safe(root, path);
    return r;
}

namespace {}  // namespace

}  // namespace studium::notae

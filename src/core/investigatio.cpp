#include "core/investigatio.hpp"
#include "core/agenda.hpp"
#include "core/alteracao.hpp"
#include "core/investigatio_interno.hpp"
#include "core/resultados.hpp"
#include "base/csv.hpp"
#include "base/files.hpp"
#include "base/process.hpp"
#include "base/sha256.hpp"
#include "base/text.hpp"
#include "base/transaction.hpp"
#include "core/history.hpp"
#include "core/isolamento.hpp"
#include <fcntl.h>
#include <cerrno>
#include <algorithm>
#include <atomic>
#include <ctime>
#include <csignal>
#include <cstdio>
#include <charconv>
#include <cmath>
#include <limits>
#include <unistd.h>
#include <set>
#include <sys/utsname.h>
#include <chrono>

namespace studium::investigatio {
namespace detail {
std::string base(const Workspace& w, const std::string& p) { return w.project_path(p); }
std::string safe(const Workspace& w, const std::string& p, std::string_view rel) {
    return files::safe(base(w, p), rel);
}
std::string clean(std::string_view s, std::string_view what, bool required) {
    auto t = text::trim(s);
    if ((required && t.empty()) || t.size() > 1000 || text::has_control(t))
        throw Error(std::string(what) + ": use uma linha de até 1000 caracteres.");
    return t;
}
std::string header(const std::string& body, std::string_view key) {
    auto prefix = "#+" + text::fold(key) + ":";
    for (auto& l : text::lines(body)) {
        if (text::starts_with(text::fold(l), prefix)) return text::trim(l.substr(prefix.size()));
        if (text::starts_with(l, "* ")) break;
    }
    return {};
}
std::string set_header(std::string body, std::string_view key, std::string_view value) {
    auto prefix = "#+" + text::fold(key) + ":";
    size_t at = 0;
    while (at < body.size()) {
        auto end = body.find('\n', at);
        if (end == body.npos) end = body.size();
        auto line = std::string_view(body).substr(at, end - at);
        if (text::starts_with(text::fold(line), prefix)) {
            body.replace(at, end - at, "#+" + std::string(key) + ": " + std::string(value));
            return body;
        }
        if (text::starts_with(line, "* ")) break;
        at = end < body.size() ? end + 1 : end;
    }
    return "#+" + std::string(key) + ": " + std::string(value) + "\n" + body;
}
std::string read(const std::string& path) {
    const files::Loaded l = files::load(path);
    if (!l.ok()) throw Error("Não foi possível ler " + files::name(path) + " (" + l.reason() + ").");
    return l.bytes;
}
void append(std::string& target, std::string_view block) {
    if (!target.empty() && target.back() != '\n') target += '\n';
    target += "\n";
    target += block;
    if (target.back() != '\n') target += '\n';
}
std::string numbered(std::string_view prefix, int n) {
    char digits[16];
    std::snprintf(digits, sizeof digits, "%02d", n);
    return std::string(prefix) + digits;
}
bool valid_id(std::string_view id, std::string_view prefix) {
    return id.starts_with(prefix) && id.size() > prefix.size() && id.size() <= prefix.size() + 7 &&
           id.substr(prefix.size()).find_first_not_of("0123456789") == id.npos;
}
int id_number(std::string_view id, std::string_view prefix) {
    if (!valid_id(id, prefix)) return 0;
    int n = 0;
    std::from_chars(id.data() + prefix.size(), id.data() + id.size(), n);
    return n;
}
std::string exp_path(std::string_view id) {
    auto low = text::fold(id);
    if (!valid_id(low, "exp")) throw Error("Identificador de experimento inválido.");
    return std::string(experiments_dir) + "/" + low + ".org";
}
std::string exp_folder(std::string_view id) {
    auto p = exp_path(id);
    p.resize(p.size() - 4);
    return p;
}
std::string prop(std::string_view l, std::string_view name) {
    auto p = ":" + std::string(name) + ":";
    return l.starts_with(p) ? text::trim(l.substr(p.size())) : "";
}
std::string get_body(const Workspace& w, const std::string& p, std::string_view path, std::string_view initial) {
    auto full = safe(w, p, path);
    return files::is_file(full) ? read(full) : std::string(initial);
}
void save_new_or_existing(const std::string& full, const std::string& body) {
    files::make_directories(files::parent(full));
    if (files::is_file(full))
        files::write_atomic(full, body);
    else
        files::write_new(full, body);
}
Result changed(std::string message, std::string address) {
    Result r;
    r.changed = true;
    r.message = std::move(message);
    r.open = std::move(address);
    return r;
}
std::string digest(const std::string& path) { return files::sha256_of(path); }
bool output_name(std::string_view s) {
    return s == "resultados.json" || s == "estatisticas.csv" || s == "resultado.ipynb" ||
           files::extension(s) == ".png" || files::extension(s) == ".svg";
}
std::string lock_path(const Experiment& e) { return e.folder + "/.execucao"; }
std::string state_path(const Experiment& e, const std::string& token) {
    return e.folder + "/execucoes/" + token + "/estado.json";
}

// When a process started, in clock ticks since the boot (field 22 of /proc/<pid>/stat): with the number, it tells
// the process that wrote a record from another that got the same number later.
std::string started_at(long pid) {
    // A file of /proc says it has no size: it is read until it ends, not by what fstat says.
    const int fd = ::open(("/proc/" + std::to_string(pid) + "/stat").c_str(), O_RDONLY | O_CLOEXEC);
    if (fd < 0) return {};
    std::string raw;
    char chunk[1024];
    for (ssize_t n; raw.size() < 8192 && (n = ::read(fd, chunk, sizeof chunk)) != 0;) {
        if (n < 0 && errno == EINTR) continue;
        if (n < 0) break;
        raw.append(chunk, static_cast<size_t>(n));
    }
    ::close(fd);
    const size_t close = raw.rfind(')');
    if (close == std::string::npos) return {};
    const auto fields = text::split(text::trim(raw.substr(close + 1)), ' ');
    return fields.size() > 19 ? fields[19] : std::string();
}

// The run in course for an experiment, as it really is: a reservation whose process is gone (or whose number now
// belongs to another process) is an orphan, never "em execução".
Run run_status(const Workspace& w, const std::string& p, const Experiment& e) {
    Run r;
    const std::string lock = safe(w, p, lock_path(e));
    const files::Loaded held = files::load(lock, 4096);
    if (held.missing()) return r;
    r.token = text::trim(held.bytes);
    r.state = Run::State::orphaned;
    if (!valid_id(r.token, "run")) return r;
    const files::Loaded record = files::load(safe(w, p, state_path(e, r.token)), 65536);
    if (record.missing()) {
        // Reserved and not yet begun: alive while the reservation is new (the worker is starting).
        const auto st = files::stat(lock);
        if (st && std::time(nullptr) - st->modified < 60) r.state = Run::State::running;
        return r;
    }
    try {
        const Json j = Json::parse_strict(record.bytes);
        r.profile = j.str("perfil");
        r.started = j.str("inicio");
        r.pid = j.num("processo");
        r.publishing = j.str("etapa") == "publicando";
        if (j.str("estado") == "executando" && r.pid > 0 && !j.str("inicio_processo").empty() &&
            started_at(r.pid) == j.str("inicio_processo"))
            r.state = Run::State::running;
    } catch (const Error&) {}
    return r;
}

bool running(const Workspace& w, const std::string& p, const Experiment& e) {
    return run_status(w, p, e).state == Run::State::running;
}

void write_state(const Workspace& w, const std::string& p, const Experiment& e, const std::string& token,
                 const Json& j) {
    const std::string path = safe(w, p, state_path(e, token));
    const files::Loaded before = files::load_for_change(path, 65536);
    files::replace(path, j.dump() + "\n", before);
}

// The cancellation of the run in this process: set by SIGTERM (sent by investigatio experimento cancela) or by
// Ctrl+C in the shell; the program and everything it started end, and the run is recorded as cancelled.
std::atomic<bool> cancelled_run{false};
extern "C" void on_cancel(int) { cancelled_run = true; }
void set_protocol(const Workspace& w, const std::string& p, const Experiment& e, std::string_view key,
                  std::string_view val) {
    auto full = safe(w, p, e.path);
    const files::Loaded before = files::load_for_change(full);
    if (before.missing()) throw Error("Arquivo ausente: " + files::name(full));
    files::replace(full, set_header(before.bytes, key, val), before);
}
// True while an interrupted operation still has `path` among its files: recuperacao finishes it, and nothing else
// writes there in the meantime.
bool pending(const Workspace& w, const std::string& path) {
    for (const transactions::Interrupted& t : transactions::interrupted(w.root()))
        for (const transactions::Target& target : t.targets)
            if (target.path == path) return true;
    return false;
}
std::string template_code() {
    return R"PY(# Protocolo executável: coloque as observações reais em entrada.csv, coluna valor.
# Não são geradas observações artificiais. Bibliotecas opcionais: numpy, scipy,
# pandas e matplotlib; importe-as conforme o método definido no protocolo.
import csv
import json
import os
import random
import statistics
from pathlib import Path

seed = int(os.environ.get("STUDIUM_SEED", "42"))
random.seed(seed)
# Os parâmetros desta execução, como o protocolo os declara (--parametros "nome=valor").
parametros = json.loads(os.environ.get("STUDIUM_PARAMETROS", "{}"))
source = Path("entrada.csv")
if not source.is_file():
    raise SystemExit("Forneça entrada.csv com a coluna valor.")
with source.open(encoding="utf-8", newline="") as file:
    rows = list(csv.DictReader(file))
values = [float(row["valor"]) for row in rows if (row.get("valor") or "").strip()]
if not values:
    raise SystemExit("Nenhuma observação disponível.")
# Quartis pelo método inclusivo (interpolação linear), o mesmo que o Studium usa.
q = statistics.quantiles(values, n=4, method="inclusive") if len(values) >= 2 else None
result = {"metrica": "valor", "unidade": "", "n": len(values), "faltantes": len(rows) - len(values),
          "media": statistics.mean(values),
          "desvio_padrao": statistics.stdev(values) if len(values) >= 2 else None,
          "mediana": statistics.median(values),
          "iqr": q[2] - q[0] if q else None,
          "metodo": None, "p_valor": None,
          "distribuicao": values[:128]}
document = {"formato": "studium-resultados", "versao_formato": 1, "metricas": [result]}
Path("resultados.json").write_text(json.dumps(document, allow_nan=False, ensure_ascii=False, indent=2),
                                   encoding="utf-8")
with Path("estatisticas.csv").open("w", newline="", encoding="utf-8") as file:
    fields = ["metrica", "unidade", "n", "faltantes", "media", "desvio_padrao", "mediana", "iqr", "metodo",
              "p_valor"]
    writer = csv.DictWriter(file, fieldnames=fields, extrasaction="ignore")
    writer.writeheader()
    writer.writerow(result)
)PY";
}
// A project that came from a copy holds code someone else wrote.
bool received(const Workspace& w, const std::string& p) {
    const files::Loaded l = files::load(files::join(w.project_path(p), ".studium/origem.json"), 4u << 20);
    return l.ok() && l.bytes.find("\"importação\"") != std::string::npos;
}
void collect_inputs(const std::string& root, const std::string& rel, std::vector<std::string>& out, int depth) {
    if (depth > 8) throw Error("Entradas experimentais profundas demais.");
    for (auto& f : files::list(files::safe(root, rel))) {
        if (f.name.starts_with(".") || f.name == "execucoes" || f.name == "__pycache__") continue;
        auto path = rel.empty() ? f.name : rel + "/" + f.name;
        if (f.link) throw Error("Link simbólico em entrada experimental: " + path);
        if (f.directory) {
            collect_inputs(root, path, out, depth + 1);
            continue;
        }
        if (f.regular && (!rel.empty() || !output_name(f.name))) {
            if (out.size() >= 256) throw Error("Mais de 256 entradas experimentais.");
            out.push_back(path);
        }
    }
}
}  // namespace detail
using namespace detail;
std::vector<Hypothesis> hypotheses(const Workspace& w, const std::string& p) {
    std::vector<Hypothesis> out;
    auto full = safe(w, p, hypotheses_file);
    if (!files::is_file(full)) return out;
    Hypothesis* current = nullptr;
    for (auto& l : text::lines(read(full))) {
        if (l.starts_with("* ")) {
            current = nullptr;
            auto i = l.find(' ', 2);
            if (i == l.npos) continue;
            auto id = l.substr(2, i - 2);
            if (valid_id(id, "H") || valid_id(id, "O")) {
                out.push_back({id, l.substr(i + 1), "", "em aberto", valid_id(id, "O")});
                current = &out.back();
            }
        } else if (current) {
            if (l.starts_with(":OBJETIVO:"))
                current->objective = prop(l, "OBJETIVO");
            else if (l.starts_with(":SITUACAO:"))
                current->status = prop(l, "SITUACAO");
        }
    }
    return out;
}
std::vector<Experiment> experiments(const Workspace& w, const std::string& p) {
    std::vector<Experiment> out;
    for (auto& f : files::list(safe(w, p, experiments_dir))) {
        if (!f.regular || files::extension(f.name) != ".org" || !valid_id(files::stem(f.name), "exp")) continue;
        auto id = text::upper(files::stem(f.name)), path = exp_path(id);
        auto raw = read(safe(w, p, path));
        Experiment e;
        e.id = id;
        e.path = path;
        e.folder = exp_folder(id);
        e.title = header(raw, "TITLE");
        e.hypothesis = header(raw, "HIPOTESE");
        e.baseline = header(raw, "BASELINE");
        e.seed = header(raw, "SEED");
        e.environment = header(raw, "AMBIENTE");
        e.status = header(raw, "SITUACAO");
        e.deadline = header(raw, "PRAZO");
        e.entry = header(raw, "ENTRADA");
        e.retired = header(raw, "RETIRADO") == "sim";
        e.kind = text::fold(header(raw, "TIPO_INVESTIGACAO"));
        e.active = text::fold(header(raw, "EXECUCAO_ATIVA"));
        if (!valid_id(e.active, "run")) e.active.clear();
        e.last_run = header(raw, "ULTIMA_EXECUCAO");
        e.preregistration = text::fold(header(raw, "PREREGISTRO"));
        if (!e.preregistration.empty()) e.preregistration = text::words(e.preregistration).front();
        if (e.title.empty()) e.title = id;
        if (e.status.empty()) e.status = "planejado";
        if (e.entry.empty()) e.entry = "experimento.py";
        out.push_back(std::move(e));
    }
    std::sort(out.begin(), out.end(), [](auto& a, auto& b) { return id_number(a.id, "EXP") < id_number(b.id, "EXP"); });
    return out;
}
Experiment get(const Workspace& w, const std::string& p, std::string_view id) {
    auto u = text::upper(id);
    for (auto& e : experiments(w, p))
        if (e.id == u) return e;
    throw Error("Experimento não encontrado: " + std::string(id));
}
std::vector<Metric> metrics(const Workspace& w, const std::string& p, const Experiment& e) {
    std::vector<Metric> out;
    const resultados::Results r = resultados::read(safe(w, p, e.folder));
    const auto value = [](const std::optional<double>& v) { return v ? resultados::shown(*v) : std::string(); };
    for (const resultados::Metric& m : r.metrics) {
        Metric x;
        x.name = m.name;
        x.unit = m.unit;
        x.n = m.n ? std::to_string(*m.n) : "";
        x.mean = value(m.mean);
        x.deviation = value(m.deviation);
        x.median = value(m.median);
        x.iqr = value(m.iqr);
        x.method = m.method;
        x.pvalue = m.p_without_method ? std::string() : value(m.pvalue);
        x.distribution = m.distribution;
        out.push_back(std::move(x));
    }
    return out;
}
std::vector<Artifact> artifacts(const Workspace& w, const std::string& p, const Experiment& e) {
    std::vector<Artifact> out;
    for (auto& f : files::list(safe(w, p, e.folder)))
        if (f.regular && output_name(f.name))
            out.push_back({e.folder + "/" + f.name, files::extension(f.name), f.size});
    std::sort(out.begin(), out.end(), [](auto& a, auto& b) { return a.path < b.path; });
    return out;
}
std::vector<Diary> diary(const Workspace& w, const std::string& p) {
    std::vector<Diary> out;
    auto src = safe(w, p, diary_file);
    if (!files::is_file(src)) return out;
    for (auto& l : text::lines(read(src))) {
        if (l.starts_with("* ")) {
            auto words = text::words(l.substr(2));
            if (words.size() >= 2) {
                Diary d;
                d.date = words[0];
                d.experiment = words[1] == "-" ? "" : words[1];
                if (words.size() > 2)
                    for (const auto& [kind, label] : diary_kinds())
                        if (words[2] == kind) d.kind = kind;
                d.anomaly = d.kind == "anomalia";
                out.push_back(std::move(d));
            }
        } else if (!out.empty()) {
            if (!out.back().text.empty()) out.back().text += '\n';
            out.back().text += l;
        }
    }
    return out;
}
const std::vector<std::pair<std::string, std::string>>& diary_kinds() {
    static const std::vector<std::pair<std::string, std::string>> kinds = {
        {"observação", "observação"},
        {"anomalia", "desvio metodológico"},
        {"imprevisto", "condição não prevista"},
        {"falha-de-procedimento", "falha de procedimento"},
        {"resultado-negativo", "resultado negativo"},
        {"limitação", "limitação"},
    };
    return kinds;
}
std::string diary_label(std::string_view kind) {
    for (const auto& [k, label] : diary_kinds())
        if (k == kind) return label;
    return std::string(kind);
}
bool synchronize(Context& c) {
    auto p = c.need_project(), root = base(c.workspace, p);
    auto all = experiments(c.workspace, p);
    if (all.empty()) return false;
    Agenda a(root);
    a.load();
    bool change = false;
    for (auto& e : all) {
        std::string link = "[[file:../" + e.path + "][" + e.id + "]]";
        std::optional<Entry> found;
        for (auto& ent : a.entries())
            if (ent.path == Agenda::kFile && ent.note == link) {
                found = ent;
                break;
            }
        auto date = Date::parse(e.deadline, Moment::now().date);
        if (e.retired || e.deadline.empty()) {
            if (found && !found->done) {
                a.toggle_done(*found);
                change = true;
                a.load();
            }
            continue;
        }
        if (!date) continue;
        if (!found) {
            a.add({EntryKind::Task, "Investigatio: " + e.id + " " + e.title, *date, {}, link, true});
            change = true;
            a.load();
        } else if (found->date != *date) {
            a.move(*found, *date);
            change = true;
            a.load();
        }
    }
    if (change) record_change(c, "Investigatio: sincronizar prazos experimentais", {std::string(Agenda::kFile)});
    return change;
}
namespace {
Result new_hypothesis(Context& c, const Arguments& a, bool objective) {
    auto p = c.need_project();
    auto title = clean(a.rest(), "Enunciado");
    auto all = hypotheses(c.workspace, p);
    auto prefix = objective ? "O" : "H";
    int n = 1;
    for (auto& h : all) n = std::max(n, id_number(h.id, prefix) + 1);
    auto id = numbered(prefix, n);
    auto target = text::upper(a.get("objetivo"));
    if (!target.empty() &&
        std::none_of(all.begin(), all.end(), [&](auto& h) { return h.objective_record && h.id == target; }))
        throw Error("Objetivo não encontrado: " + target);
    auto file = safe(c.workspace, p, hypotheses_file);
    auto raw = get_body(c.workspace, p, hypotheses_file, "#+TITLE: Objetivos e hipóteses\n");
    append(raw, "* " + id + " " + title + "\n:PROPERTIES:\n:ID: " + id + "\n:OBJETIVO: " + target +
                    "\n:SITUACAO: " + (objective ? "em planejamento" : "em aberto") + "\n:END:\n");
    save_new_or_existing(file, raw);
    record_change(c, "Investigatio: " + id + " " + title, {std::string(hypotheses_file)});
    return changed("Registro criado: " + id);
}
Result hypothesis_state(Context& c, const Arguments& a) {
    auto p = c.need_project(), id = text::upper(a.word(0)), state = text::fold(a.word(1));
    if (state != "em aberto" && state != "corroborada" && state != "não corroborada" && state != "refutada" &&
        state != "refutada crítica")
        throw Error("Situação: em aberto, corroborada, não corroborada, refutada ou refutada crítica.");
    auto all = hypotheses(c.workspace, p);
    if (std::none_of(all.begin(), all.end(), [&](auto& h) { return !h.objective_record && h.id == id; }))
        throw Error("Hipótese não encontrada.");
    auto file = safe(c.workspace, p, hypotheses_file);
    const files::Loaded before = files::load_for_change(file);
    if (before.missing()) throw Error("Arquivo ausente: " + files::name(file));
    auto raw = before.bytes;
    auto start = raw.find("\n* " + id + " ");
    if (start == raw.npos) throw Error("Registro não encontrado.");
    auto end = raw.find("\n* ", start + 1);
    auto pos = raw.find("\n:SITUACAO:", start);
    if (pos == raw.npos || pos >= end) throw Error("Propriedade SITUACAO ausente.");
    auto line_end = raw.find('\n', pos + 1);
    raw.replace(pos + 1, line_end - pos - 1, ":SITUACAO: " + state);
    files::replace(file, raw, before);
    record_change(c, "Investigatio: situação de " + id, {std::string(hypotheses_file)});
    return changed("Hipótese atualizada: " + id);
}
Result new_experiment(Context& c, const Arguments& a) {
    auto p = c.need_project(), title = clean(a.rest(), "Título"), hyp = text::upper(a.get("hipotese"));
    auto all = hypotheses(c.workspace, p);
    if (!hyp.empty() &&
        std::none_of(all.begin(), all.end(), [&](auto& h) { return !h.objective_record && h.id == hyp; }))
        throw Error("Hipótese não encontrada: " + hyp);
    int n = 1;
    for (auto& e : experiments(c.workspace, p)) n = std::max(n, id_number(e.id, "EXP") + 1);
    auto id = numbered("EXP", n), path = exp_path(id), folder = exp_folder(id);
    auto deadline = a.get("prazo");
    if (!deadline.empty()) {
        auto date = Date::parse(deadline, Moment::now().date);
        if (!date) throw Error("Prazo experimental inválido.");
        deadline = date->iso();
    }
    auto seed = clean(a.get("seed", "42"), "Seed");
    if (seed.find_first_not_of("0123456789") != seed.npos || seed.size() > 9)
        throw Error("Seed: informe um inteiro de até 9 dígitos.");
    auto env = clean(a.get("python", "python3"), "Interpretador"),
         baseline = clean(a.get("baseline"), "Baseline", false);
    const std::string kind = kind_key(a.get("tipo"));
    if (kind.empty()) throw UsageError("Tipo de investigação: " + kinds_list() + ".");
    // A qualitative or theoretical study has a protocol and no code, unless the person asks for it.
    const bool code = kind_has_code(kind) ? !a.has("sem-codigo") : a.has("jupyter");
    std::string entry = !code ? "nenhuma" : a.has("jupyter") ? "experimento.ipynb" : "experimento.py";
    std::string raw = "#+TITLE: " + title + "\n#+ID: " + id + "\n#+TIPO_INVESTIGACAO: " + kind +
                      "\n#+HIPOTESE: " + hyp + "\n#+BASELINE: " + baseline + "\n#+SEED: " + seed +
                      "\n#+AMBIENTE: " + env + "\n#+ENTRADA: " + entry + "\n#+PRAZO: " + deadline +
                      "\n#+SITUACAO: planejado\n#+RETIRADO: nao\n\n" + protocol_template(kind, a.get("protocolo"));
    auto dir = safe(c.workspace, p, folder);
    files::make_directories(files::parent(dir));
    if (!files::make_directory(dir)) throw Error("Diretório experimental já existente.");
    try {
        if (!code) {
        } else if (a.has("jupyter")) {
            Json cells = Json::array(), src = Json::array();
            for (auto& l : text::lines(template_code())) src.push(l + "\n");
            cells.push(Json::object()
                           .set("cell_type", "code")
                           .set("execution_count", Json{})
                           .set("metadata", Json::object())
                           .set("outputs", Json::array())
                           .set("source", src));
            auto nb = Json::object()
                          .set("cells", cells)
                          .set("metadata", Json::object().set("kernelspec", Json::object()
                                                                                .set("display_name", "Python 3")
                                                                                .set("language", "python")
                                                                                .set("name", "python3")))
                          .set("nbformat", 4)
                          .set("nbformat_minor", 4);
            files::write_new(files::join(dir, entry), nb.dump() + "\n");
        } else
            files::write_new(files::join(dir, entry), template_code());
        files::write_new(safe(c.workspace, p, path), raw);
    } catch (...) {
        files::remove_tree(dir);
        throw;
    }
    std::vector<std::string> made = {path};
    if (code) made.push_back(folder + "/" + entry);
    record_change(c, "Investigatio: novo experimento " + id, made);
    synchronize(c);
    return changed("Experimento criado: " + id, c.interactive ? c.project + "/experimento/" + id : "");
}
// The files of a run's folder that say what its environment depends on.
bool dependency_file(std::string_view name) {
    return name == "requirements.txt" || (name.starts_with("requirements") && name.ends_with(".txt")) ||
           name == "environment.yml" || name == "environment.yaml" || name == "pyproject.toml" ||
           name == "Pipfile.lock" || name == "poetry.lock" || name == "uv.lock" || name == "conda-lock.yml";
}
std::string system_name() {
    struct utsname u {};
    if (::uname(&u) != 0) return {};
    return std::string(u.sysname) + " " + u.release + " " + u.machine;
}
Result worker(Context& c, const Arguments& a) {
    auto p = c.need_project(), root = base(c.workspace, p);
    auto e = get(c.workspace, p, a.word(0));
    auto token = a.get("token"), lock = safe(c.workspace, p, lock_path(e));
    if (token.empty() || !valid_id(token, "run") || !files::is_file(lock) || text::trim(read(lock)) != token)
        throw Error("Execução não reservada.");
    auto run = e.folder + "/execucoes/" + token, runfull = safe(c.workspace, p, run);
    std::vector<std::string> versions{e.path};
    const bool local = a.has("local");
    // A run of a batch keeps its results in its own folder: which run's results are the experiment's is chosen
    // afterwards (investigatio execucao ativa), never by the order in which a batch happened to end.
    const bool publish = !a.has("sem-publicar");
    const std::string profile = local ? "local" : "isolado";
    Manifest m;
    m.run = token;
    m.profile = profile;
    m.started = iso_now();
    m.batch = a.get("lote");
    m.seed = a.get("semente", e.seed);
    if (m.seed.empty() || m.seed.size() > 9 || m.seed.find_first_not_of("0123456789") != std::string::npos)
        throw UsageError("Semente: um inteiro de até 9 dígitos.");
    m.entry = e.entry;
    const auto clock_start = std::chrono::steady_clock::now();
    Json state = Json::object()
                     .set("execucao", token)
                     .set("experimento", e.id)
                     .set("projeto", p)
                     .set("perfil", profile)
                     .set("inicio", m.started)
                     .set("processo", static_cast<long long>(::getpid()))
                     .set("inicio_processo", started_at(::getpid()))
                     .set("estado", "executando");
    if (!m.batch.empty()) state.set("lote", m.batch);
    struct Handlers {
        struct sigaction term {
        }, interrupt{};
        Handlers() {
            cancelled_run = false;
            struct sigaction on {};
            on.sa_handler = on_cancel;
            ::sigemptyset(&on.sa_mask);
            ::sigaction(SIGTERM, &on, &term);
            ::sigaction(SIGINT, &on, &interrupt);
        }
        ~Handlers() {
            ::sigaction(SIGTERM, &term, nullptr);
            ::sigaction(SIGINT, &interrupt, nullptr);
        }
    } handlers;
    std::string log, metadata, final = "falhou";
    std::vector<std::pair<std::string, std::string>> published;  // name, content: what goes to the canonical place
    std::vector<std::pair<std::string, std::string>> retired;    // canonical path, SHA-256 of the copy kept
    bool truncated = false;
    int code = 1;
    try {
        if (!files::make_directory(runfull)) throw Error("Identificador de execução já existe.");
        files::write_new(safe(c.workspace, p, state_path(e, token)), state.dump() + "\n");
        versions.push_back(state_path(e, token));
        // The protocol as the run began: its SHA-256, the frozen version in force, the parameters it declares.
        const files::Loaded protocol_then = files::load(safe(c.workspace, p, e.path));
        if (!protocol_then.ok()) throw Error("Protocolo ilegível: " + e.path + " (" + protocol_then.reason() + ").");
        m.protocol_sha256 = sha256(protocol_then.bytes);
        const Analysis analysis = analysis_of(c.workspace, p, e, protocol_then.bytes);
        m.preregistration = analysis.preregistration;
        m.analysis = analysis.kind;
        m.analysis_reason = analysis.reason;
        m.parameters = parameters_for(design_of(protocol_then.bytes), a.get("parametros"));
        m.external_data = header(protocol_then.bytes, "DADOS_EXTERNOS");
        auto src = safe(c.workspace, p, e.folder);
        std::vector<std::string> inputs;
        collect_inputs(src, "", inputs);
        std::sort(inputs.begin(), inputs.end());
        uintmax_t total = 0;
        for (auto& rel : inputs) {
            auto from = files::safe(src, rel), to = files::safe(runfull, rel);
            auto st = files::stat(from);
            if (!st || !st->regular || st->size > 64 * 1024 * 1024 || total + st->size > 64 * 1024 * 1024)
                throw Error("Entradas ultrapassam 64 MiB.");
            total += st->size;
            // Read beneath the experiment's folder: a folder swapped for a link meanwhile is refused, never followed.
            const files::Loaded captured = files::load_beneath(src, rel, 64 * 1024 * 1024);
            if (!captured.ok()) throw Error("Entrada ilegível: " + rel + " (" + captured.reason() + ").");
            const std::string& raw = captured.bytes;
            if (raw.size() != st->size) throw Error("Entrada alterada durante a captura: " + rel);
            files::make_directories(files::parent(to));
            files::write_new(to, raw);
            const FileItem item{rel, sha256(raw), raw.size(), st->modified_ns};
            metadata += "  - SHA-256 " + item.sha256 + "  " + rel + "\n";
            m.inputs.push_back(item);
            if (dependency_file(files::name(rel))) m.dependencies.push_back(item);
            versions.push_back(run + "/" + rel);
        }
        // The parameters, explicit for the script: a file beside it and the environment, never an edit to it.
        Json parameters = Json::object();
        for (const auto& [name, value] : m.parameters) parameters.set(name, value);
        if (!m.parameters.empty()) {
            files::write_new(files::join(runfull, "parametros.json"), parameters.dump() + "\n");
            versions.push_back(run + "/parametros.json");
        }
        auto prog = process::which(e.environment.empty() ? "python3" : e.environment);
        if (prog.empty()) throw Error("Interpretador Python não encontrado: " + e.environment);
        m.interpreter = home_relative(prog);
        // The interpreter says its version where the run happens: inside the isolation, in the isolated profile.
        {
            isolamento::Job probe;
            probe.argv = {prog, "--version"};
            probe.work = runfull;
            probe.limits.wall = std::chrono::seconds(60);
            if (!text::starts_with(prog, "/usr/")) probe.read_only.push_back(files::parent(files::parent(prog)));
            const process::Output v = local ? isolamento::run_local(probe) : isolamento::run(probe);
            if (!v.ok()) throw Error("Não foi possível consultar a versão do interpretador.");
            m.interpreter_version = text::trim(v.out.empty() ? v.err : v.out);
        }
        if (!local)
            if (const std::string bwrap = process::which("bwrap"); !bwrap.empty()) {
                const process::Output v = process::capture({bwrap, "--version"}, {}, {}, 4096);
                m.isolation = v.ok() ? text::trim(v.out) : "bubblewrap";
            }
        if (local) m.isolation = "nenhum: perfil local, a pedido";
        auto git = process::git({"git", "-C", root, "rev-parse", "HEAD"}, {}, {}, 4096);
        if (git.ok()) {
            m.commit = text::trim(git.out);
            const process::Output st =
                process::git({"git", "-C", root, "status", "--porcelain", "--untracked-files=no"}, {}, {}, 1 << 20);
            m.pending_changes = st.ok() && !text::trim(st.out).empty();
        }
        m.system = system_name();
        std::string named;
        for (const auto& [name, value] : m.parameters) named += (named.empty() ? "" : ", ") + name + "=" + value;
        metadata =
            "  - Data: " + iso_now() + "\n  - Git: " +
            (m.commit.empty() ? std::string("sem histórico")
                              : m.commit + (m.pending_changes ? " (com alterações não registradas)" : "")) +
            "\n  - Python: " + m.interpreter_version + "\n  - Seed: " + m.seed +
            (named.empty() ? std::string() : "\n  - Parâmetros: " + named) + "\n  - Análise: " + m.analysis + " (" +
            m.analysis_reason + ")" + "\n  - Perfil: " +
            (local ? std::string("local, sem isolamento, a pedido") : std::string("isolado (Bubblewrap), sem rede")) +
            "\n" + metadata;
        auto entry = files::safe(runfull, e.entry);
        if (!files::is_file(entry)) throw Error("Entrada do experimento ausente.");
        std::vector<std::string> argv;
        if (files::extension(entry) == ".py")
            argv = {prog, entry};
        else if (files::extension(entry) == ".ipynb")
            argv = {prog,       "-m",        "jupyter",  "nbconvert",       "--to",
                    "notebook", "--execute", "--output", "resultado.ipynb", entry};
        else
            throw Error("Entrada deve ser .py ou .ipynb.");
        isolamento::Job job;
        job.argv = argv;
        job.work = runfull;
        job.cancel = &cancelled_run;
        job.env = {{"STUDIUM_SEED", m.seed},
                   {"PYTHONHASHSEED", m.seed},
                   {"PYTHONDONTWRITEBYTECODE", "1"},
                   {"MPLBACKEND", "Agg"},
                   {"STUDIUM_PARAMETROS", parameters.dump(0)}};
        for (const auto& [name, value] : m.parameters)
            job.env.emplace_back("STUDIUM_PARAM_" + text::upper(name), value);
        // Inside, the inputs copied for the run are read-only; the interpreter's own folder (a virtual
        // environment) and the person's packages (~/.local/lib) are seen, read-only; nothing else of the home.
        for (const std::string& rel : inputs) job.read_only.push_back(files::safe(runfull, rel));
        if (!m.parameters.empty()) job.read_only.push_back(files::join(runfull, "parametros.json"));
        if (!text::starts_with(prog, "/usr/")) job.read_only.push_back(files::parent(files::parent(prog)));
        if (files::is_directory(files::join(files::home(), ".local/lib"))) {
            job.read_only.push_back(files::join(files::home(), ".local/lib"));
            job.env.emplace_back("PYTHONUSERBASE", files::join(files::home(), ".local"));
        }
        auto o = local ? isolamento::run_local(job) : isolamento::run(job);
        code = o.code;
        truncated = o.truncated;
        log = o.out + "\n" + o.err;
        if (o.ending == process::Ending::cancelled) {
            final = "cancelado";
            throw Error("Execução cancelada.");
        }
        if (o.ending == process::Ending::timed_out)
            throw Error("A execução passou do limite de " + std::to_string(job.limits.wall.count() / 60) +
                        " minutos e foi encerrada.");
        if (!o.ok()) throw Error("Processo " + o.reason() + ".");
        // Everything the run left, together, within the limits; nothing but files and folders.
        const isolamento::Usage used = isolamento::measure(runfull);
        if (used.strange) throw Error("A execução deixou um vínculo ou arquivo especial na pasta; nada foi publicado.");
        if (used.bytes > job.limits.outputs || used.files > job.limits.output_files)
            throw Error("As saídas passam do limite (" + text::size(used.bytes) + ", " +
                        text::count(static_cast<long>(used.files), "arquivo", "arquivos") + "); nada foi publicado.");
        // The results are checked before anything is published: a file that says something impossible fails the run.
        const resultados::Results results = resultados::read(runfull);
        for (const std::string& note : results.notes) log += "\nResultados: " + note;
        m.results_file = results.file;
        m.results_version = results.version;
        std::vector<std::pair<std::string, std::string>> outputs;
        for (auto& f : files::list(runfull))
            if (output_name(f.name)) {
                if (f.link || !f.regular || f.size > 64 * 1024 * 1024) throw Error("Artefato inválido: " + f.name);
                auto raw = files::read(files::safe(runfull, f.name), 64 * 1024 * 1024);
                if (raw.size() != f.size) throw Error("Artefato incompleto: " + f.name);
                m.outputs.push_back({f.name, sha256(raw), raw.size(), 0});
                outputs.emplace_back(f.name, std::move(raw));
            }
        std::sort(m.outputs.begin(), m.outputs.end(), [](auto& x, auto& y) { return x.path < y.path; });
        for (auto& [name, raw] : outputs) versions.push_back(run + "/" + name);
        // Only validated outputs are published, together with the protocol, below. A canonical output this run
        // did not make is retired: first copied, verified, into the run folder, which is never changed again.
        if (publish) {
            for (auto& [name, raw] : outputs) versions.push_back(e.folder + "/" + name);
            for (auto& f : files::list(src))
                if (f.regular && output_name(f.name) &&
                    std::none_of(outputs.begin(), outputs.end(), [&](auto& x) { return x.first == f.name; }) &&
                    f.name != "resultado.ipynb") {
                    auto previous = run + "/anteriores/" + f.name;
                    files::make_directories(files::parent(safe(c.workspace, p, previous)));
                    const files::Copied copy = files::copy_verified(safe(c.workspace, p, e.folder + "/" + f.name),
                                                                    safe(c.workspace, p, previous));
                    retired.emplace_back(e.folder + "/" + f.name, copy.sha256);
                    versions.push_back(e.folder + "/" + f.name);
                    versions.push_back(previous);
                }
            published = std::move(outputs);
        }
        final = "executado";
    } catch (const std::exception& ex) {
        log += "\n" + std::string(ex.what()) + "\n";
        m.error = text::clip(text::printable(ex.what()), 1000);
    }
    m.ended = iso_now();
    m.seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - clock_start).count();
    m.code = code;
    m.state = final;
    m.published = publish && final == "executado";
    // The state of the run says what it ended as only once that is true everywhere: after the protocol and the
    // results went in together, or after nothing went in.
    const bool recorded = files::is_directory(runfull) && files::exists(safe(c.workspace, p, state_path(e, token)));
    bool committed = false;
    const auto finish = [&](const std::string& how) {
        if (!recorded) return;
        state.erase("etapa");
        state.set("estado", how).set("fim", iso_now()).set("codigo", code).set("publicado", committed && m.published);
        write_state(c.workspace, p, e, token, state);
    };
    try {
        if (files::is_directory(runfull)) {
            files::write_new(files::safe(runfull, "execucao.log"), log + (truncated ? "\nSaída truncada.\n" : ""));
            versions.push_back(run + "/execucao.log");
        }
        // From here on the run only publishes: a cancellation waits for it (investigatio experimento cancela),
        // since cutting the renames in the middle would leave the work to recuperacao.
        if (recorded) {
            state.set("etapa", "publicando");
            write_state(c.workspace, p, e, token, state);
        }
        auto full = safe(c.workspace, p, e.path);
        const files::Loaded protocol = files::load_for_change(full);
        if (protocol.missing()) throw Error("Protocolo do experimento ausente: " + e.path);
        auto raw = set_header(protocol.bytes, "SITUACAO", final);
        raw = set_header(raw, "ULTIMA_EXECUCAO", m.ended);
        raw = set_header(raw, "ULTIMO_CODIGO", std::to_string(code));
        if (m.published) raw = set_header(raw, "EXECUCAO_ATIVA", token);
        std::string entry = "** Execução " + token + " · " + final + (m.batch.empty() ? "" : " · lote " + m.batch) +
                            "\n" + metadata + "  - Saída: " + std::to_string(code) +
                            "\n  - Registro: [[file:" + files::name(e.folder) + "/execucoes/" + token +
                            "/execucao.log]]\n";
        if (recorded)
            entry += "  - Manifesto: [[file:" + files::name(e.folder) + "/execucoes/" + token + "/manifesto.json]]\n";
        if (final == "executado" && !m.published)
            entry +=
                "  - Resultados na pasta da execução; não são os do experimento até: investigatio execucao ativa " +
                e.id + " " + token + "\n";
        auto summary = raw.find("\n* Resumo dos resultados");
        if (summary == raw.npos)
            append(raw, entry);
        else
            raw.insert(summary, "\n" + entry);
        // The protocol, the manifest and the canonical results change together, or none of them (a transaction,
        // with a journal): the results the experiment shows are always those of one whole run.
        Transaction tx("Investigatio: execução " + token + " de " + e.id, p);
        tx.write(full, raw, protocol);
        if (recorded) {
            const std::string where = files::safe(runfull, "manifesto.json");
            tx.write(where, manifest_json(m, e, p).dump() + "\n", files::load_for_change(where, 1 << 20));
            versions.push_back(run + "/manifesto.json");
        }
        for (auto& [name, content] : published) {
            const std::string to = safe(c.workspace, p, e.folder + "/" + name);
            tx.write(to, std::move(content), files::load_for_change(to, 64 * 1024 * 1024));
        }
        tx.commit();
        committed = true;
        // A retired output leaves its place only while it is still what was copied.
        for (const auto& [path, sha] : retired) {
            const std::string place = safe(c.workspace, p, path);
            const files::Loaded now = files::load(place, 64 * 1024 * 1024);
            if (now.ok() && sha256(now.bytes) == sha) files::remove_file(place);
        }
        finish(final);
        files::remove_file(lock);
        record_change(c, "Investigatio: execução " + e.id + " " + final, versions);
    } catch (const std::exception& failure) {
        // Once the protocol and the results went in together, they stand: what failed afterwards is only the
        // bookkeeping of the run, and the protocol keeps saying how it ended.
        if (committed) {
            try {
                finish(final);
            } catch (...) {}
            files::remove_file(lock);
            throw Error(std::string("Os resultados de ") + e.id + " entraram no projeto (" + final +
                        "), mas o registro da execução ficou incompleto: " + failure.what());
        }
        // An operation cut in the middle of its renames is finished by recuperacao, and nothing writes over its
        // files meanwhile; otherwise nothing of the run went in, and the protocol says it failed.
        const bool half = pending(c.workspace, safe(c.workspace, p, e.path));
        if (!half) try {
                set_protocol(c.workspace, p, e, "SITUACAO", "falhou");
            } catch (...) {}
        try {
            finish(half ? "interrompido" : "falhou");
        } catch (...) {}
        files::remove_file(lock);
        throw;
    }
    auto r = changed(e.id + ": " + final +
                     (final == "executado" && !m.published ? ", resultados na pasta da execução." : "."));
    r.status = final == "executado" ? 0 : 1;
    return r;
}
}  // namespace
Result detail::worker_run(Context& c, const Arguments& a) { return worker(c, a); }
namespace {
// A run whose process is gone: recorded as interrupted (or cancelled), its reservation released. Nothing of it
// was published: that happens only at the end of a run that went well.
std::string settle_orphan(Context& c, const std::string& p, const Experiment& e, const Run& r, const char* how) {
    std::vector<std::string> paths{e.path};
    if (valid_id(r.token, "run") && files::exists(safe(c.workspace, p, state_path(e, r.token)))) {
        const files::Loaded l = files::load_for_change(safe(c.workspace, p, state_path(e, r.token)), 65536);
        Json j = Json::object();
        try {
            j = Json::parse_strict(l.bytes);
        } catch (const Error&) {}
        j.set("estado", how).set("fim", iso_now());
        write_state(c.workspace, p, e, r.token, j);
        paths.push_back(state_path(e, r.token));
    }
    set_protocol(c.workspace, p, e, "SITUACAO", how);
    files::remove_file(safe(c.workspace, p, lock_path(e)));
    record_change(c, "Investigatio: execução " + e.id + " " + how, paths);
    return r.token.empty() ? std::string("a execução anterior") : "a execução " + r.token;
}

Result start(Context& c, const Arguments& a) {
    auto p = c.need_project();
    auto e = get(c.workspace, p, a.word(0));
    if (e.retired) throw Error("Experimento retirado.");
    if (e.entry == "nenhuma")
        throw Error(e.id + " é um " + kind_label(kind_key(e.kind)) + ", só com protocolo: não há código a executar.");
    // The parameters are checked before anything is reserved: a wrong one costs nothing.
    parameters_for(design_of(read(safe(c.workspace, p, e.path))), a.get("parametros"));
    const bool local = a.has("local");
    if (!local) {
        if (const std::string why = isolamento::missing(); !why.empty())
            throw Error("A execução isolada não é possível: " + why +
                        ". Nada foi executado. Para rodar sem isolamento, com as suas permissões: "
                        "investigatio experimento roda " +
                        e.id + " --local");
    } else if (received(c.workspace, p) && !a.has("confirmar")) {
        throw Error("Este projeto veio de uma cópia: sem isolamento, o código dele roda com as suas permissões, "
                    "seus arquivos e a rede. Leia-o antes; para rodar assim mesmo: investigatio experimento roda " +
                    e.id + " --local --confirmar");
    }
    std::string earlier;
    if (const Run r = run_status(c.workspace, p, e); r.state == Run::State::running)
        throw Error("Já existe uma execução em andamento: " + r.token +
                    ". Para encerrá-la: investigatio experimento "
                    "cancela " +
                    e.id + " --confirmar");
    else if (r.state == Run::State::orphaned)
        earlier = " " + settle_orphan(c, p, e, r, "interrompido") +
                  ", cujo processo já não existia, ficou "
                  "registrada como interrompida.";
    auto dir = safe(c.workspace, p, e.folder + "/execucoes");
    files::make_directories(dir);
    int n = 1;
    for (auto& f : files::list(dir))
        if (f.directory) n = std::max(n, id_number(f.name, "run") + 1);
    auto token = numbered("run", n);
    auto lock = safe(c.workspace, p, lock_path(e));
    files::write_new(lock, token + "\n");
    try {
        set_protocol(c.workspace, p, e, "SITUACAO", "em execução");
    } catch (...) {
        files::remove_file(lock);
        throw;
    }
    // In the shell the run happens here, and the worker settles the protocol and the lock itself, also on failure.
    if (a.has("aguardar")) {
        Arguments w{{e.id}, {{"token", token}}};
        if (local) w.options["local"] = "sim";
        if (a.has("parametros")) w.options["parametros"] = a.get("parametros");
        Result r = worker(c, w);
        if (!earlier.empty()) r.message += earlier;
        return r;
    }
    try {
        // The worker is a separate Studium process so closing the TUI does not terminate the experiment.
        std::string executable;
#ifdef __linux__
        char self[4096];
        auto len = ::readlink("/proc/self/exe", self, sizeof self);
        if (len > 0 && len < int(sizeof self)) executable.assign(self, size_t(len));
#endif
        if (executable.empty()) executable = process::which("studium");
        if (executable.empty()) throw Error("Executável do Studium indisponível.");
        std::vector<std::string> argv = {executable,     "--root",      c.workspace.root(), "-p", p,
                                         "investigatio", "experimento", "worker",           e.id, "--token",
                                         token};
        if (local) argv.emplace_back("--local");
        if (a.has("parametros")) argv.insert(argv.end(), {"--parametros", a.get("parametros")});
        process::background(argv);
    } catch (...) {
        files::remove_file(lock);
        set_protocol(c.workspace, p, e, "SITUACAO", "falhou");
        throw;
    }
    return changed("Execução iniciada: " + e.id + (local ? ", no perfil local, sem isolamento." : ", isolada.") +
                   earlier);
}

// Ends the run in course (SIGTERM to its worker, which ends the program and records the run as cancelled; SIGKILL
// if it does not answer in 15 seconds), or settles an orphan.
Result cancel(Context& c, const Arguments& a) {
    auto p = c.need_project();
    auto e = get(c.workspace, p, a.word(0));
    const Run r = run_status(c.workspace, p, e);
    if (r.state == Run::State::idle) throw Error("Nenhuma execução em andamento em " + e.id + ".");
    if (!a.has("confirmar"))
        throw Error("Cancelar a execução " + r.token + " de " + e.id +
                    "? O que ela já produziu não é publicado. Repita com --confirmar.");
    return changed(cancel_run(c, p, e.id));
}
}  // namespace
std::string cancel_run(Context& c, const std::string& p, const std::string& experiment) {
    const Experiment e = get(c.workspace, p, experiment);
    Run r = run_status(c.workspace, p, e);
    // Reserved a moment ago, its process still starting: it says who it is within a few seconds.
    for (int i = 0; i < 100 && r.state == Run::State::running && r.pid <= 0; ++i) {
        ::usleep(100000);
        r = run_status(c.workspace, p, e);
    }
    if (r.state == Run::State::idle) throw Error("Nenhuma execução em andamento em " + e.id + ".");
    if (r.state == Run::State::orphaned)
        return "Nenhum processo a encerrar: " + settle_orphan(c, p, e, r, "interrompido") +
               " ficou registrada como interrompida.";
    if (r.pid <= 0) throw Error("A execução " + r.token + " ainda está começando; tente de novo em instantes.");
    if (r.publishing)
        throw Error("A execução " + r.token + " de " + e.id +
                    " já terminou e está gravando os resultados; essa etapa não se interrompe.");
    ::kill(static_cast<pid_t>(r.pid), SIGTERM);
    // The program and what it started end at once; publishing what the run made is never cut in the middle.
    for (int waited = 0, publishing = 0; waited < 150 && publishing < 600;) {
        const Run now = run_status(c.workspace, p, e);
        if (now.state != Run::State::running) break;
        ++(now.publishing ? publishing : waited);
        ::usleep(100000);
    }
    if (const Run now = run_status(c.workspace, p, e); now.state == Run::State::running && !now.publishing) {
        ::kill(static_cast<pid_t>(r.pid), SIGKILL);
        ::usleep(200000);
    }
    const Run after = run_status(c.workspace, p, e);
    if (after.state == Run::State::running)
        return "A execução " + r.token + " de " + e.id + " continua gravando os resultados que já tinha.";
    if (after.state != Run::State::idle) settle_orphan(c, p, e, after, "cancelado");
    return "Execução " + r.token + " de " + e.id + " cancelada; nada dela foi publicado.";
}
std::vector<RunRecord> runs(const Workspace& w, size_t finished) {
    std::vector<RunRecord> current, ended;
    for (const Project& project : w.projects()) {
        std::vector<Experiment> all;
        try {
            all = experiments(w, project.id);
        } catch (const Error&) {
            continue;  // a project that cannot be read says so on its own screens
        }
        for (const Experiment& e : all) {
            const Run now = run_status(w, project.id, e);
            const std::string folder = files::join(w.project_path(project.id), e.folder + "/execucoes");
            if (!files::is_directory(folder) || files::is_link(folder)) continue;
            for (const files::Entry& f : files::list(folder)) {
                if (!f.directory || f.link || !valid_id(f.name, "run")) continue;
                RunRecord r;
                r.project = project.id;
                r.experiment = e.id;
                r.title = e.title;
                r.token = f.name;
                const files::Loaded l = files::load(files::join(folder, f.name + "/estado.json"), 65536);
                if (l.ok()) try {
                        const Json j = Json::parse_strict(l.bytes);
                        r.state = j.str("estado");
                        r.profile = j.str("perfil");
                        r.started = j.str("inicio");
                        r.ended = j.str("fim");
                        r.code = j.num("codigo");
                    } catch (const Error&) {}
                r.current = now.state != Run::State::idle && now.token == f.name;
                if (r.current)
                    r.state = now.state == Run::State::orphaned ? "órfã"
                              : now.publishing                  ? "publicando"
                                                                : "em execução";
                else if (r.state.empty() || r.state == "executando")
                    r.state = "interrompido";  // nobody holds it and it never said how it ended
                const std::string log = e.folder + "/execucoes/" + f.name + "/execucao.log";
                if (files::is_file(files::join(w.project_path(project.id), log))) r.log = log;
                (r.current ? current : ended).push_back(std::move(r));
            }
        }
    }
    const auto newest = [](const RunRecord& a, const RunRecord& b) {
        return a.started != b.started ? a.started > b.started : a.token > b.token;
    };
    std::sort(current.begin(), current.end(), newest);
    std::sort(ended.begin(), ended.end(), newest);
    if (ended.size() > finished) ended.resize(finished);
    current.insert(current.end(), ended.begin(), ended.end());
    return current;
}
std::string run_state(const Workspace& w, const std::string& p, const Experiment& e) {
    const Run r = run_status(w, p, e);
    return r.state == Run::State::running ? "em execução" : r.state == Run::State::orphaned ? "órfã" : "";
}
std::vector<Command> commands() {
    std::vector<Command> out = {
        {"investigatio objetivo novo",
         "",
         "<enunciado>",
         "Registra objetivo científico",
         {},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) { return new_hypothesis(c, a, true); }},
        {"investigatio hipotese nova",
         "",
         "<enunciado>",
         "Registra hipótese científica",
         {{"objetivo", "", "<id>", "objetivo vinculado"}},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) { return new_hypothesis(c, a, false); }},
        {"investigatio hipotese estado",
         "",
         "<id> <situação>",
         "Classifica hipótese mediante avaliação humana",
         {},
         Scope::Everywhere,
         hypothesis_state},
        {"investigatio experimento novo",
         "",
         "<título>",
         "Cria protocolo e entrada experimental",
         {{"hipotese", "", "<id>", "hipótese vinculada"},
          {"jupyter", "", "", "cria notebook"},
          {"prazo", "", "<data>", "prazo experimental"},
          {"baseline", "", "<texto>", "referência ou método de comparação"},
          {"seed", "", "<n>", "semente aleatória"},
          {"python", "", "<executável>", "interpretador Python"},
          {"protocolo", "", "<texto>", "protocolo inicial"},
          {"tipo", "", "<tipo>", "bancada, simulacao, secundaria, replicacao, qualitativo ou teorico"},
          {"sem-codigo", "", "", "só o protocolo, sem script"}},
         Scope::Everywhere,
         new_experiment},
        {"investigatio experimento roda",
         "",
         "<id>",
         "Executa o experimento em segundo plano, isolado: sem rede, sem a sua pasta pessoal",
         {{"aguardar", "", "", "aguarda conclusão no shell"},
          {"local", "", "", "perfil local: sem isolamento, com as suas permissões (para hardware, por exemplo)"},
          {"confirmar", "", "", "confirma o perfil local num projeto que veio de uma cópia"},
          {"parametros", "", "<nome=valor;...>", "os parâmetros desta execução, entre os do protocolo"}},
         Scope::Everywhere,
         start,
         {.background = [](const Arguments& a) { return a.has("aguardar"); }}},
        {"investigatio experimento cancela",
         "",
         "<id>",
         "Encerra a execução em andamento; nada dela é publicado",
         {{"confirmar", "", "", "cancela de fato"}},
         Scope::Everywhere,
         cancel},
        {"investigatio experimento worker",
         "",
         "<id>",
         "Processa uma execução previamente reservada",
         {{"token", "", "<id>", "reserva da execução"},
          {"local", "", "", "perfil local"},
          {"parametros", "", "<nome=valor;...>", "parâmetros"},
          {"semente", "", "<n>", "semente desta execução"},
          {"sem-publicar", "", "", "os resultados ficam na pasta da execução"},
          {"lote", "", "<lote>", "o lote da execução"}},
         Scope::Shell,
         worker},
        {"investigatio experimento lista",
         "",
         "",
         "Lista protocolos e situações",
         {},
         Scope::Everywhere,
         [](Context& c, const Arguments&) {
             Result r;
             r.heads = {"ID", "Título", "Hipótese", "Situação", "Prazo"};
             r.json = Json::array();
             for (auto& e : experiments(c.workspace, c.need_project())) {
                 auto st = e.retired ? "retirado" : e.status;
                 r.rows.push_back({e.id, e.title, e.hypothesis, st, e.deadline});
                 r.json.push(Json::object()
                                 .set("id", e.id)
                                 .set("titulo", e.title)
                                 .set("hipotese", e.hypothesis)
                                 .set("situacao", st)
                                 .set("prazo", e.deadline)
                                 .set("arquivo", e.path));
             }
             return r;
         }},
        {"investigatio experimento prazo",
         "",
         "<id> <data>",
         "Define prazo e atualiza agenda",
         {},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             auto p = c.need_project();
             auto e = get(c.workspace, p, a.word(0));
             auto date = Date::parse(a.word(1), Moment::now().date);
             if (!date) throw Error("Data inválida.");
             set_protocol(c.workspace, p, e, "PRAZO", date->iso());
             record_change(c, "Investigatio: prazo " + e.id, {e.path});
             synchronize(c);
             return changed("Prazo atualizado: " + e.id);
         }},
        {"investigatio agenda sincroniza",
         "",
         "",
         "Sincroniza os prazos dos protocolos com a agenda",
         {},
         Scope::Everywhere,
         [](Context& c, const Arguments&) {
             return changed(synchronize(c) ? "Agenda sincronizada." : "Agenda sem alterações.");
         }},
        {"investigatio experimento retira",
         "",
         "<id>",
         "Retira protocolo preservando todos os arquivos",
         {{"confirmar", "", "", "confirma retirada"}},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             if (!a.has("confirmar")) throw Error("Confirme com --confirmar.");
             auto p = c.need_project();
             auto e = get(c.workspace, p, a.word(0));
             if (running(c.workspace, p, e)) throw Error("Experimento em execução.");
             set_protocol(c.workspace, p, e, "RETIRADO", "sim");
             record_change(c, "Investigatio: retirar " + e.id, {e.path});
             synchronize(c);
             return changed("Experimento retirado: " + e.id);
         }},
        {"investigatio experimento restaura",
         "",
         "<id>",
         "Restaura protocolo retirado",
         {{"confirmar", "", "", "confirma restauração"}},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             if (!a.has("confirmar")) throw Error("Confirme com --confirmar.");
             auto p = c.need_project();
             auto e = get(c.workspace, p, a.word(0));
             set_protocol(c.workspace, p, e, "RETIRADO", "nao");
             if (e.retired && !e.deadline.empty()) {
                 Agenda agenda(base(c.workspace, p));
                 agenda.load();
                 auto link = "[[file:../" + e.path + "][" + e.id + "]]";
                 for (auto& item : agenda.entries())
                     if (item.path == Agenda::kFile && item.note == link && item.done) {
                         agenda.toggle_done(item);
                         record_change(c, "Investigatio: reabrir prazo", {std::string(Agenda::kFile)});
                         break;
                     }
             }
             record_change(c, "Investigatio: restaurar " + e.id, {e.path});
             synchronize(c);
             return changed("Experimento restaurado: " + e.id);
         }},
        {"investigatio experimento versao",
         "",
         "<id>",
         "Registra protocolo e artefatos versionáveis",
         {},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             auto p = c.need_project();
             auto e = get(c.workspace, p, a.word(0));
             History h(base(c.workspace, p));
             if (!h.active()) throw Error("Projeto sem histórico.");
             std::vector<std::string> paths{e.path};
             for (auto& f : files::list(safe(c.workspace, p, e.folder)))
                 if (f.regular && !f.name.starts_with(".")) paths.push_back(e.folder + "/" + f.name);
             auto id = h.record("Investigatio: versão " + e.id, c.workspace.setting("author"), paths);
             return changed(id.empty() ? "Nenhuma alteração a registrar." : "Versão registrada: " + id);
         }},
        {"investigatio experimento edita",
         "",
         "<id>",
         "Abre script ou notebook",
         {},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             auto p = c.need_project();
             auto e = get(c.workspace, p, a.word(0));
             auto full = safe(c.workspace, p, e.folder + "/" + e.entry);
             if (!files::is_file(full)) throw Error("Entrada experimental ausente.");
             Result r;
             if (files::extension(full) == ".ipynb") {
                 auto j = process::which("jupyter");
                 if (j.empty()) throw Error("Instale JupyterLab ou edite o notebook pelo navegador de arquivos.");
                 r.view = full;
                 r.view_command = {j, "lab", full};
                 r.view_background = true;
             } else
                 r.edit = full;
             return r;
         }},
        {"investigatio experimento abre",
         "",
         "<id>",
         "Abre a ficha experimental",
         {},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             auto e = get(c.workspace, c.need_project(), a.word(0));
             Result r;
             r.open = c.project + "/experimento/" + e.id;
             return r;
         }},
        {"investigatio artefato abre",
         "",
         "<id> <arquivo>",
         "Abre gráfico ou tabela exportada",
         {},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             auto p = c.need_project();
             auto e = get(c.workspace, p, a.word(0));
             for (auto& f : artifacts(c.workspace, p, e))
                 if (f.path == a.word(1)) {
                     Result r;
                     r.view = safe(c.workspace, p, f.path);
                     r.view_background = true;
                     return r;
                 }
             throw Error("Artefato não encontrado.");
         }},
        {"investigatio diario registra",
         "",
         "<observação>",
         "Registra observação no diário científico",
         {{"experimento", "", "<id>", "experimento vinculado"},
          {"tipo", "", "<tipo>", "observacao, anomalia, imprevisto, falha, negativo ou limitacao"},
          {"anomalia", "", "", "assinala desvio metodológico (o mesmo que --tipo anomalia)"}},
         Scope::Everywhere,
         [](Context& c, const Arguments& a) {
             auto p = c.need_project(), note = clean(a.rest(), "Observação"), id = a.get("experimento");
             if (!id.empty()) id = get(c.workspace, p, id).id;
             std::string kind = a.has("anomalia") ? "anomalia" : "observação";
             if (a.has("tipo")) {
                 const std::string t = text::plain(a.get("tipo"));
                 kind.clear();
                 for (const auto& [k, label] : diary_kinds())
                     if (t == text::plain(k) || t == text::plain(label) || text::starts_with(text::plain(k), t + "-") ||
                         text::plain(k).find("-" + t) != std::string::npos)
                         kind = k;
                 if (kind.empty())
                     throw UsageError(
                         "Tipo de registro: observacao, anomalia, imprevisto, falha, negativo ou limitacao.");
             }
             auto raw = get_body(c.workspace, p, diary_file, "#+TITLE: Diário científico\n");
             append(raw, "* " + iso_now() + " " + (id.empty() ? "-" : id) + " " + kind + "\n" + note + "\n");
             save_new_or_existing(safe(c.workspace, p, diary_file), raw);
             record_change(c, "Investigatio: observação científica", {std::string(diary_file)});
             return changed("Observação registrada.");
         }}};
    for (std::vector<Command> more : {protocol_commands(), run_commands()})
        for (Command& c : more) out.push_back(std::move(c));
    return out;
}
}  // namespace studium::investigatio

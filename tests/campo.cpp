// Manual media check and automated process-death/recovery check.
// GPL-3.0-or-later
#include <sys/stat.h>
#include <sys/statfs.h>
#include <sys/wait.h>
#include <unistd.h>

#include <cerrno>
#include <csignal>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

#include "base/transaction.hpp"
#include "fixture.hpp"

using namespace studium;

namespace {

void require(bool condition, const std::string& reason) {
    if (!condition) throw std::runtime_error(reason);
}

void space_error(const std::string& original) {
    const auto before = files::read(original);
    bool rejected = false;
    files::faults::arm(files::faults::Call::write, ENOSPC);
    try {
        files::write_atomic(original, "escrita que deve falhar\n");
    } catch (const Error&) {
        rejected = true;
    }
    files::faults::disarm();
    require(rejected && files::read(original) == before, "ENOSPC não preservou conteúdo");
}

void media(const std::string& directory, bool simulation) {
    const auto base = std::filesystem::canonical(directory);
    require(std::filesystem::is_directory(base), "Informe uma pasta de teste existente.");
    struct statfs info {};
    require(::statfs(base.c_str(), &info) == 0, "Não foi possível identificar o sistema de arquivos.");
    const auto type = static_cast<unsigned long>(info.f_type);
    const bool fat = type == 0x4d44UL;
    const bool exfat = type == 0x2011bab0UL;
    require(fat || exfat || simulation, "Não é FAT/exFAT; use --simulacao somente para verificar o roteiro.");
    std::string pattern = (base / "studium-campo-XXXXXX").string();
    require(::mkdtemp(pattern.data()) != nullptr, "Não foi possível criar a pasta exclusiva de teste.");
    const char* filesystem = fat ? "FAT" : exfat ? "exFAT" : "outro (simulação)";
    std::cout << "Sistema de arquivos: " << filesystem << '\n';
    std::cout << "Evidências preservadas em: " << pattern << std::endl;

    const std::string original = pattern + "/nota.org";
    files::write_new(original, "antes\n");
    const auto loaded = files::load_for_change(original);
    files::write_atomic(original, "edição externa\n");
    std::vector<std::string> conflicts;
    for (const std::string proposal : {"primeira proposta\n", "segunda proposta\n"}) {
        try {
            files::replace(original, proposal, loaded);
            throw std::runtime_error("Conflito não detectado.");
        } catch (const files::Conflict& e) {
            require(std::filesystem::path(e.kept).parent_path() == pattern, "Conflito fora da pasta de teste.");
            require(files::read(e.kept) == proposal, "Proposta não preservada.");
            conflicts.push_back(e.kept);
            std::cout << "Proposta preservada: " << e.kept << '\n';
        }
        require(files::read(original) == "edição externa\n", "Edição externa perdida.");
    }
    require(conflicts.size() == 2 && conflicts[0] != conflicts[1], "Conflitos colidiram.");
    require(files::read(conflicts[0]) == "primeira proposta\n", "Primeira proposta sobrescrita.");
    std::cout << "Conflitos: OK\n";
    space_error(original);
    std::cout << "ENOSPC injetado: OK (não comprova disco cheio real)\n";
}

void real_full(const std::string& directory) {
    const auto base = std::filesystem::canonical(directory);
    struct stat mounted {
    }, parent{};
    require(::stat(base.c_str(), &mounted) == 0, "stat da montagem falhou.");
    require(::stat(base.parent_path().c_str(), &parent) == 0, "stat da pasta pai falhou.");
    require(mounted.st_dev != parent.st_dev, "Use somente a raiz de um volume descartável montado.");
    struct statfs info {};
    require(::statfs(base.c_str(), &info) == 0, "statfs falhou.");
    constexpr size_t size = 16 * 1024 * 1024;
    const auto available = static_cast<unsigned long long>(info.f_bavail) * info.f_bsize;
    require(available >= 64 * 1024 && available < size, "Volume precisa ter de 64 KiB a menos de 16 MiB livres.");
    std::string pattern = (base / "studium-enospc-XXXXXX").string();
    require(::mkdtemp(pattern.data()) != nullptr, "Pasta de teste não criada.");
    std::cout << "Pasta de teste: " << pattern << std::endl;
    const std::string original = pattern + "/nota.org";
    files::write_new(original, "texto original\n");
    bool rejected = false;
    try {
        files::write_atomic(original, std::string(size, 'x'));
    } catch (const Error& e) {
        rejected = std::string(e.what()).find(std::strerror(ENOSPC)) != std::string::npos;
        std::cout << e.what() << '\n';
    }
    require(rejected, "Não foi observado ENOSPC real.");
    require(files::read(original) == "texto original\n", "Conteúdo original alterado.");
    for (const auto& entry : std::filesystem::directory_iterator(pattern)) {
        require(entry.path() == original, "Arquivo temporário não limpo.");
    }
    std::cout << "ENOSPC real: original preservado, sem temporário residual.\n";
}

void recover() {
    // SIGKILL before stack unwinding, after an injected interruption during journal application.
    // A system power loss is a different test and is not claimed here.
    for (int stop : {2, 3, 4}) {
        fixture::Space s;
        s.simple();
        const std::string dir = s.ws.project_path("tcc") + "/Notae/";
        const std::string a = dir + "a.org", b = dir + "b.org", c = dir + "c.org";
        files::write_new(a, "a antigo\n");
        files::write_new(b, "b antigo\n");
        const pid_t child = ::fork();
        require(child >= 0, "fork falhou");
        if (child == 0) {
            try {
                Transaction tx("Homologação: interrupção", "tcc");
                tx.write(a, "a novo\n", files::load_for_change(a));
                tx.write(b, "b novo\n", files::load_for_change(b));
                tx.write(c, "c novo\n", files::load_for_change(c));
                files::faults::arm(files::faults::Call::rename, EIO, stop);
                try {
                    tx.commit();
                } catch (const Error&) {
                    ::kill(::getpid(), SIGKILL);
                    ::_exit(3);
                }
            } catch (...) {
                ::_exit(2);
            }
            ::_exit(1);
        }
        int status = 0;
        pid_t waited;
        do {
            waited = ::waitpid(child, &status, 0);
        } while (waited == -1 && errno == EINTR);
        require(waited == child, "waitpid falhou.");
        require(WIFSIGNALED(status) && WTERMSIG(status) == SIGKILL, "Filho não interrompido no ponto esperado.");
        const auto left = transactions::interrupted(s.ws.root());
        require(left.size() == 1, "Journal não encontrado.");
        require(!left[0].active && left[0].state == "aplicando", "Journal não reconhecido.");
        require(transactions::plan(left[0]).size() == 3, "Plano incompleto.");
        require(transactions::resolve(s.ws.root(), left[0].id).size() == 3, "Recuperação incompleta.");
        require(files::read(a) == "a novo\n", "Arquivo a divergente.");
        require(files::read(b) == "b novo\n", "Arquivo b divergente.");
        require(files::read(c) == "c novo\n", "Arquivo c divergente.");
        require(transactions::interrupted(s.ws.root()).empty(), "Ainda há operação interrompida.");
        std::cout << "Interrupção " << stop << ": SIGKILL e recuperação OK\n";
    }
}
}  // namespace

int main(int argc, char** argv) {
    try {
        const std::string action = argc > 1 ? argv[1] : "";
        if (argc == 2 && action == "recuperacao") {
            recover();
        } else if (action == "midia" && (argc == 3 || (argc == 4 && std::string(argv[3]) == "--simulacao"))) {
            media(argv[2], argc == 4);
        } else if (argc == 4 && action == "disco-cheio" && std::string(argv[3]) == "--volume-descartavel") {
            real_full(argv[2]);
        } else {
            std::cerr << "Uso: studium_campo recuperacao | midia PASTA [--simulacao] | "
                         "disco-cheio MONTAGEM --volume-descartavel\n";
            return 2;
        }
    } catch (const std::exception& e) {
        std::cerr << "Falha: " << e.what() << '\n';
        return 1;
    }
    return 0;
}

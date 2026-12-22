// The signature of copies with the SSH key of the person, made and checked by ssh-keygen (OpenSSH). It proves who
// exported a copy and that nothing in it changed afterwards; it encrypts nothing. Anyone opens, reads and edits a
// signed copy, with or without Studium, and nothing but the .studium file has to be sent: the signature goes
// inside it.
//
// Studium never reads a passphrase. ssh-keygen asks for it in the terminal (the interface lends the screen), or
// the agent answers. Without ssh-keygen, or without a key, copies go as before, unsigned.
//
// Whose key it is comes from the people, not from a server: the first copy received from someone records the key
// under that name (like ~/.ssh/known_hosts), and a different key for the same name is said, never hidden. The
// fingerprint, compared through another channel, settles the first time.
#pragma once
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "app/commands.hpp"
#include "core/workspace.hpp"

namespace studium::assinatura {

inline constexpr std::string_view kNamespace = "studium";  // what a signature is for: no other use accepts it
inline constexpr std::string_view kKnownFile = ".studium/chaves.json";
inline constexpr std::string_view kOwnName = "id_ed25519_studium";

struct Public {  // a public key, as a .pub file holds it
    std::string type;
    std::string blob;  // base64
    std::string comment;
    std::string line() const { return type + " " + blob; }
    std::string fingerprint() const;  // "SHA256:…", as ssh-keygen -l shows it
    std::string kind() const;         // "Ed25519", "ECDSA", "RSA", "Ed25519 em chave física"
};
std::optional<Public> parse_public(std::string_view line);  // nothing on anything that is not one key

struct Key {           // a key of the person who uses this Studium
    std::string path;  // the private half
    Public pub;
    bool passphrase = false;  // asks for one, or for the touch of a physical key
    bool agent = false;       // the agent holds it: nothing is asked
    bool probed = false;
};

// An ssh-keygen that signs files (OpenSSH 8.0, from 2019, or later) is installed. missing() says why not, briefly:
// "sem o ssh-keygen", or "OpenSSH anterior ao 8.0"; "" when it is there.
bool available();
std::string missing();
std::string folder();                     // $STUDIUM_SSH, or ~/.ssh
std::vector<Key> candidates();            // the keys with both halves, the Studium one first
std::string setting(const Workspace& w);  // "" automatic, "nenhuma", or the path chosen
// The key that signs: the one chosen in the settings, or the first candidate. Nothing with "nenhuma" or without
// keys; an Error when the key chosen is gone.
std::optional<Key> chosen(const Workspace& w);
void probe(Key& k);               // passphrase and agent; runs ssh-keygen and ssh-add
std::string state(const Key& k);  // "sem senha", "pede senha", "no agente", "pede o toque da chave física"

std::string sign(Key k, std::string_view data);  // the armored signature; Error with the reason
enum class Check { Good, Bad, Unchecked };
Check verify(const Public& key, std::string_view data, std::string_view signature, std::string* why = nullptr);
// A key of Studium for whoever has none: ~/.ssh/id_ed25519_studium. With `passphrase`, ssh-keygen asks for it in
// the terminal (Enter leaves it without one). Chosen for the next copies, and known as the person's own.
Key create(const Workspace& w, bool passphrase);

struct Known {
    std::string name, key, fingerprint;
    std::string since;  // ISO date and time
    std::string from;   // "criada neste Studium", "cópia tcc-2027-03-22.studium"
    bool own = false;   // a key of the person who uses this Studium
};
std::vector<Known> known(const Workspace& w);
void remember(const Workspace& w, Known k);  // nothing when that key is already known for that name
bool forget(const Workspace& w, std::string_view fingerprint);

enum class Trust { Own, Known, New, OtherKey, OtherName };
struct Standing {
    Trust trust = Trust::New;
    std::string detail;
};
Standing standing(const Workspace& w, std::string_view name, std::string_view fingerprint);
std::string_view label(Trust t);  // "a sua chave", "chave conhecida", "chave nova", ...

std::string short_fingerprint(std::string_view fingerprint);  // "SHA256:DhfD8SMH…"

std::vector<Command> commands();

}  // namespace studium::assinatura

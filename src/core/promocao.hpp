// The promotion of the publishable text of a note to the Scriptorium (C12-06): a copy that becomes the person's
// draft, with only the identity, the fingerprints and the state of the source kept beside it.
#pragma once
#include "core/command.hpp"
#include <optional>

namespace studium::scriptorium {

// Copies of authored Notae prose are independent drafts. Only the source
// identity, hashes and state at promotion are stored, in a non-exported Org comment.
struct PromotionRecord {
    std::string note, source_sha256, body_sha256, state, date;
};
struct Promotion {
    PromotionRecord record;
    std::string title, path, genre, body, revision, reference;
};
struct PromotionStatus {
    std::string state, detail;
    bool warning = false;
};

// Preview from a single bounded source snapshot. No files are created or changed.
Promotion promotion(const Workspace&, const std::string& project, const Arguments&);
// Strictly read the comment in the header; absent means an ordinary manuscript.
std::optional<PromotionRecord> promotion_record(std::string_view raw);
PromotionStatus promotion_status(const Workspace&, const std::string& project, const PromotionRecord&);
std::vector<Command> promotion_commands();

}  // namespace studium::scriptorium

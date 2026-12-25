#pragma once

#include <string>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

namespace elasticpp {

// Helper for building Elasticsearch NDJSON bulk payloads.
// Each operation becomes two lines (action + source) except delete (one line).
class BulkRequest {
 public:
  BulkRequest& index(const std::string& index_name, const std::string& id,
                     const nlohmann::json& document) {
    add_action("index", index_name, id, false);
    lines_.push_back(document.dump());
    return *this;
  }

  BulkRequest& create(const std::string& index_name, const std::string& id,
                      const nlohmann::json& document) {
    add_action("create", index_name, id, false);
    lines_.push_back(document.dump());
    return *this;
  }

  // Adds an update action. The payload will be {"doc": <partial>, "doc_as_upsert": ...}
  // when wrap_in_doc is true (default). Set wrap_in_doc=false if you pass a full
  // update body (e.g. with script).
  BulkRequest& update(const std::string& index_name, const std::string& id,
                      const nlohmann::json& partial_or_body, bool doc_as_upsert = false,
                      bool wrap_in_doc = true) {
    add_action("update", index_name, id, false);
    if (wrap_in_doc) {
      nlohmann::json body = {{"doc", partial_or_body}};
      if (doc_as_upsert) body["doc_as_upsert"] = true;
      lines_.push_back(body.dump());
    } else {
      lines_.push_back(partial_or_body.dump());
    }
    return *this;
  }

  BulkRequest& remove(const std::string& index_name, const std::string& id) {
    add_action("delete", index_name, id, true);
    return *this;
  }

  // Returns NDJSON payload. Elasticsearch requires a trailing newline.
  std::string str() const {
    std::string out;
    for (const auto& line : lines_) {
      out += line;
      out += '\n';
    }
    return out;
  }

  bool empty() const { return lines_.empty(); }
  size_t size() const { return lines_.size(); }
  void clear() { lines_.clear(); }

 private:
  void add_action(const char* op, const std::string& index_name, const std::string& id,
                  bool /*is_delete*/) {
    nlohmann::json meta = {{std::string(op), nlohmann::json::object()}};
    auto& m = meta[op];
    if (!index_name.empty()) m["_index"] = index_name;
    if (!id.empty()) m["_id"] = id;
    lines_.push_back(meta.dump());
  }

  std::vector<std::string> lines_;
};

}  // namespace elasticpp

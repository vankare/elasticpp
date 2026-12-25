#pragma once

#include <map>
#include <memory>
#include <string>

#include <nlohmann/json.hpp>

#include "elasticpp/bulk.hpp"
#include "elasticpp/config.hpp"
#include "elasticpp/exception.hpp"
#include "elasticpp/response.hpp"

namespace elasticpp {

class CurlTransport;

class Client {
 public:
  explicit Client(ClientConfig config = {});
  ~Client();

  Client(const Client&) = delete;
  Client& operator=(const Client&) = delete;
  Client(Client&&) noexcept;
  Client& operator=(Client&&) noexcept;

  const ClientConfig& config() const { return config_; }

  // Core generic request API.
  // - method: GET, POST, PUT, DELETE, HEAD
  // - path: "/_search" or "my-index/_doc/1" (leading slash optional)
  // - body: raw request body (JSON string, NDJSON for bulk, etc.)
  // - params: query string parameters (values are URL-encoded)
  // - headers: per-request headers (override defaults)
  Response performRequest(const std::string& method, const std::string& path,
                          const std::string& body = {},
                          const std::map<std::string, std::string>& params = {},
                          const std::map<std::string, std::string>& headers = {}) const;

  // Convenience APIs.

  // HEAD /
  Response ping() const;

  // GET /
  Response info() const;

  // HEAD /{index} -> true if 200, false if 404. Other errors throw.
  bool indexExists(const std::string& index) const;

  // PUT /{index}
  Response createIndex(const std::string& index, const nlohmann::json& body = nlohmann::json::object());

  // DELETE /{index}
  Response deleteIndex(const std::string& index);

  // Index/create a document.
  // op == "index" => PUT /{index}/_doc/{id} (or POST when id is empty)
  // op == "create" => PUT /{index}/_create/{id}
  Response indexDoc(const std::string& index, const std::string& id, const nlohmann::json& document,
                    const std::string& op = "index");

  // GET /{index}/_doc/{id}
  Response getDoc(const std::string& index, const std::string& id);

  // DELETE /{index}/_doc/{id}
  Response deleteDoc(const std::string& index, const std::string& id);

  // POST /{index}/_update/{id} with {"doc": ..., "doc_as_upsert": ...}
  Response updateDoc(const std::string& index, const std::string& id, const nlohmann::json& partialDocument,
                     bool doc_as_upsert = false);

  // POST /{index}/_search
  Response search(const std::string& index, const nlohmann::json& queryBody,
                  const std::map<std::string, std::string>& params = {});

  // POST /_bulk or /{index}/_bulk. Body must be NDJSON and end with '\n'.
  Response bulk(const std::string& ndjsonBody, const std::string& index = "");

  // Convenience overload.
  Response bulk(const BulkRequest& request, const std::string& index = "");

 private:
  static std::string joinUrl(const std::string& base, const std::string& path);
  static std::string encodePathSegment(const std::string& value);
  static std::string buildPathWithParams(const std::string& path,
                                         const std::map<std::string, std::string>& params);

  ClientConfig config_;
  std::unique_ptr<CurlTransport> transport_;
};

}  // namespace elasticpp

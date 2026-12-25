#include "elasticpp/client.hpp"

#include <cctype>
#include <sstream>
#include <stdexcept>
#include <utility>

#include "curl_transport.hpp"
#include "elasticpp/exception.hpp"

namespace elasticpp {
namespace {

std::string trimSlashesRight(std::string s) {
  while (!s.empty() && s.back() == '/') s.pop_back();
  return s;
}

std::string toLower(std::string s) {
  for (auto& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return s;
}

bool isHttpUrl(const std::string& s) {
  const std::string lower = toLower(s);
  return lower.rfind("http://", 0) == 0 || lower.rfind("https://", 0) == 0;
}

std::string methodUpper(std::string m) {
  for (auto& c : m) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
  return m;
}

std::string jsonErrorSummary(const std::string& body) {
  try {
    auto j = nlohmann::json::parse(body);
    if (j.is_object()) {
      if (j.contains("error")) {
        const auto& err = j["error"];
        if (err.is_object()) {
          std::string type = err.value("type", "");
          std::string reason = err.value("reason", "");
          if (!type.empty() || !reason.empty()) {
            if (!type.empty() && !reason.empty()) return type + ": " + reason;
            return type.empty() ? reason : type;
          }
        } else if (err.is_string()) {
          return err.get<std::string>();
        }
      }
      if (j.contains("message") && j["message"].is_string()) {
        return j["message"].get<std::string>();
      }
    }
  } catch (...) {
    // Ignore parse errors; fall back to raw/truncated body.
  }
  if (body.empty()) return "";
  std::string s = body;
  for (auto& c : s) {
    if (c == '\n' || c == '\r' || c == '\t') c = ' ';
  }
  if (s.size() > 300) s = s.substr(0, 300) + "...";
  return s;
}

void maybeThrowHttpError(const std::string& method, const std::string& path, const Response& resp) {
  if (resp.status >= 200 && resp.status < 300) return;
  std::string msg = "Elasticsearch HTTP error: " + method + " " + path +
                    " returned status " + std::to_string(resp.status);
  std::string summary = jsonErrorSummary(resp.body);
  if (!summary.empty()) {
    msg += " - ";
    msg += summary;
  }
  throw HttpError(msg, resp.status, resp.body);
}

}  // namespace

Client::Client(ClientConfig config)
    : config_(std::move(config)), transport_(std::make_unique<CurlTransport>()) {
  if (config_.base_url.empty()) {
    throw std::invalid_argument("elasticpp::ClientConfig.base_url must not be empty");
  }
}

Client::~Client() = default;
Client::Client(Client&&) noexcept = default;
Client& Client::operator=(Client&&) noexcept = default;

std::string Client::encodePathSegment(const std::string& value) {
  return CurlTransport::urlEncode(value);
}

std::string Client::buildPathWithParams(const std::string& path,
                                        const std::map<std::string, std::string>& params) {
  if (params.empty()) return path;
  std::string out = path;
  out += (path.find('?') == std::string::npos) ? "?" : "&";
  bool first = true;
  for (const auto& kv : params) {
    if (!first) out += "&";
    first = false;
    out += CurlTransport::urlEncode(kv.first);
    out += "=";
    out += CurlTransport::urlEncode(kv.second);
  }
  return out;
}

std::string Client::joinUrl(const std::string& base, const std::string& path) {
  if (isHttpUrl(path)) return path;
  const std::string b = trimSlashesRight(base);
  if (path.empty()) return b + "/";
  if (path.front() == '/') return b + path;
  return b + "/" + path;
}

Response Client::performRequest(const std::string& method, const std::string& path, const std::string& body,
                                const std::map<std::string, std::string>& params,
                                const std::map<std::string, std::string>& headers) const {
  const std::string m = methodUpper(method);
  const std::string fullPath = buildPathWithParams(path, params);
  const std::string url = joinUrl(config_.base_url, fullPath);

  Response resp = transport_->perform(m, url, body, headers, config_);
  if (config_.throw_on_http_error) {
    maybeThrowHttpError(m, fullPath, resp);
  }
  return resp;
}

Response Client::ping() const {
  // HEAD / ; treat non-2xx as error by default config behavior.
  // Use internal performRequest with config_.throw_on_http_error as configured.
  return performRequest("HEAD", "/");
}

Response Client::info() const {
  return performRequest("GET", "/");
}

bool Client::indexExists(const std::string& index) const {
  if (index.empty()) throw std::invalid_argument("index must not be empty");

  // Perform a HEAD but do not throw on 404.
  ClientConfig cfg = config_;
  cfg.throw_on_http_error = false;
  Client tmp(cfg);
  // Use tmp's transport via performRequest; but tmp owns a new transport which is fine.
  Response resp = tmp.performRequest("HEAD", "/" + encodePathSegment(index));
  if (resp.status == 200) return true;
  if (resp.status == 404) return false;
  // For other statuses, surface as HttpError for clarity.
  maybeThrowHttpError("HEAD", "/" + encodePathSegment(index), resp);
  return false;  // unreachable
}

Response Client::createIndex(const std::string& index, const nlohmann::json& body) {
  if (index.empty()) throw std::invalid_argument("index must not be empty");
  // ES allows PUT /{index} with or without body.
  if (body.is_null() || (body.is_object() && body.empty())) {
    return performRequest("PUT", "/" + encodePathSegment(index));
  }
  return performRequest("PUT", "/" + encodePathSegment(index), body.dump());
}

Response Client::deleteIndex(const std::string& index) {
  if (index.empty()) throw std::invalid_argument("index must not be empty");
  return performRequest("DELETE", "/" + encodePathSegment(index));
}

Response Client::indexDoc(const std::string& index, const std::string& id, const nlohmann::json& document,
                          const std::string& op) {
  if (index.empty()) throw std::invalid_argument("index must not be empty");
  if (!document.is_object() && !document.is_array()) {
    // ES docs are objects; allow array only if caller really wants it.
  }
  const std::string opLower = toLower(op);
  const std::string indexEsc = encodePathSegment(index);

  if (opLower == "create") {
    if (id.empty()) throw std::invalid_argument("id must not be empty when op is 'create'");
    return performRequest("PUT", "/" + indexEsc + "/_create/" + encodePathSegment(id), document.dump());
  }

  if (opLower != "index") {
    throw std::invalid_argument("op must be 'index' or 'create'");
  }

  if (id.empty()) {
    // Let ES generate an id.
    return performRequest("POST", "/" + indexEsc + "/_doc", document.dump());
  }
  return performRequest("PUT", "/" + indexEsc + "/_doc/" + encodePathSegment(id), document.dump());
}

Response Client::getDoc(const std::string& index, const std::string& id) {
  if (index.empty()) throw std::invalid_argument("index must not be empty");
  if (id.empty()) throw std::invalid_argument("id must not be empty");
  return performRequest("GET", "/" + encodePathSegment(index) + "/_doc/" + encodePathSegment(id));
}

Response Client::deleteDoc(const std::string& index, const std::string& id) {
  if (index.empty()) throw std::invalid_argument("index must not be empty");
  if (id.empty()) throw std::invalid_argument("id must not be empty");
  return performRequest("DELETE", "/" + encodePathSegment(index) + "/_doc/" + encodePathSegment(id));
}

Response Client::updateDoc(const std::string& index, const std::string& id,
                           const nlohmann::json& partialDocument, bool doc_as_upsert) {
  if (index.empty()) throw std::invalid_argument("index must not be empty");
  if (id.empty()) throw std::invalid_argument("id must not be empty");
  nlohmann::json body = {{"doc", partialDocument}};
  if (doc_as_upsert) body["doc_as_upsert"] = true;
  return performRequest("POST", "/" + encodePathSegment(index) + "/_update/" + encodePathSegment(id), body.dump());
}

Response Client::search(const std::string& index, const nlohmann::json& queryBody,
                        const std::map<std::string, std::string>& params) {
  if (index.empty()) throw std::invalid_argument("index must not be empty");
  return performRequest("POST", "/" + encodePathSegment(index) + "/_search", queryBody.dump(), params);
}

Response Client::bulk(const std::string& ndjsonBody, const std::string& index) {
  std::string body = ndjsonBody;
  if (body.empty()) {
    throw std::invalid_argument("bulk body must not be empty");
  }
  if (body.back() != '\n') body.push_back('\n');

  std::map<std::string, std::string> headers;
  headers["Content-Type"] = "application/x-ndjson";

  const std::string path = index.empty() ? "/_bulk" : ("/" + encodePathSegment(index) + "/_bulk");
  return performRequest("POST", path, body, {}, headers);
}

Response Client::bulk(const BulkRequest& request, const std::string& index) {
  return bulk(request.str(), index);
}

}  // namespace elasticpp

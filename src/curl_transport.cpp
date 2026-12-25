#include "curl_transport.hpp"

#include <curl/curl.h>

#include <algorithm>
#include <cctype>
#include <mutex>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "elasticpp/exception.hpp"

namespace elasticpp {
namespace {

size_t writeBody(char* ptr, size_t size, size_t nmemb, void* userdata) {
  const size_t total = size * nmemb;
  auto* out = static_cast<std::string*>(userdata);
  out->append(ptr, total);
  return total;
}

std::string trim(const std::string& s) {
  size_t begin = 0;
  while (begin < s.size() && (s[begin] == ' ' || s[begin] == '\t' || s[begin] == '\r' || s[begin] == '\n')) {
    ++begin;
  }
  size_t end = s.size();
  while (end > begin && (s[end - 1] == ' ' || s[end - 1] == '\t' || s[end - 1] == '\r' || s[end - 1] == '\n')) {
    --end;
  }
  return s.substr(begin, end - begin);
}

std::string toLower(std::string s) {
  for (auto& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return s;
}

size_t writeHeader(char* ptr, size_t size, size_t nmemb, void* userdata) {
  const size_t total = size * nmemb;
  auto* headers = static_cast<std::map<std::string, std::string>*>(userdata);
  std::string line(ptr, total);

  // Strip CRLF
  while (!line.empty() && (line.back() == '\n' || line.back() == '\r')) line.pop_back();
  if (line.empty()) return total;

  // Skip HTTP status line.
  if (line.rfind("HTTP/", 0) == 0) return total;

  auto pos = line.find(':');
  if (pos == std::string::npos) return total;

  std::string key = toLower(trim(line.substr(0, pos)));
  std::string value = trim(line.substr(pos + 1));
  if (key.empty()) return total;

  auto it = headers->find(key);
  if (it == headers->end()) {
    (*headers)[key] = value;
  } else {
    // Join duplicate headers with comma (simple, sufficient for our use).
    it->second += ", ";
    it->second += value;
  }
  return total;
}

class CurlSlist {
 public:
  CurlSlist() = default;
  ~CurlSlist() {
    if (list_) curl_slist_free_all(list_);
  }
  CurlSlist(const CurlSlist&) = delete;
  CurlSlist& operator=(const CurlSlist&) = delete;

  void append(const std::string& item) {
    curl_slist* next = curl_slist_append(list_, item.c_str());
    if (!next) {
      throw ConnectionError("Failed to build HTTP headers (curl_slist_append)");
    }
    list_ = next;
  }

  curl_slist* get() const { return list_; }

 private:
  curl_slist* list_ = nullptr;
};

bool hasHeader(const std::map<std::string, std::string>& headers, const std::string& nameLower) {
  for (const auto& kv : headers) {
    if (toLower(kv.first) == nameLower) return true;
  }
  return false;
}

}  // namespace

CurlTransport::CurlTransport() { globalInit(); }
CurlTransport::~CurlTransport() = default;

void CurlTransport::globalInit() {
  static std::once_flag once;
  static CURLcode init_code = CURLE_OK;
  std::call_once(once, []() { init_code = curl_global_init(CURL_GLOBAL_DEFAULT); });
  if (init_code != CURLE_OK) {
    throw ConnectionError(std::string("curl_global_init failed: ") + curl_easy_strerror(init_code));
  }
}

std::string CurlTransport::urlEncode(const std::string& value) {
  // Use a temporary easy handle for escaping; no global side effects.
  CURL* curl = curl_easy_init();
  if (!curl) throw ConnectionError("curl_easy_init failed during URL encoding");
  char* escaped = curl_easy_escape(curl, value.c_str(), static_cast<int>(value.size()));
  if (!escaped) {
    curl_easy_cleanup(curl);
    throw ConnectionError("curl_easy_escape failed");
  }
  std::string out(escaped);
  curl_free(escaped);
  curl_easy_cleanup(curl);
  return out;
}

Response CurlTransport::perform(const std::string& method, const std::string& url, const std::string& body,
                                const std::map<std::string, std::string>& headers,
                                const ClientConfig& config) const {
  CURL* curl = curl_easy_init();
  if (!curl) {
    throw ConnectionError("curl_easy_init failed");
  }

  Response response;
  CurlSlist header_list;
  std::string method_upper = method;
  for (auto& c : method_upper) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));

  try {
    // URL & method
    curl_easy_setopt(curl, CURLOPT_URL, url.c_str());
    curl_easy_setopt(curl, CURLOPT_CUSTOMREQUEST, method_upper.c_str());
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);

    // Timeouts
    curl_easy_setopt(curl, CURLOPT_CONNECTTIMEOUT_MS, config.connect_timeout_ms);
    curl_easy_setopt(curl, CURLOPT_TIMEOUT_MS, config.request_timeout_ms);

    // TLS
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, config.verify_ssl ? 1L : 0L);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYHOST, config.verify_host ? 2L : 0L);
    if (!config.ca_info.empty()) {
      curl_easy_setopt(curl, CURLOPT_CAINFO, config.ca_info.c_str());
    }

    // Auth
    if (!config.username.empty() || !config.password.empty()) {
      curl_easy_setopt(curl, CURLOPT_HTTPAUTH, CURLAUTH_BASIC);
      curl_easy_setopt(curl, CURLOPT_USERNAME, config.username.c_str());
      curl_easy_setopt(curl, CURLOPT_PASSWORD, config.password.c_str());
    }

    // User agent
    if (!config.user_agent.empty()) {
      curl_easy_setopt(curl, CURLOPT_USERAGENT, config.user_agent.c_str());
    }

    // Headers (defaults + per-request overrides)
    std::map<std::string, std::string> merged;
    for (const auto& kv : config.default_headers) merged[kv.first] = kv.second;
    for (const auto& kv : headers) merged[kv.first] = kv.second;

    const bool has_body = !body.empty() || method_upper == "POST" || method_upper == "PUT";
    if (has_body && !hasHeader(merged, "content-type")) {
      merged["Content-Type"] = "application/json";
    }
    // Avoid 100-continue delays on some setups.
    if (!hasHeader(merged, "expect")) {
      merged["Expect"] = "";
    }

    for (const auto& kv : merged) {
      header_list.append(kv.first + ": " + kv.second);
    }
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, header_list.get());

    // Body
    if (!body.empty()) {
      curl_easy_setopt(curl, CURLOPT_POSTFIELDS, body.c_str());
      curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE_LARGE, static_cast<curl_off_t>(body.size()));
    } else if (method_upper == "POST" || method_upper == "PUT") {
      // Explicit empty body for POST/PUT when caller passed none.
      curl_easy_setopt(curl, CURLOPT_POSTFIELDS, "");
      curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE, 0L);
    }

    // HEAD should not download body.
    if (method_upper == "HEAD") {
      curl_easy_setopt(curl, CURLOPT_NOBODY, 1L);
    } else {
      curl_easy_setopt(curl, CURLOPT_HTTPGET, method_upper == "GET" ? 1L : 0L);
    }

    // Response callbacks
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, writeBody);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, &response.body);
    curl_easy_setopt(curl, CURLOPT_HEADERFUNCTION, writeHeader);
    curl_easy_setopt(curl, CURLOPT_HEADERDATA, &response.headers);

    const CURLcode code = curl_easy_perform(curl);
    if (code != CURLE_OK) {
      std::string msg = "curl request failed: ";
      msg += curl_easy_strerror(code);
      msg += " (url=";
      msg += url;
      msg += ")";
      curl_easy_cleanup(curl);
      throw ConnectionError(msg);
    }

    long status = 0;
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &status);
    response.status = status;

    curl_easy_cleanup(curl);
    return response;
  } catch (...) {
    curl_easy_cleanup(curl);
    throw;
  }
}

}  // namespace elasticpp

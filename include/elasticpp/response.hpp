#pragma once

#include <cctype>
#include <map>
#include <string>

#include <nlohmann/json.hpp>

namespace elasticpp {

struct Response {
  long status = 0;
  std::string body;
  std::map<std::string, std::string> headers;

  bool ok() const { return status >= 200 && status < 300; }

  // Returns true if Content-Type looks like JSON or body starts with { or [.
  bool is_json() const {
    for (const auto& kv : headers) {
      std::string key = kv.first;
      for (auto& c : key) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
      if (key == "content-type") {
        std::string v = kv.second;
        for (auto& c : v) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if (v.find("json") != std::string::npos) return true;
      }
    }
    for (char c : body) {
      if (std::isspace(static_cast<unsigned char>(c))) continue;
      return c == '{' || c == '[';
    }
    return false;
  }

  // Parses the response body as JSON. Throws nlohmann::json::parse_error on
  // invalid JSON. The Client wraps this in JsonError for convenience.
  nlohmann::json json() const {
    return nlohmann::json::parse(body);
  }
};

}  // namespace elasticpp

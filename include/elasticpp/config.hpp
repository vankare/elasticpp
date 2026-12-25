#pragma once

#include <map>
#include <string>

namespace elasticpp {

struct ClientConfig {
  // Base URL of the Elasticsearch node, e.g. "https://localhost:9200".
  // Trailing slash is allowed.
  std::string base_url = "https://localhost:9200";

  // Basic auth credentials. For local ES8 defaults this is elastic / 123456.
  std::string username = "elastic";
  std::string password = "123456";

  // ES8 local installs often use a self-signed certificate. For convenience the
  // default is to skip verification; enable these for production.
  bool verify_ssl = false;
  bool verify_host = false;

  // Optional CA certificate path used when verify_ssl/verify_host are enabled.
  std::string ca_info;

  // libcurl timeouts (milliseconds).
  long connect_timeout_ms = 5000;
  long request_timeout_ms = 30000;

  // Default headers added to every request (can be overridden per call).
  std::map<std::string, std::string> default_headers;

  // If true, performRequest throws HttpError for HTTP status >= 300.
  // Set to false to handle statuses manually (useful for HEAD/exists checks).
  bool throw_on_http_error = true;

  // Optional User-Agent header value. Empty means libcurl default.
  std::string user_agent = "elasticpp/0.1.0";
};

}  // namespace elasticpp

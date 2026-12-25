#pragma once

#include <map>
#include <string>

#include "elasticpp/config.hpp"
#include "elasticpp/response.hpp"

namespace elasticpp {

// Internal libcurl-based transport. Not part of the public API.
class CurlTransport {
 public:
  CurlTransport();
  ~CurlTransport();

  CurlTransport(const CurlTransport&) = delete;
  CurlTransport& operator=(const CurlTransport&) = delete;

  Response perform(const std::string& method, const std::string& url, const std::string& body,
                   const std::map<std::string, std::string>& headers, const ClientConfig& config) const;

  static std::string urlEncode(const std::string& value);

 private:
  static void globalInit();
};

}  // namespace elasticpp

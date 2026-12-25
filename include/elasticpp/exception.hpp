#pragma once

#include <stdexcept>
#include <string>

namespace elasticpp {

class ElasticError : public std::runtime_error {
 public:
  ElasticError(std::string message, long status = 0, std::string response_body = {})
      : std::runtime_error(std::move(message)),
        status_(status),
        response_body_(std::move(response_body)) {}

  long status() const { return status_; }
  const std::string& response_body() const { return response_body_; }

 private:
  long status_ = 0;
  std::string response_body_;
};

// Network / DNS / TLS / libcurl errors.
class ConnectionError : public ElasticError {
 public:
  using ElasticError::ElasticError;
};

// HTTP response with status >= 300 (when throw_on_http_error is enabled).
class HttpError : public ElasticError {
 public:
  using ElasticError::ElasticError;
};

// JSON parsing/serialization errors.
class JsonError : public ElasticError {
 public:
  using ElasticError::ElasticError;
};

}  // namespace elasticpp

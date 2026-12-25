# elasticpp

一个轻量的 C++17 Elasticsearch 8 客户端库（基于 `libcurl` + `nlohmann/json`）。

## 特性

- 面向 Elasticsearch 8（默认 `https://localhost:9200`）
- HTTPS + Basic Auth
- 默认跳过本地自签名证书校验（可配置）
- 通用 `performRequest` + 常用便捷 API
- 异常风格错误处理（网络错误 / HTTP 错误 / JSON 错误）
- CMake 构建，可安装导出 `elasticpp::elasticpp`

## 依赖

- CMake >= 3.16
- C++17 编译器
- libcurl 开发库
- `nlohmann/json.hpp`（本项目默认支持系统路径 `/usr/include/nlohmann/json.hpp`，也兼容 `nlohmann_json` CMake 包）

Ubuntu/Debian 可参考：

```bash
sudo apt-get install libcurl4-openssl-dev nlohmann-json3-dev cmake g++
```

## 构建

```bash
cmake -S . -B build -DELASTICPP_BUILD_EXAMPLES=ON
cmake --build build -j
```

## 运行示例（本地 ES）

本示例按你的本地配置编写：

- URL: `https://localhost:9200`
- 用户名: `elastic`
- 密码: `123456`

```bash
./build/elasticpp_smoke
```

## 用法示例

```cpp
#include <elasticpp/client.hpp>
#include <iostream>

int main() {
    elasticpp::ClientConfig cfg;
    cfg.base_url = "https://localhost:9200";
    cfg.username = "elastic";
    cfg.password = "123456";
    cfg.verify_ssl = false;  // 本地自签名证书常用
    cfg.verify_host = false;

    elasticpp::Client es(cfg);

    std::cout << es.info().json().dump(2) << std::endl;

    const std::string index = "demo_idx";
    if (!es.indexExists(index)) {
        es.createIndex(index);
    }

    es.indexDoc(index, "1", {{"name", "alice"}, {"age", 20}});
    auto resp = es.search(index, {{"query", {{"match", {{"name", "alice"}}}}}});
    std::cout << resp.json().dump(2) << std::endl;
}
```

## 主要 API

- `performRequest(method, path, body, params, headers)`：通用请求
- `ping()` / `info()`
- `indexExists(index)` / `createIndex(index, body)` / `deleteIndex(index)`
- `indexDoc(index, id, doc, op)` / `getDoc(index, id)` / `deleteDoc(index, id)` / `updateDoc(index, id, partialDoc, docAsUpsert)`
- `search(index, queryBody, params)`
- `bulk(ndjsonBody, index)` / `bulk(BulkRequest, index)`

## 错误处理

- `ConnectionError`：网络/TLS/libcurl 错误
- `HttpError`：HTTP 状态码 >= 300（默认抛出，异常里包含状态码和响应体）
- `JsonError`：JSON 相关错误（当前主要用于手动扩展时；`Response::json()` 直接使用 nlohmann::json）

如果你想手动处理 404 等状态码，可设置：

```cpp
cfg.throw_on_http_error = false;
```

## 说明

- 默认配置为了本地 ES8 自签名证书场景方便调试，关闭了 SSL 校验。生产环境请开启 `verify_ssl` / `verify_host` 并配置 `ca_info`。
- `BulkRequest` 会自动生成 NDJSON 并保证末尾换行。

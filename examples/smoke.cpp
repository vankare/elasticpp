#include <elasticpp/client.hpp>

#include <iostream>

int main() {
  try {
    elasticpp::ClientConfig cfg;
    cfg.base_url = "https://localhost:9200";
    cfg.username = "elastic";
    cfg.password = "123456";
    cfg.verify_ssl = false;   // local ES8 self-signed cert
    cfg.verify_host = false;

    elasticpp::Client es(cfg);

    std::cout << "Pinging Elasticsearch..." << std::endl;
    auto ping = es.ping();
    std::cout << "Ping status: " << ping.status << std::endl;

    auto info = es.info();
    std::cout << "Cluster: " << info.json().value("cluster_name", "") << std::endl;
    std::cout << "Version: " << info.json()["version"].value("number", "") << std::endl;

    const std::string index = "elasticpp_demo";

    if (es.indexExists(index)) {
      std::cout << "Deleting existing index..." << std::endl;
      es.deleteIndex(index);
    }

    std::cout << "Creating index..." << std::endl;
    es.createIndex(index, {
      {"settings", {{"number_of_shards", 1}, {"number_of_replicas", 0}}},
      {"mappings", {{"properties", {
        {"name", {{"type", "keyword"}}},
        {"age",  {{"type", "integer"}}}
      }}}}
    });

    std::cout << "Indexing documents..." << std::endl;
    es.indexDoc(index, "1", {{"name", "alice"}, {"age", 20}});
    es.indexDoc(index, "2", {{"name", "bob"}, {"age", 30}});

    // Bulk example
    elasticpp::BulkRequest bulk;
    bulk.index(index, "3", {{"name", "carol"}, {"age", 28}});
    bulk.update(index, "1", {{"age", 21}}, false, true);
    auto bulkResp = es.bulk(bulk);
    std::cout << "Bulk errors: " << std::boolalpha << bulkResp.json().value("errors", false) << std::endl;

    // Refresh so search sees recent writes
    es.performRequest("POST", "/" + index + "/_refresh");

    std::cout << "Searching..." << std::endl;
    auto searchResp = es.search(index, {
      {"query", {{"match_all", nlohmann::json::object()}}},
      {"sort", {{{"age", "asc"}}}}
    });

    auto hits = searchResp.json()["hits"]["hits"];
    for (const auto& hit : hits) {
      std::cout << "hit: " << hit["_id"].get<std::string>()
                << " => " << hit["_source"].dump() << std::endl;
    }

    std::cout << "Cleaning up..." << std::endl;
    es.deleteIndex(index);

    std::cout << "Smoke test completed successfully." << std::endl;
    return 0;
  } catch (const elasticpp::ElasticError& e) {
    std::cerr << "ElasticError: " << e.what() << std::endl;
    if (e.status() != 0) {
      std::cerr << "HTTP status: " << e.status() << std::endl;
    }
    if (!e.response_body().empty()) {
      std::cerr << "Response body: " << e.response_body() << std::endl;
    }
    return 1;
  } catch (const std::exception& e) {
    std::cerr << "Error: " << e.what() << std::endl;
    return 1;
  }
}

// Simple HTTP-based OSS client implementation
// 基于HTTP REST API的简单OSS客户端实现
// 不依赖阿里云OSS C++ SDK

#pragma once

#include <string>
#include <map>
#include <memory>
#include <curl/curl.h>
#include <openssl/hmac.h>
#include <openssl/sha.h>
#include <ctime>
#include <sstream>
#include <iomanip>

namespace ROCKSDB_NAMESPACE {

// Simple OSS HTTP client
class SimpleOssClient {
 public:
  SimpleOssClient(const std::string& endpoint,
                  const std::string& access_key_id,
                  const std::string& secret_access_key)
      : endpoint_(endpoint),
        access_key_id_(access_key_id),
        secret_access_key_(secret_access_key) {
    curl_global_init(CURL_GLOBAL_ALL);
  }

  ~SimpleOssClient() {
    curl_global_cleanup();
  }

  // Upload file to OSS
  bool PutObject(const std::string& bucket,
                 const std::string& object_key,
                 const std::string& local_file,
                 std::string* error_msg);

  // Download file from OSS
  bool GetObject(const std::string& bucket,
                 const std::string& object_key,
                 const std::string& local_file,
                 std::string* error_msg);

  // Check if object exists
  bool HeadObject(const std::string& bucket,
                  const std::string& object_key,
                  int64_t* size,
                  std::string* error_msg);

  // Delete object
  bool DeleteObject(const std::string& bucket,
                    const std::string& object_key,
                    std::string* error_msg);

  // List objects
  bool ListObjects(const std::string& bucket,
                   const std::string& prefix,
                   std::vector<std::string>* keys,
                   std::string* error_msg);

 private:
  std::string endpoint_;
  std::string access_key_id_;
  std::string secret_access_key_;

  // Build URL for bucket and object
  std::string BuildUrl(const std::string& bucket, const std::string& object_key) {
    // https://bucket-name.endpoint/object-key
    return "https://" + bucket + "." + endpoint_ + "/" + object_key;
  }

  // Generate authorization signature
  std::string GenerateSignature(const std::string& method,
                                 const std::string& bucket,
                                 const std::string& object_key,
                                 const std::string& date,
                                 const std::map<std::string, std::string>& headers);

  // Get current GMT time string
  std::string GetGMTTime();

  // URL encode
  std::string UrlEncode(const std::string& str);

  // Callback for curl write
  static size_t WriteCallback(void* contents, size_t size, size_t nmemb, void* userp);
  static size_t ReadCallback(void* ptr, size_t size, size_t nmemb, void* userp);
};

}  // namespace ROCKSDB_NAMESPACE


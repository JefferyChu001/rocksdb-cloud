//
// Read JSON from RocksDB Cloud (OSS)
//
#include <chrono>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <memory>
#include <sstream>

#include "rocksdb/cloud/db_cloud.h"
#include "rocksdb/db.h"
#include "rocksdb/options.h"
#include "rocksdb/status.h"
#include "rocksdb/env.h"

#ifdef USE_ALIYUN_OSS
#include "cloud/oss/oss_file_system.h"
#endif

using namespace ROCKSDB_NAMESPACE;

// Configuration - must match upload_json_test.cc
const std::string kOssBucket = "dw-otel-automq-kafka-t1";
const std::string kOssRegion = "oss-cn-shanghai";
const std::string kOssObjectPrefix = "json_upload_test";
const std::string kOssEndpoint = "https://oss-cn-shanghai-internal.aliyuncs.com";
const std::string kDBPath = "/tmp/rocksdb_cloud_json_read";

// Base64 encoded credentials (same as upload)
std::string kOssAkEncoded = "";
std::string kOssSkEncoded = "";

// Simple base64 decode
std::string base64_decode(const std::string& encoded) {
  static const std::string base64_chars =
      "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  std::string decoded;
  std::vector<int> T(256, -1);
  for (int i = 0; i < 64; i++) T[base64_chars[i]] = i;

  int val = 0, valb = -8;
  for (unsigned char c : encoded) {
    if (T[c] == -1) break;
    val = (val << 6) + T[c];
    valb += 6;
    if (valb >= 0) {
      decoded.push_back(char((val >> valb) & 0xFF));
      valb -= 8;
    }
  }
  return decoded;
}

int main(int argc, char* argv[]) {
  std::cout << "=== Read JSON from RocksDB Cloud (OSS) ===" << std::endl;
  std::cout << "Bucket: " << kOssBucket << std::endl;
  std::cout << "Region: " << kOssRegion << std::endl;
  std::cout << "Object Prefix: " << kOssObjectPrefix << std::endl;
  std::cout << "Endpoint: " << kOssEndpoint << std::endl;
  std::cout << "Local DB Path: " << kDBPath << std::endl << std::endl;

  // Decode credentials
  std::string oss_ak = base64_decode(kOssAkEncoded);
  std::string oss_sk = base64_decode(kOssSkEncoded);

  std::cout << "Step 1: Decoded credentials" << std::endl;
  std::cout << "  Access Key ID: " << oss_ak << std::endl;
  std::cout << "  Secret Key: " << oss_sk << std::endl << std::endl;

  // Set environment variables
  std::cout << "Step 2: Set environment variables" << std::endl;
  setenv("ALIYUN_OSS_ACCESS_KEY_ID", oss_ak.c_str(), 1);
  setenv("ALIYUN_OSS_SECRET_ACCESS_KEY", oss_sk.c_str(), 1);
  setenv("ALIYUN_OSS_ENDPOINT", kOssEndpoint.c_str(), 1);
  std::cout << std::endl;

  std::cout << "Step 3: Creating OSS file system..." << std::endl;

  // Create OSS file system options
  CloudFileSystemOptions cloud_fs_options;

  // Configure OSS buckets with the actual bucket name and prefix
  // Important: Set bucket prefix to empty string to avoid default "rockset." prefix
  cloud_fs_options.src_bucket.SetBucketPrefix("");
  cloud_fs_options.src_bucket.SetBucketName(kOssBucket);
  cloud_fs_options.src_bucket.SetObjectPath(kOssObjectPrefix);
  cloud_fs_options.src_bucket.SetRegion(kOssRegion);

  cloud_fs_options.dest_bucket.SetBucketPrefix("");
  cloud_fs_options.dest_bucket.SetBucketName(kOssBucket);
  cloud_fs_options.dest_bucket.SetObjectPath(kOssObjectPrefix);
  cloud_fs_options.dest_bucket.SetRegion(kOssRegion);

  cloud_fs_options.create_bucket_if_missing = false;
  cloud_fs_options.keep_local_sst_files = true;  // Keep local copies (OSS read not fully implemented yet)

  CloudFileSystem* cfs;
  std::shared_ptr<FileSystem> cloud_fs;

  // Create a new Aliyun OSS cloud file system
  Status s = CloudFileSystemEnv::NewOssFileSystem(
      FileSystem::Default(),
      /* src_bucket_name */ kOssBucket,
      /* src_object_prefix */ kOssObjectPrefix,
      /* src_bucket_region */ kOssRegion,
      /* dest_bucket_name */ kOssBucket,
      /* dest_object_prefix */ kOssObjectPrefix,
      /* dest_bucket_region */ kOssRegion,
      cloud_fs_options, nullptr, &cfs);

  if (!s.ok()) {
    fprintf(stderr, "Failed to create OSS file system. %s\n", s.ToString().c_str());
    return -1;
  }
  cloud_fs.reset(cfs);
  std::cout << "  OSS file system created successfully" << std::endl << std::endl;

  std::cout << "Step 4: Creating DB options..." << std::endl;

  // Create options and use the OSS file system
  auto cloud_env = NewCompositeEnv(cloud_fs);
  Options options;
  options.env = cloud_env.get();
  options.create_if_missing = false;  // Database must exist

  std::cout << "Step 5: Opening database (read-only from OSS)..." << std::endl;

  // Open DB
  DBCloud* db;
  std::string persistent_cache = "";
  s = DBCloud::Open(options, kDBPath, persistent_cache, 0, &db);
  if (!s.ok()) {
    fprintf(stderr, "Unable to open db at path %s with OSS bucket %s/%s. %s\n",
            kDBPath.c_str(), kOssBucket.c_str(), kOssObjectPrefix.c_str(),
            s.ToString().c_str());
    fprintf(stderr, "\nNote: Make sure you have uploaded data using upload_json_test first!\n");
    return -1;
  }
  std::cout << "  Database opened successfully" << std::endl << std::endl;

  std::cout << "Step 6: Reading JSON content from database..." << std::endl;
  auto read_start = std::chrono::high_resolution_clock::now();

  std::string key = "json_data";
  std::string json_content;
  s = db->Get(ReadOptions(), key, &json_content);

  auto read_end = std::chrono::high_resolution_clock::now();
  auto read_duration = std::chrono::duration_cast<std::chrono::milliseconds>(read_end - read_start).count();

  if (!s.ok()) {
    fprintf(stderr, "Failed to get data. %s\n", s.ToString().c_str());
    fprintf(stderr, "\nNote: This could mean:\n");
    fprintf(stderr, "  1. No data was uploaded yet\n");
    fprintf(stderr, "  2. The key 'json_data' doesn't exist\n");
    fprintf(stderr, "  3. The SST files were not uploaded to OSS\n");
    delete db;
    return -1;
  }

  double file_size_mb = json_content.size() / (1024.0 * 1024.0);

  std::cout << "  ✓ Data read successfully" << std::endl;
  std::cout << "  Size: " << std::fixed << std::setprecision(2) << file_size_mb << " MB" << std::endl;
  std::cout << "  Read time: " << read_duration << " ms" << std::endl << std::endl;

  // Show first 500 characters of JSON
  std::cout << "Step 7: Preview of JSON content:" << std::endl;
  std::string preview = json_content.substr(0, std::min<size_t>(500, json_content.size()));
  std::cout << preview;
  if (json_content.size() > 500) {
    std::cout << "..." << std::endl;
  }
  std::cout << std::endl << std::endl;

  std::cout << "Step 8: Closing database..." << std::endl;
  delete db;
  std::cout << "  Database closed" << std::endl << std::endl;

  // Calculate bandwidth
  double bandwidth_mbps = (file_size_mb * 1000.0) / read_duration;

  std::cout << "=== READ BENCHMARK RESULTS ===" << std::endl;
  std::cout << "File size: " << std::fixed << std::setprecision(2) << file_size_mb << " MB" << std::endl;
  std::cout << "Read time: " << read_duration << " ms" << std::endl;
  std::cout << "Bandwidth: " << std::fixed << std::setprecision(2) << bandwidth_mbps << " MB/s" << std::endl;
  std::cout << "==============================" << std::endl;

  fprintf(stdout, "✓ Successfully read JSON file from OSS!\n");
  return 0;
}

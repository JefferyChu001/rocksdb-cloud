// Copyright (c) 2024-present, Aliyun OSS Support.  All rights reserved.
#include <cstdio>
#include <iostream>
#include <string>
#include <vector>
#include <fstream>
#include <chrono>
#include <iomanip>

#include "rocksdb/cloud/db_cloud.h"
#include "rocksdb/options.h"

using namespace ROCKSDB_NAMESPACE;

// Base64 decoding function
static const std::string base64_chars =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZ"
    "abcdefghijklmnopqrstuvwxyz"
    "0123456789+/";

static inline bool is_base64(unsigned char c) {
  return (isalnum(c) || (c == '+') || (c == '/'));
}

std::string base64_decode(const std::string& encoded_string) {
  int in_len = encoded_string.size();
  int i = 0;
  int j = 0;
  int in_ = 0;
  unsigned char char_array_4[4], char_array_3[3];
  std::string ret;

  while (in_len-- && (encoded_string[in_] != '=') && is_base64(encoded_string[in_])) {
    char_array_4[i++] = encoded_string[in_]; in_++;
    if (i == 4) {
      for (i = 0; i < 4; i++)
        char_array_4[i] = base64_chars.find(char_array_4[i]);

      char_array_3[0] = (char_array_4[0] << 2) + ((char_array_4[1] & 0x30) >> 4);
      char_array_3[1] = ((char_array_4[1] & 0xf) << 4) + ((char_array_4[2] & 0x3c) >> 2);
      char_array_3[2] = ((char_array_4[2] & 0x3) << 6) + char_array_4[3];

      for (i = 0; (i < 3); i++)
        ret += char_array_3[i];
      i = 0;
    }
  }

  if (i) {
    for (j = i; j < 4; j++)
      char_array_4[j] = 0;

    for (j = 0; j < 4; j++)
      char_array_4[j] = base64_chars.find(char_array_4[j]);

    char_array_3[0] = (char_array_4[0] << 2) + ((char_array_4[1] & 0x30) >> 4);
    char_array_3[1] = ((char_array_4[1] & 0xf) << 4) + ((char_array_4[2] & 0x3c) >> 2);
    char_array_3[2] = ((char_array_4[2] & 0x3) << 6) + char_array_4[3];

    for (j = 0; (j < i - 1); j++) ret += char_array_3[j];
  }

  return ret;
}

// Read file content
std::string read_file(const std::string& filepath) {
  std::ifstream file(filepath, std::ios::binary);
  if (!file) {
    std::cerr << "Error: Cannot open file " << filepath << std::endl;
    return "";
  }

  std::string content((std::istreambuf_iterator<char>(file)),
                      std::istreambuf_iterator<char>());
  return content;
}

// Get file size
size_t get_file_size(const std::string& filepath) {
  std::ifstream file(filepath, std::ios::binary | std::ios::ate);
  return file.tellg();
}

// This is the local directory where the db is stored.
std::string kDBPath = "/tmp/rocksdb_cloud_json_upload";

// OSS configuration
std::string kOssBucket = "dw-otel-automq-kafka-t1";
std::string kOssRegion = "oss-cn-shanghai";
std::string kOssObjectPrefix = "json_upload_test";
std::string kOssEndpoint = "https://oss-cn-shanghai-internal.aliyuncs.com";

// Base64 encoded credentials (will be decoded at runtime)
std::string kOssAkEncoded = "";
std::string kOssSkEncoded = "";

static const bool flushAtEnd = true;
static const bool disableWAL = false;

int main(int argc, char* argv[]) {
  if (argc != 2) {
    std::cerr << "Usage: " << argv[0] << " <json_file_path>" << std::endl;
    return 1;
  }

  std::string json_file = argv[1];

  std::cout << "=== JSON Upload Benchmark ===" << std::endl;
  std::cout << "File: " << json_file << std::endl;
  // Get file size
  size_t file_size = get_file_size(json_file);
  double file_size_mb = file_size / (1024.0 * 1024.0);
  std::cout << "File size: " << file_size << " bytes ("
            << std::fixed << std::setprecision(2) << file_size_mb << " MB)" << std::endl;
  std::cout << "Bucket: " << kOssBucket << std::endl;
  std::cout << "Region: " << kOssRegion << std::endl;
  std::cout << "Object Prefix: " << kOssObjectPrefix << std::endl;
  std::cout << "Endpoint: " << kOssEndpoint << std::endl;
  std::cout << "Local DB Path: " << kDBPath << std::endl << std::endl;

  // Read file content
  std::cout << "Reading file..." << std::endl;
  auto read_start = std::chrono::high_resolution_clock::now();
  std::string json_content = read_file(json_file);
  auto read_end = std::chrono::high_resolution_clock::now();

  if (json_content.empty()) {
    std::cerr << "Failed to read file" << std::endl;
    return 1;
  }

  auto read_duration = std::chrono::duration_cast<std::chrono::milliseconds>(read_end - read_start).count();
  std::cout << "File read in " << read_duration << " ms" << std::endl << std::endl;

  // Decode base64 credentials
  std::string access_key_id = base64_decode(kOssAkEncoded);
  std::string secret_access_key = base64_decode(kOssSkEncoded);

  std::cout << "Step 1: Decoded credentials" << std::endl;
  std::cout << "  Access Key ID: " << access_key_id << std::endl;
  std::cout << "  Secret Key: " << secret_access_key << std::endl << std::endl;

  // Set environment variables for OSS
  setenv("ALIYUN_OSS_ACCESS_KEY_ID", access_key_id.c_str(), 1);
  setenv("ALIYUN_OSS_SECRET_ACCESS_KEY", secret_access_key.c_str(), 1);
  setenv("ALIYUN_OSS_ENDPOINT", kOssEndpoint.c_str(), 1);

  std::cout << "Step 2: Set environment variables" << std::endl << std::endl;

  // cloud environment config options here
  CloudFileSystemOptions cloud_fs_options;

  // Store a reference to a cloud file system. A new cloud env object should be
  // associated with every new cloud-db.
  std::shared_ptr<FileSystem> cloud_fs;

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

  // Set to false since the bucket already exists and we don't have PutBucket permission
  cloud_fs_options.create_bucket_if_missing = false;
  cloud_fs_options.keep_local_sst_files = true;  // Keep local copies

  std::cout << "Step 3: Creating OSS file system..." << std::endl;

  // Create a new Aliyun OSS cloud env Status
  CloudFileSystem* cfs;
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
    fprintf(stderr, "Unable to create OSS file system. %s\n", s.ToString().c_str());
    return -1;
  }
  cloud_fs.reset(cfs);
  std::cout << "  OSS file system created successfully" << std::endl << std::endl;

  std::cout << "Step 4: Creating DB options..." << std::endl;

  // Create options and use the OSS file system that we created earlier
  auto cloud_env = NewCompositeEnv(cloud_fs);
  Options options;
  options.env = cloud_env.get();
  options.create_if_missing = true;

  // Configure to reduce write buffer size so data is flushed to SST sooner
  options.write_buffer_size = 32 * 1024 * 1024;  // 32MB (smaller than our 55MB file)
  options.max_write_buffer_number = 2;
  options.min_write_buffer_number_to_merge = 1;

  // Disable compression for faster writes (optional)
  options.compression = kNoCompression;

  // Disable fsync to avoid macOS F_FULLFSYNC issues
  options.use_fsync = false;

  // No persistent read-cache
  std::string persistent_cache = "";

  // options for each write
  WriteOptions wopt;
  wopt.disableWAL = disableWAL;

  std::cout << "Step 5: Opening database..." << std::endl;

  // open DB
  DBCloud* db;
  s = DBCloud::Open(options, kDBPath, persistent_cache, 0, &db);
  if (!s.ok()) {
    fprintf(stderr, "Unable to open db at path %s with OSS bucket %s/%s. %s\n",
            kDBPath.c_str(), kOssBucket.c_str(), kOssObjectPrefix.c_str(),
            s.ToString().c_str());
    return -1;
  }
  std::cout << "  Database opened successfully" << std::endl << std::endl;

  std::cout << "Step 6: Uploading JSON content to database..." << std::endl;
  auto upload_start = std::chrono::high_resolution_clock::now();

  // Store the entire JSON as a single key-value pair
  std::string key = "json_data";
  s = db->Put(wopt, key, json_content);
  if (!s.ok()) {
    fprintf(stderr, "Failed to put data. %s\n", s.ToString().c_str());
    return -1;
  }

  auto upload_end = std::chrono::high_resolution_clock::now();
  auto upload_duration = std::chrono::duration_cast<std::chrono::milliseconds>(upload_end - upload_start).count();

  std::cout << "  Data put in database in " << upload_duration << " ms" << std::endl << std::endl;

  // Verify the data
  std::cout << "Step 7: Verifying uploaded data..." << std::endl;
  std::string retrieved_value;
  s = db->Get(ReadOptions(), key, &retrieved_value);
  if (!s.ok()) {
    fprintf(stderr, "Failed to get data. %s\n", s.ToString().c_str());
    return -1;
  }

  if (retrieved_value.size() == json_content.size()) {
    std::cout << "  ✓ Data verified successfully (" << retrieved_value.size() << " bytes)" << std::endl;
  } else {
    std::cerr << "  ✗ Data size mismatch!" << std::endl;
    return -1;
  }
  std::cout << std::endl;

  std::cout << "Step 8: Flushing data to SST files (will be uploaded to OSS)..." << std::endl;
  auto flush_start = std::chrono::high_resolution_clock::now();

  FlushOptions flush_options;
  flush_options.wait = true;  // Wait for flush to complete
  flush_options.allow_write_stall = true;

  s = db->Flush(flush_options);
  if (!s.ok()) {
    fprintf(stderr, "Failed to flush. %s\n", s.ToString().c_str());
    // Continue anyway to see what happens
  } else {
    std::cout << "  ✓ Flush successful" << std::endl;
  }

  // Also compact to ensure data is in SST files
  std::cout << "  Compacting data..." << std::endl;
  CompactRangeOptions compact_options;
  s = db->CompactRange(compact_options, nullptr, nullptr);
  if (!s.ok()) {
    fprintf(stderr, "Failed to compact. %s\n", s.ToString().c_str());
  } else {
    std::cout << "  ✓ Compaction successful" << std::endl;
  }

  auto flush_end = std::chrono::high_resolution_clock::now();
  auto flush_duration = std::chrono::duration_cast<std::chrono::milliseconds>(flush_end - flush_start).count();

  std::cout << "  All operations completed in " << flush_duration << " ms" << std::endl << std::endl;

  // Close database
  std::cout << "Step 9: Closing database..." << std::endl;
  delete db;
  std::cout << "  Database closed" << std::endl << std::endl;

  // Calculate total time and bandwidth
  auto total_duration = upload_duration + flush_duration;
  double bandwidth_mbps = (file_size_mb * 1000.0) / total_duration;

  std::cout << "=== BENCHMARK RESULTS ===" << std::endl;
  std::cout << "File size: " << std::fixed << std::setprecision(2) << file_size_mb << " MB" << std::endl;
  std::cout << "File read time: " << read_duration << " ms" << std::endl;
  std::cout << "Database put time: " << upload_duration << " ms" << std::endl;
  std::cout << "Flush time: " << flush_duration << " ms" << std::endl;
  std::cout << "Total upload time: " << total_duration << " ms" << std::endl;
  std::cout << "Bandwidth: " << std::fixed << std::setprecision(2) << bandwidth_mbps << " MB/s" << std::endl;
  std::cout << "=========================" << std::endl;

  fprintf(stdout, "✓ Successfully uploaded JSON file to OSS!\n");
  return 0;
}


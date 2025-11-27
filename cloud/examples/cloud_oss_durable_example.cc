// Copyright (c) 2024-present, Aliyun OSS Support.  All rights reserved.
#include <cstdio>
#include <iostream>
#include <string>
#include <vector>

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

// This is the local directory where the db is stored.
std::string kDBPath = "/tmp/rocksdb_cloud_oss_durable";

// OSS configuration
std::string kOssBucket = "dw-otel-automq-kafka-t1";
std::string kOssRegion = "oss-cn-shanghai";
std::string kOssObjectPrefix = "segment";
std::string kOssEndpoint = "https://oss-cn-shanghai-internal.aliyuncs.com";

// Base64 encoded credentials (will be decoded at runtime)
std::string kOssAkEncoded = "";
std::string kOssSkEncoded = "";

static const bool flushAtEnd = true;
static const bool disableWAL = false;

int main() {
  std::cout << "=== OSS Cloud Durable Example ===" << std::endl;
  std::cout << "Bucket: " << kOssBucket << std::endl;
  std::cout << "Region: " << kOssRegion << std::endl;
  std::cout << "Object Prefix: " << kOssObjectPrefix << std::endl;
  std::cout << "Endpoint: " << kOssEndpoint << std::endl;
  std::cout << "Local DB Path: " << kDBPath << std::endl << std::endl;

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

  std::cout << "Step 6: Writing data to database..." << std::endl;

  // Put key-value
  s = db->Put(wopt, "key1", "value");
  assert(s.ok());
  std::cout << "  Put key1=value" << std::endl;

  std::string value;
  // get value
  s = db->Get(ReadOptions(), "key1", &value);
  assert(s.ok());
  assert(value == "value");
  std::cout << "  Get key1=" << value << std::endl;

  // atomically apply a set of updates
  {
    WriteBatch batch;
    batch.Delete("key1");
    batch.Put("key2", value);
    s = db->Write(wopt, &batch);
    std::cout << "  Batch: Delete key1, Put key2=value" << std::endl;
  }

  s = db->Get(ReadOptions(), "key1", &value);
  assert(s.IsNotFound());
  std::cout << "  Verified key1 is deleted" << std::endl;

  db->Get(ReadOptions(), "key2", &value);
  assert(value == "value");
  std::cout << "  Verified key2=" << value << std::endl << std::endl;

  std::cout << "Step 7: Iterating all values in database:" << std::endl;
  // print all values in the database
  ROCKSDB_NAMESPACE::Iterator* it =
      db->NewIterator(ROCKSDB_NAMESPACE::ReadOptions());
  for (it->SeekToFirst(); it->Valid(); it->Next()) {
    std::cout << "  " << it->key().ToString() << ": " << it->value().ToString()
              << std::endl;
  }
  delete it;
  std::cout << std::endl;

  std::cout << "Step 8: Flushing and closing database..." << std::endl;
  // Flush all data from main db to sst files. Release db.
  if (flushAtEnd) {
    db->Flush(FlushOptions());
    std::cout << "  Flushed data to SST files (will be uploaded to OSS)" << std::endl;
  }
  delete db;
  std::cout << "  Database closed" << std::endl << std::endl;

  fprintf(stdout, "✓ Successfully used db at path %s with OSS bucket %s/%s.\n",
          kDBPath.c_str(), kOssBucket.c_str(), kOssObjectPrefix.c_str());
  fprintf(stdout, "✓ Data has been uploaded to OSS!\n");
  return 0;
}


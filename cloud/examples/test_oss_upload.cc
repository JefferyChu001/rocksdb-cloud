// Direct test program to upload a file to Aliyun OSS using RocksDB Cloud storage provider
#include <cstdio>
#include <iostream>
#include <string>
#include <fstream>
#include <memory>

#include "rocksdb/cloud/cloud_file_system.h"
#include "rocksdb/cloud/cloud_storage_provider.h"
#include "rocksdb/env.h"
#include "rocksdb/status.h"
#include "rocksdb/options.h"

using namespace ROCKSDB_NAMESPACE;

// OSS Configuration
std::string kOssEndpoint = "oss-cn-shanghai-internal.aliyuncs.com";
std::string kOssAccessKeyId = "";
std::string kOssSecretAccessKey = "";
std::string kOssBucket = "dw-otel-automq-kafka-t1";
std::string kOssRegion = "oss-cn-shanghai";

// File to upload
std::string kLocalFile = "/Users/admin/Downloads/h6pz85Xg-14_00_24-10.51.71.json";
std::string kOssObjectPath = "test/h6pz85Xg-14_00_24-10.51.71.json";


int main() {
  std::cout << "=== Direct Aliyun OSS Upload Test ===" << std::endl;
  std::cout << "Endpoint: " << kOssEndpoint << std::endl;
  std::cout << "Bucket: " << kOssBucket << std::endl;
  std::cout << "Region: " << kOssRegion << std::endl;
  std::cout << "Local file: " << kLocalFile << std::endl;
  std::cout << "OSS object path: " << kOssObjectPath << std::endl;
  std::cout << std::endl;

  // Set environment variables for OSS
  setenv("ALIYUN_OSS_ACCESS_KEY_ID", kOssAccessKeyId.c_str(), 1);
  setenv("ALIYUN_OSS_SECRET_ACCESS_KEY", kOssSecretAccessKey.c_str(), 1);
  setenv("ALIYUN_OSS_ENDPOINT", kOssEndpoint.c_str(), 1);
  setenv("ALIYUN_OSS_REGION", kOssRegion.c_str(), 1);

  std::cout << "Step 1: Environment variables set." << std::endl;

  // Check if file exists
  std::ifstream test_file(kLocalFile);
  if (!test_file.good()) {
    fprintf(stderr, "Error: File does not exist: %s\n", kLocalFile.c_str());
    return -1;
  }

  // Get file size
  test_file.seekg(0, std::ios::end);
  size_t file_size = test_file.tellg();
  test_file.close();

  std::cout << "Step 2: File exists. Size: " << file_size << " bytes" << std::endl;
  std::cout << std::endl;

  // Configure cloud file system options
  CloudFileSystemOptions cloud_fs_options;

  // Only set dest bucket (for uploading to OSS)
  // Leave src bucket empty since we're not reading from cloud
  cloud_fs_options.dest_bucket.SetBucketName(kOssBucket, "");
  cloud_fs_options.dest_bucket.SetObjectPath("");
  cloud_fs_options.dest_bucket.SetRegion(kOssRegion);

  cloud_fs_options.create_bucket_if_missing = false;  // Bucket already exists
  cloud_fs_options.skip_cloud_files_in_getchildren = true;  // Don't list cloud files
  std::cout << "Step 3: Creating OSS file system..." << std::endl;

  // Create OSS file system
  // src parameters are empty (we're only uploading, not reading from cloud)
  // dest parameters point to the OSS bucket with "segment" prefix
  CloudFileSystem* cfs = nullptr;
  Status s = CloudFileSystemEnv::NewOssFileSystem(
      FileSystem::Default(),
      /* src_bucket_name */ "",
      /* src_object_prefix */ "",
      /* src_bucket_region */ "",
      /* dest_bucket_name */ kOssBucket,
      /* dest_object_prefix */ "",
      /* dest_bucket_region */ kOssRegion,
      cloud_fs_options, nullptr, &cfs);

  if (!s.ok()) {
    fprintf(stderr, "Failed to create OSS file system: %s\n",
            s.ToString().c_str());
    return -1;
  }

  std::cout << "Step 4: OSS file system created successfully." << std::endl;

  // Get storage provider
  auto storage_provider = cfs->GetStorageProvider();
  if (!storage_provider) {
    fprintf(stderr, "Failed to get storage provider\n");
    delete cfs;
    return -1;
  }

  std::cout << "Step 5: Storage provider obtained." << std::endl;
  std::cout << std::endl;

  // Check if bucket exists
  std::cout << "Step 6: Checking if bucket exists..." << std::endl;
  IOStatus ios = storage_provider->ExistsBucket(kOssBucket);
  if (!ios.ok()) {
    fprintf(stderr, "Bucket check failed: %s\n", ios.ToString().c_str());
    fprintf(stderr, "Note: Bucket may not exist or credentials may be incorrect.\n");
    delete cfs;
    return -1;
  }
  std::cout << "Step 7: Bucket exists!" << std::endl;
  std::cout << std::endl;

  // Upload file to OSS
  std::cout << "Step 8: Uploading file to OSS..." << std::endl;
  std::cout << "  From: " << kLocalFile << std::endl;
  std::cout << "  To: " << kOssBucket << "/" << kOssObjectPath << std::endl;

  PutObjectOptions put_options;
  ios = storage_provider->PutCloudObject(kLocalFile, kOssBucket, kOssObjectPath, put_options);

  if (!ios.ok()) {
    fprintf(stderr, "Failed to upload file: %s\n", ios.ToString().c_str());
    delete cfs;
    return -1;
  }

  std::cout << "Step 9: File uploaded successfully!" << std::endl;
  std::cout << std::endl;

  // Verify the upload by checking if object exists
  std::cout << "Step 10: Verifying upload..." << std::endl;
  ios = storage_provider->ExistsCloudObject(kOssBucket, kOssObjectPath);
  if (!ios.ok()) {
    fprintf(stderr, "Verification failed: Object not found in OSS\n");
    delete cfs;
    return -1;
  }
  std::cout << "Step 11: Verification passed! Object exists in OSS." << std::endl;
  std::cout << std::endl;

  // Get object metadata
  std::cout << "Step 12: Getting object metadata..." << std::endl;
  CloudObjectInformation info;
  ios = storage_provider->GetCloudObjectMetadata(kOssBucket, kOssObjectPath, &info);
  if (ios.ok()) {
    std::cout << "Object metadata:" << std::endl;
    std::cout << "  Size: " << info.size << " bytes" << std::endl;
    std::cout << "  Content hash: " << info.content_hash << std::endl;
    std::cout << "  Modification time: " << info.modification_time << std::endl;
  } else {
    std::cout << "Could not get metadata (non-fatal): " << ios.ToString() << std::endl;
  }
  std::cout << std::endl;

  // Clean up
  delete cfs;

  std::cout << "=== Upload Test Completed Successfully! ===" << std::endl;
  std::cout << "File has been uploaded to:" << std::endl;
  std::cout << "  Bucket: " << kOssBucket << std::endl;
  std::cout << "  Path: " << kOssObjectPath << std::endl;
  std::cout << "  Access URL: https://" << kOssBucket << "." << kOssEndpoint
            << "/" << kOssObjectPath << std::endl;

  return 0;
}


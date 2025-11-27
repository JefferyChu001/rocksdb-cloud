#include <iostream>
#include <cstdlib>
#include "rocksdb/cloud/db_cloud.h"
#include "rocksdb/options.h"

using namespace ROCKSDB_NAMESPACE;

int main() {
  std::cout << "=== Testing OSS Storage Provider ===" << std::endl;

  // Set environment variables
  setenv("ALIYUN_OSS_ACCESS_KEY_ID", "", 1);
  setenv("ALIYUN_OSS_SECRET_ACCESS_KEY", "", 1);
  setenv("ALIYUN_OSS_ENDPOINT", "https://oss-cn-shanghai-internal.aliyuncs.com", 1);

  std::string bucket = "dw-otel-automq-kafka-t1";
  std::string region = "oss-cn-shanghai";
  std::string prefix = "segment";

  // Create cloud file system options
  CloudFileSystemOptions cloud_fs_options;
  cloud_fs_options.src_bucket.SetBucketName(bucket, "");
  cloud_fs_options.src_bucket.SetObjectPath(prefix);
  cloud_fs_options.src_bucket.SetRegion(region);
  cloud_fs_options.dest_bucket.SetBucketName(bucket, "");
  cloud_fs_options.dest_bucket.SetObjectPath(prefix);
  cloud_fs_options.dest_bucket.SetRegion(region);
  cloud_fs_options.create_bucket_if_missing = false;  // Don't try to create
  cloud_fs_options.keep_local_sst_files = true;

  std::cout << "Creating OSS file system..." << std::endl;
  std::cout << "  Bucket: " << bucket << std::endl;
  std::cout << "  Region: " << region << std::endl;
  std::cout << "  Prefix: " << prefix << std::endl;
  std::cout << "  create_bucket_if_missing: " << cloud_fs_options.create_bucket_if_missing << std::endl;

  CloudFileSystem* cfs;
  Status s = CloudFileSystemEnv::NewOssFileSystem(
      FileSystem::Default(),
      bucket,  // src_bucket_name
      prefix,  // src_object_prefix
      region,  // src_bucket_region
      bucket,  // dest_bucket_name
      prefix,  // dest_object_prefix
      region,  // dest_bucket_region
      cloud_fs_options,
      nullptr,
      &cfs);

  if (!s.ok()) {
    std::cerr << "Failed to create OSS file system: " << s.ToString() << std::endl;
    return 1;
  }

  std::cout << "✓ OSS file system created successfully!" << std::endl;

  delete cfs;
  return 0;
}


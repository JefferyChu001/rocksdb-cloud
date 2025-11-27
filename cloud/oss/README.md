# Aliyun OSS Support for RocksDB Cloud

This directory contains the implementation of Aliyun Object Storage Service (OSS) support for RocksDB Cloud.

## Overview

The Aliyun OSS support allows RocksDB Cloud to use Aliyun OSS as the cloud storage backend, similar to how it supports AWS S3. This enables users in China and other regions to leverage Aliyun's cloud infrastructure for their RocksDB deployments.

## Files

- `oss_file_system.h` - Header file for the OSS file system implementation
- `oss_file_system.cc` - Implementation of the OSS file system
- `oss_storage_provider.h` - Header file for the OSS storage provider
- `oss_storage_provider.cc` - Implementation of the OSS storage provider

## Building with OSS Support

To build RocksDB Cloud with Aliyun OSS support, you need to:

1. Install the Aliyun OSS C++ SDK (already included in the `aliyun-oss-cpp-sdk` directory)

2. Build with the `USE_ALIYUN_OSS` flag:

```bash
make USE_ALIYUN_OSS=1
```

Or with CMake:

```bash
cmake -DUSE_ALIYUN_OSS=ON ..
make
```

## Usage

### Environment Variables

Set the following environment variables before running your application:

```bash
export ALIYUN_OSS_ACCESS_KEY_ID=your_access_key_id
export ALIYUN_OSS_SECRET_ACCESS_KEY=your_secret_access_key
export ALIYUN_OSS_ENDPOINT=oss-cn-hangzhou.aliyuncs.com  # or your region endpoint
export ALIYUN_OSS_REGION=oss-cn-hangzhou  # optional, defaults to oss-cn-hangzhou
```

### Example Code

```cpp
#include "rocksdb/cloud/db_cloud.h"
#include "rocksdb/options.h"

using namespace ROCKSDB_NAMESPACE;

int main() {
  CloudFileSystemOptions cloud_fs_options;
  
  // Configure buckets
  std::string bucket_name = "my-rocksdb-bucket";
  std::string region = "oss-cn-hangzhou";
  
  cloud_fs_options.src_bucket.SetBucketName(bucket_name, "rockset.");
  cloud_fs_options.dest_bucket.SetBucketName(bucket_name, "rockset.");
  
  // Create OSS file system
  CloudFileSystem* cfs;
  Status s = CloudFileSystem::NewOssFileSystem(
      FileSystem::Default(), 
      bucket_name, "/db/path", region,
      bucket_name, "/db/path", region,
      cloud_fs_options, nullptr, &cfs);
  
  if (!s.ok()) {
    // Handle error
    return -1;
  }
  
  std::shared_ptr<FileSystem> cloud_fs(cfs);
  auto cloud_env = NewCompositeEnv(cloud_fs);
  
  Options options;
  options.env = cloud_env.get();
  options.create_if_missing = true;
  
  DBCloud* db;
  s = DBCloud::Open(options, "/tmp/rocksdb_oss", "", 0, &db);
  
  // Use the database...
  
  delete db;
  return 0;
}
```

## Features

The OSS implementation supports all the standard cloud storage operations:

- **Bucket Operations**: Create, check existence
- **Object Operations**: Put, Get, Delete, List, Copy
- **Metadata Operations**: Get/Set object metadata
- **File Operations**: Read/Write files to/from OSS

## Configuration Options

The OSS file system supports the same configuration options as the AWS S3 implementation:

- `keep_local_sst_files`: Keep local copies of SST files
- `keep_local_log_files`: Keep local copies of log files
- `server_side_encryption`: Enable server-side encryption (OSS supports this)
- `create_bucket_if_missing`: Automatically create bucket if it doesn't exist
- `run_purger`: Run background purger thread

## Regions

Common Aliyun OSS regions:

- `oss-cn-hangzhou`: China (Hangzhou)
- `oss-cn-shanghai`: China (Shanghai)
- `oss-cn-beijing`: China (Beijing)
- `oss-cn-shenzhen`: China (Shenzhen)
- `oss-cn-hongkong`: China (Hong Kong)
- `oss-ap-southeast-1`: Singapore
- `oss-us-west-1`: US West (Silicon Valley)
- `oss-us-east-1`: US East (Virginia)

For a complete list, see: https://www.alibabacloud.com/help/en/oss/user-guide/regions-and-endpoints

## Example

See `cloud/examples/cloud_oss_durable_example.cc` for a complete working example.

## Notes

1. OSS bucket names must be globally unique across all Aliyun users
2. Bucket names must be 3-63 characters long
3. Bucket names can only contain lowercase letters, numbers, and hyphens
4. The OSS SDK must be initialized before creating any OssFileSystem instances
5. Credentials can be provided via environment variables or programmatically

## Troubleshooting

### Common Issues

1. **Authentication Errors**: Make sure your access key ID and secret access key are correct
2. **Bucket Not Found**: Ensure the bucket exists or set `create_bucket_if_missing = true`
3. **Region Mismatch**: Verify that the endpoint matches your bucket's region
4. **Network Issues**: Check firewall settings and network connectivity to OSS endpoints

## License

This implementation follows the same license as RocksDB Cloud.


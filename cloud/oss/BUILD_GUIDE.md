# Aliyun OSS Support Configuration Guide

## Building RocksDB Cloud with Aliyun OSS Support

### Prerequisites

1. **Aliyun OSS C++ SDK** - Already included in the `aliyun-oss-cpp-sdk` directory
2. **Build Tools** - GCC/Clang, CMake or Make
3. **Dependencies** - OpenSSL, libcurl

### Build Instructions

#### Using Make

```bash
# Build with Aliyun OSS support
cd /path/to/rocksdb-cloud
make USE_ALIYUN_OSS=1 -j$(nproc)

# Build examples
make USE_ALIYUN_OSS=1 -C cloud/examples cloud_oss_durable_example
```

#### Using CMake

```bash
cd /path/to/rocksdb-cloud
mkdir build
cd build
cmake -DUSE_ALIYUN_OSS=ON ..
make -j$(nproc)
```

### Environment Setup

Before running applications with OSS support, set these environment variables:

```bash
# Required
export ALIYUN_OSS_ACCESS_KEY_ID="your_access_key_id"
export ALIYUN_OSS_SECRET_ACCESS_KEY="your_secret_access_key"
export ALIYUN_OSS_ENDPOINT="oss-cn-hangzhou.aliyuncs.com"

# Optional (defaults to oss-cn-hangzhou)
export ALIYUN_OSS_REGION="oss-cn-hangzhou"
```

### Compilation Flags

The following compilation flags are used to enable OSS support:

- `USE_ALIYUN_OSS=1` - Enable Aliyun OSS support
- `ROCKSDB_LITE=0` - Ensure cloud features are enabled (default)

### Linking

When linking your application against RocksDB Cloud with OSS support, ensure you link against:

- `rocksdb` - Main RocksDB library
- `rocksdb_cloud` - Cloud extensions (if built separately)
- `alibabacloud-oss` - Aliyun OSS SDK

Example:

```bash
g++ -o my_app my_app.cc -lrocksdb -lrocksdb_cloud -lalibabacloud-oss
```

### Verifying OSS Support

To verify that RocksDB Cloud was built with OSS support:

```bash
# Check if OSS symbols are present in the library
nm -D librocksdb.so | grep -i oss

# Or run the example
./cloud/examples/cloud_oss_durable_example
```

### Troubleshooting Build Issues

#### Issue: "USE_ALIYUN_OSS not defined"

**Solution**: Make sure you're passing the flag to the build command:
```bash
make USE_ALIYUN_OSS=1
```

#### Issue: "Cannot find alibabacloud/oss headers"

**Solution**: Ensure the Aliyun OSS SDK is properly installed:
```bash
# The SDK should be in aliyun-oss-cpp-sdk directory
ls -la aliyun-oss-cpp-sdk/sdk/include/alibabacloud/oss/
```

#### Issue: "Linking errors with OSS library"

**Solution**: Check that the OSS SDK library is built:
```bash
# Build the OSS SDK if needed
cd aliyun-oss-cpp-sdk
mkdir build
cd build
cmake ..
make
```

### Integration with Existing Projects

To integrate RocksDB Cloud with OSS support into your project:

1. **Include Headers**:
```cpp
#include "rocksdb/cloud/db_cloud.h"
#include "rocksdb/cloud/cloud_file_system.h"
```

2. **Link Libraries**:
```bash
-lrocksdb -lrocksdb_cloud -lalibabacloud-oss
```

3. **Use in Code**:
```cpp
using namespace ROCKSDB_NAMESPACE;

// Create OSS file system
CloudFileSystem* cfs;
Status s = CloudFileSystem::NewOssFileSystem(
    FileSystem::Default(),
    bucket_name, object_prefix, region,
    bucket_name, object_prefix, region,
    cloud_options, logger, &cfs);
```

### Performance Tuning

For optimal performance with Aliyun OSS:

1. **Connection Pooling**: The OSS SDK handles connection pooling automatically
2. **Batch Operations**: Use batch operations for multiple objects when possible
3. **Region Selection**: Choose a region close to your application
4. **Caching**: Enable `keep_local_sst_files` to cache files locally

### Security Considerations

1. **Credentials**: Never hardcode credentials; use environment variables or IAM roles
2. **Encryption**: Enable server-side encryption for sensitive data
3. **Access Control**: Use Aliyun RAM policies to restrict access
4. **Audit**: Enable OSS logging for audit trails

### Next Steps

- See `cloud/oss/README.md` for usage examples
- See `cloud/examples/cloud_oss_durable_example.cc` for a complete example
- Refer to Aliyun OSS documentation: https://www.alibabacloud.com/help/en/oss


# Quick Start Guide - Aliyun OSS Support for RocksDB Cloud

## 快速开始指南 - RocksDB Cloud 阿里云OSS支持

### 1. 前置条件 (Prerequisites)

- RocksDB Cloud 源代码
- Aliyun OSS 账号和访问密钥
- C++ 编译器 (GCC 7+ 或 Clang 5+)
- CMake 3.10+ 或 Make

### 2. 获取访问密钥 (Get Access Keys)

1. 登录阿里云控制台
2. 进入 AccessKey 管理页面
3. 创建或获取 AccessKey ID 和 AccessKey Secret
4. 记录 OSS Endpoint（如：oss-cn-hangzhou.aliyuncs.com）

### 3. 设置环境变量 (Set Environment Variables)

```bash
export ALIYUN_OSS_ACCESS_KEY_ID="your_access_key_id"
export ALIYUN_OSS_SECRET_ACCESS_KEY="your_secret_access_key"
export ALIYUN_OSS_ENDPOINT="oss-cn-hangzhou.aliyuncs.com"
export ALIYUN_OSS_REGION="oss-cn-hangzhou"
```

### 4. 编译 (Build)

```bash
cd /path/to/rocksdb-cloud

# 使用 Make
make USE_ALIYUN_OSS=1 -j$(nproc)

# 或使用 CMake
mkdir build && cd build
cmake -DUSE_ALIYUN_OSS=ON ..
make -j$(nproc)
```

### 5. 运行示例 (Run Example)

```bash
# 编译示例
make USE_ALIYUN_OSS=1 -C cloud/examples cloud_oss_durable_example

# 运行示例
./cloud/examples/cloud_oss_durable_example
```

### 6. 在你的代码中使用 (Use in Your Code)

```cpp
#include "rocksdb/cloud/db_cloud.h"
#include "rocksdb/options.h"

using namespace ROCKSDB_NAMESPACE;

int main() {
    // 1. 配置云文件系统选项
    CloudFileSystemOptions cloud_fs_options;
    
    // 2. 设置存储桶信息
    std::string bucket_name = "my-rocksdb-bucket";
    std::string region = "oss-cn-hangzhou";
    
    cloud_fs_options.src_bucket.SetBucketName(bucket_name, "rockset.");
    cloud_fs_options.dest_bucket.SetBucketName(bucket_name, "rockset.");
    
    // 3. 创建 OSS 文件系统
    CloudFileSystem* cfs;
    Status s = CloudFileSystem::NewOssFileSystem(
        FileSystem::Default(),
        bucket_name, "/db/path", region,
        bucket_name, "/db/path", region,
        cloud_fs_options, nullptr, &cfs);
    
    if (!s.ok()) {
        fprintf(stderr, "Failed to create OSS file system: %s\n", 
                s.ToString().c_str());
        return -1;
    }
    
    // 4. 创建云环境
    std::shared_ptr<FileSystem> cloud_fs(cfs);
    auto cloud_env = NewCompositeEnv(cloud_fs);
    
    // 5. 配置数据库选项
    Options options;
    options.env = cloud_env.get();
    options.create_if_missing = true;
    
    // 6. 打开数据库
    DBCloud* db;
    s = DBCloud::Open(options, "/tmp/rocksdb_oss", "", 0, &db);
    
    if (!s.ok()) {
        fprintf(stderr, "Failed to open database: %s\n", 
                s.ToString().c_str());
        return -1;
    }
    
    // 7. 使用数据库
    // 写入数据
    s = db->Put(WriteOptions(), "key1", "value1");
    assert(s.ok());
    
    // 读取数据
    std::string value;
    s = db->Get(ReadOptions(), "key1", &value);
    assert(s.ok());
    assert(value == "value1");
    
    // 8. 关闭数据库
    delete db;
    
    return 0;
}
```

### 7. 编译你的程序 (Compile Your Program)

```bash
g++ -std=c++17 \
    -I/path/to/rocksdb-cloud/include \
    -L/path/to/rocksdb-cloud \
    your_program.cc \
    -lrocksdb \
    -lpthread \
    -ldl \
    -lz \
    -lbz2 \
    -lsnappy \
    -llz4 \
    -lzstd \
    -o your_program
```

### 8. 常见问题 (Common Issues)

#### 问题：认证失败
```
Error: InvalidAccessKeyId
```
**解决方案**：检查环境变量是否正确设置

#### 问题：找不到存储桶
```
Error: NoSuchBucket
```
**解决方案**：
1. 确保存储桶已创建
2. 或设置 `cloud_fs_options.create_bucket_if_missing = true`

#### 问题：区域不匹配
```
Error: RequestTimeTooSkewed
```
**解决方案**：确保 ALIYUN_OSS_ENDPOINT 与存储桶所在区域匹配

### 9. 配置选项 (Configuration Options)

```cpp
CloudFileSystemOptions cloud_fs_options;

// 保留本地 SST 文件
cloud_fs_options.keep_local_sst_files = true;

// 保留本地日志文件
cloud_fs_options.keep_local_log_files = true;

// 自动创建存储桶
cloud_fs_options.create_bucket_if_missing = true;

// 启用服务器端加密
cloud_fs_options.server_side_encryption = true;

// 运行清理线程
cloud_fs_options.run_purger = true;
```

### 10. 下一步 (Next Steps)

- 阅读完整文档：`cloud/oss/README.md`
- 查看构建指南：`cloud/oss/BUILD_GUIDE.md`
- 查看实现总结：`OSS_IMPLEMENTATION_SUMMARY.md`
- 参考 AWS S3 文档了解更多高级功能

### 11. 获取帮助 (Get Help)

如果遇到问题：
1. 检查环境变量是否正确设置
2. 查看日志输出
3. 参考文档中的故障排除部分
4. 查看示例代码

### 12. 性能优化建议 (Performance Tips)

1. **选择合适的区域** - 选择离应用最近的区域
2. **启用本地缓存** - 设置 `keep_local_sst_files = true`
3. **调整并发数** - 根据网络带宽调整
4. **使用批量操作** - 尽可能使用批量操作

---

**祝你使用愉快！Happy coding with RocksDB Cloud and Aliyun OSS!**


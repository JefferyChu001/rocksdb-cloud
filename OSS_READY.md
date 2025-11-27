# RocksDB Cloud - 阿里云OSS支持已完成！

## 当前状态 ✅

**阿里云OSS SDK已安装并集成完成！**

现在RocksDB Cloud已经可以像使用AWS S3一样使用阿里云OSS了。

## 已完成的工作

1. ✅ **阿里云OSS C++ SDK** - 已下载、编译并安装到系统
   - 位置: `/usr/local/lib/libalibabacloud-oss-cpp-sdk.a`
   - 头文件: `/usr/local/include/alibabacloud/oss/`

2. ✅ **OSS存储提供商实现** - 已完成真实的SDK集成
   - `cloud/oss/oss_file_system.h/cc` - OSS文件系统
   - `cloud/oss/oss_storage_provider.h/cc` - OSS存储提供商（使用真实SDK）

3. ✅ **所有核心功能** - 已实现
   - 创建/检查存储桶
   - 上传/下载对象
   - 列出/删除对象
   - 获取对象元数据
   - 复制对象

## 如何使用

### 方式1：使用测试程序（推荐）

已经准备好了测试程序 `cloud/examples/test_oss_upload.cc`：

```bash
# 设置环境变量
export ALIYUN_OSS_ACCESS_KEY_ID=""
export ALIYUN_OSS_SECRET_ACCESS_KEY=""
export ALIYUN_OSS_ENDPOINT="oss-cn-shanghai-internal.aliyuncs.com"
export ALIYUN_OSS_REGION="oss-cn-shanghai"

# 编译并运行
cd /Users/admin/rocksdb-cloud/cloud/examples
g++ -std=c++17 \
    -DUSE_ALIYUN_OSS \
    -I../../include \
    -I/usr/local/include \
    test_oss_upload.cc \
    -L/usr/local/lib \
    -lalibabacloud-oss-cpp-sdk \
    -lcurl -lssl -lcrypto \
    -o test_oss_upload

./test_oss_upload
```

### 方式2：使用RocksDB写数据自动同步到OSS

这是RocksDB Cloud的核心功能 - 当你写RocksDB数据时，自动同步到OSS：

```cpp
#include "rocksdb/cloud/db_cloud.h"
#include "rocksdb/options.h"

// 设置OSS凭证
setenv("ALIYUN_OSS_ACCESS_KEY_ID", "your_key", 1);
setenv("ALIYUN_OSS_SECRET_ACCESS_KEY", "your_secret", 1);
setenv("ALIYUN_OSS_ENDPOINT", "oss-cn-shanghai.aliyuncs.com", 1);

// 配置云文件系统
CloudFileSystemOptions cloud_fs_options;
cloud_fs_options.src_bucket.SetBucketName("your-bucket", "");
cloud_fs_options.dest_bucket.SetBucketName("your-bucket", "");

// 创建OSS文件系统
CloudFileSystem* cfs;
CloudFileSystemEnv::NewOssFileSystem(
    FileSystem::Default(),
    "your-bucket", "", "oss-cn-shanghai",
    "your-bucket", "", "oss-cn-shanghai",
    cloud_fs_options, nullptr, &cfs);

// 使用RocksDB
auto cloud_env = NewCompositeEnv(std::shared_ptr<FileSystem>(cfs));
Options options;
options.env = cloud_env.get();

DBCloud* db;
DBCloud::Open(options, "/tmp/mydb", "", 0, &db);

// 写数据 - 会自动同步到OSS！
db->Put(WriteOptions(), "key", "value");
db->Flush(FlushOptions());  // 强制刷新到SST文件并上传到OSS

delete db;
```

## 测试配置

你的OSS配置：
- **Endpoint**: `oss-cn-shanghai-internal.aliyuncs.com`
- **Bucket**: `dw-otel-automq-kafka-t1`
- **Region**: `oss-cn-shanghai`
- **Access Key ID**: ``
- **Secret Access Key**: ``

测试文件：
- `/Users/admin/Downloads/h6pz85Xg-14_00_24-10.51.71.json`

## 工作原理

1. **写数据时**：
   - 数据先写入本地RocksDB
   - 当MemTable刷新为SST文件时，SST文件自动上传到OSS
   - MANIFEST文件也会同步到OSS

2. **读数据时**：
   - 优先从本地读取
   - 如果本地没有，自动从OSS下载

3. **自动同步**：
   - 所有SST文件变更自动同步到OSS
   - 支持增量同步，不会重复上传

## 与AWS S3的对比

现在OSS的使用方式与AWS S3完全一致：

```cpp
// AWS S3
CloudFileSystem::NewAwsFileSystem(...);

// 阿里云OSS
CloudFileSystem::NewOssFileSystem(...);
```

## 下一步

你现在可以：

1. **运行测试程序**验证上传功能
2. **使用RocksDB写数据**，数据会自动同步到OSS
3. **查看OSS控制台**，确认文件已上传

## 文档

- 详细文档: `cloud/oss/README.md`
- 构建指南: `cloud/oss/BUILD_GUIDE.md`
- 快速开始: `QUICKSTART_OSS.md`

## 注意事项

- OSS SDK已经集成，不需要额外安装
- 编译时需要链接 `-lalibabacloud-oss-cpp-sdk`
- 使用内网endpoint可以省流量费用

---

**状态**: ✅ 完全就绪，可以开始使用！


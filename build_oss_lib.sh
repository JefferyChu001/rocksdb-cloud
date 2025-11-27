# 简单编译OSS支持库的脚本

cd /Users/admin/rocksdb-cloud

# 重新编译整个库，包含OSS支持
make clean
make USE_ALIYUN_OSS=1 USE_RTTI=1 EXTRA_CXXFLAGS="-Wno-error=unused-variable -I/usr/local/include" EXTRA_LDFLAGS="-L/usr/local/lib -lalibabacloud-oss-cpp-sdk" static_lib -j8

# 编译OSS源文件并添加到库中
g++ -c -std=c++17 -DUSE_ALIYUN_OSS -DUSE_RTTI -frtti \
    -I. -Iinclude -I/usr/local/include -I/opt/homebrew/opt/openssl@3/include \
    -Wno-error=unused-variable \
    cloud/oss/oss_file_system.cc -o cloud/oss/oss_file_system.o

g++ -c -std=c++17 -DUSE_ALIYUN_OSS -DUSE_RTTI -frtti \
    -I. -Iinclude -I/usr/local/include -I/opt/homebrew/opt/openssl@3/include \
    -Wno-error=unused-variable \
    cloud/oss/oss_storage_provider.cc -o cloud/oss/oss_storage_provider.o

# 添加到库中
ar rs librocksdb.a cloud/oss/oss_file_system.o cloud/oss/oss_storage_provider.o

echo "OSS support added to librocksdb.a"


#!/bin/bash
# 编译和测试OSS支持的脚本

set -e

echo "================================"
echo "编译RocksDB Cloud with OSS支持"
echo "================================"

cd /Users/admin/rocksdb-cloud

# 设置环境变量
export USE_ALIYUN_OSS=1
export ALIYUN_OSS_ACCESS_KEY_ID=""
export ALIYUN_OSS_SECRET_ACCESS_KEY=""
export ALIYUN_OSS_ENDPOINT="oss-cn-shanghai-internal.aliyuncs.com"
export ALIYUN_OSS_REGION="oss-cn-shanghai"

echo "步骤 1: 清理旧的编译文件..."
make clean || true

echo ""
echo "步骤 2: 编译测试程序..."
cd cloud/examples

# 编译test_oss_upload
g++ -std=c++17 \
    -DUSE_ALIYUN_OSS \
    -I../../include \
    -I/usr/local/include \
    -L../../ \
    -L/usr/local/lib \
    test_oss_upload.cc \
    -lrocksdb \
    -lalibabacloud-oss-cpp-sdk \
    -lpthread \
    -ldl \
    -lz \
    -lbz2 \
    -lsnappy \
    -llz4 \
    -lzstd \
    -lcurl \
    -lssl \
    -lcrypto \
    -o test_oss_upload

echo ""
echo "步骤 3: 运行测试..."
./test_oss_upload

echo ""
echo "================================"
echo "测试完成!"
echo "================================"


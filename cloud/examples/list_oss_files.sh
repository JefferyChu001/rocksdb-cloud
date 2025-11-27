#!/bin/bash
# List files in OSS bucket using aliyun CLI

BUCKET="dw-otel-automq-kafka-t1"
PREFIX="stream_test"

echo "=== OSS Files in ${BUCKET}/${PREFIX} ==="
echo ""

# You need aliyun CLI installed to run this
# brew install aliyun-cli

# Configure first:
# aliyun configure

echo "Files in stream_test/:"
# aliyun oss ls oss://${BUCKET}/${PREFIX}/ --recursive

echo ""
echo "Note: Install aliyun CLI to list files, or check OSS console directly"
echo "URL: https://oss.console.aliyun.com/bucket/oss-cn-shanghai/${BUCKET}/object?path=${PREFIX}/"


#include <iostream>
#include <string>
#include <cstdlib>
#include "alibabacloud/oss/OssClient.h"

using namespace AlibabaCloud::OSS;

int main() {
  std::string endpoint = "https://oss-cn-shanghai-internal.aliyuncs.com";
  std::string ak = "";
  std::string sk = "";
  std::string bucket = "dw-otel-automq-kafka-t1";

  std::cout << "=== Testing Bucket Existence Check ===" << std::endl;
  std::cout << "Endpoint: " << endpoint << std::endl;
  std::cout << "Bucket: " << bucket << std::endl << std::endl;

  // Initialize SDK
  InitializeSdk();

  // Create OSS client
  ClientConfiguration conf;
  conf.enableCrc64 = false;
  OssClient client(endpoint, ak, sk, conf);

  // Test 1: DoesBucketExist
  std::cout << "Test 1: DoesBucketExist()" << std::endl;
  bool exists = client.DoesBucketExist(bucket);
  std::cout << "  Result: " << (exists ? "true" : "false") << std::endl << std::endl;

  // Test 2: GetBucketInfo
  std::cout << "Test 2: GetBucketInfo()" << std::endl;
  auto info_outcome = client.GetBucketInfo(bucket);
  if (info_outcome.isSuccess()) {
    std::cout << "  Result: Success" << std::endl;
  } else {
    std::cout << "  Result: Failed" << std::endl;
    std::cout << "  Error Code: " << info_outcome.error().Code() << std::endl;
    std::cout << "  Error Message: " << info_outcome.error().Message() << std::endl;
  }
  std::cout << std::endl;

  // Test 3: ListObjects with max 1
  std::cout << "Test 3: ListObjects(maxKeys=1)" << std::endl;
  ListObjectsRequest request(bucket);
  request.setMaxKeys(1);
  auto list_outcome = client.ListObjects(request);
  if (list_outcome.isSuccess()) {
    std::cout << "  Result: Success" << std::endl;
    std::cout << "  Object count: " << list_outcome.result().ObjectSummarys().size() << std::endl;
  } else {
    std::cout << "  Result: Failed" << std::endl;
    std::cout << "  Error Code: " << list_outcome.error().Code() << std::endl;
    std::cout << "  Error Message: " << list_outcome.error().Message() << std::endl;
  }
  std::cout << std::endl;

  // Test 4: Try to create bucket
  std::cout << "Test 4: CreateBucket()" << std::endl;
  CreateBucketRequest create_request(bucket);
  auto create_outcome = client.CreateBucket(create_request);
  if (create_outcome.isSuccess()) {
    std::cout << "  Result: Success (bucket created)" << std::endl;
  } else {
    std::cout << "  Result: Failed" << std::endl;
    std::cout << "  Error Code: " << create_outcome.error().Code() << std::endl;
    std::cout << "  Error Message: " << create_outcome.error().Message() << std::endl;
    
    // Check if it's because bucket already exists
    if (create_outcome.error().Code() == "BucketAlreadyExists" ||
        create_outcome.error().Code() == "BucketAlreadyOwnedByYou") {
      std::cout << "  Note: This is expected - bucket already exists" << std::endl;
    }
  }

  ShutdownSdk();
  return 0;
}


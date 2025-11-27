#include <iostream>
#include <alibabacloud/oss/OssClient.h>

using namespace AlibabaCloud::OSS;

int main() {
  // Get credentials from environment
  const char* ak = getenv("ALIYUN_OSS_ACCESS_KEY_ID");
  const char* sk = getenv("ALIYUN_OSS_SECRET_ACCESS_KEY");
  const char* endpoint = getenv("ALIYUN_OSS_ENDPOINT");
  
  if (!ak || !sk || !endpoint) {
    std::cerr << "Missing environment variables" << std::endl;
    return 1;
  }
  
  std::cout << "Testing OSS bucket existence check..." << std::endl;
  std::cout << "Endpoint: " << endpoint << std::endl;
  std::cout << "Bucket: dw-otel-automq-kafka-t1" << std::endl;
  
  try {
    // Initialize SDK
    InitializeSdk();
    
    // Create client
    ClientConfiguration conf;
    OssClient client(endpoint, ak, sk, conf);
    
    // Check if bucket exists using DoesBucketExist
    std::string bucket = "dw-otel-automq-kafka-t1";
    bool exists = client.DoesBucketExist(bucket);
    std::cout << "DoesBucketExist result: " << (exists ? "YES" : "NO") << std::endl;

    // Also try GetBucketInfo
    auto outcome = client.GetBucketInfo(bucket);
    if (outcome.isSuccess()) {
      std::cout << "GetBucketInfo succeeded - bucket exists" << std::endl;
    } else {
      std::cout << "GetBucketInfo failed: " << outcome.error().Code()
                << " - " << outcome.error().Message() << std::endl;
    }
    
    // Try to list objects to verify access
    if (exists) {
      ListObjectsRequest request(bucket);
      request.setPrefix("segment");
      request.setMaxKeys(5);
      
      auto outcome = client.ListObjects(request);
      if (outcome.isSuccess()) {
        std::cout << "Successfully listed objects with prefix 'segment'" << std::endl;
        auto objects = outcome.result().ObjectSummarys();
        std::cout << "Found " << objects.size() << " objects" << std::endl;
        for (const auto& obj : objects) {
          std::cout << "  - " << obj.Key() << " (size: " << obj.Size() << ")" << std::endl;
        }
      } else {
        std::cout << "Failed to list objects: " << outcome.error().Code() 
                  << " - " << outcome.error().Message() << std::endl;
      }
    }
    
    ShutdownSdk();
    
  } catch (const std::exception& e) {
    std::cerr << "Exception: " << e.what() << std::endl;
    return 1;
  }
  
  return 0;
}


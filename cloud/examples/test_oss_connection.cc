#include <iostream>
#include <string>
#include <cstdlib>
#include <alibabacloud/oss/OssClient.h>

using namespace AlibabaCloud::OSS;

// Base64 decoding function
static const std::string base64_chars = 
    "ABCDEFGHIJKLMNOPQRSTUVWXYZ"
    "abcdefghijklmnopqrstuvwxyz"
    "0123456789+/";

static inline bool is_base64(unsigned char c) {
  return (isalnum(c) || (c == '+') || (c == '/'));
}

std::string base64_decode(const std::string& encoded_string) {
  int in_len = encoded_string.size();
  int i = 0;
  int j = 0;
  int in_ = 0;
  unsigned char char_array_4[4], char_array_3[3];
  std::string ret;

  while (in_len-- && (encoded_string[in_] != '=') && is_base64(encoded_string[in_])) {
    char_array_4[i++] = encoded_string[in_]; in_++;
    if (i == 4) {
      for (i = 0; i < 4; i++)
        char_array_4[i] = base64_chars.find(char_array_4[i]);

      char_array_3[0] = (char_array_4[0] << 2) + ((char_array_4[1] & 0x30) >> 4);
      char_array_3[1] = ((char_array_4[1] & 0xf) << 4) + ((char_array_4[2] & 0x3c) >> 2);
      char_array_3[2] = ((char_array_4[2] & 0x3) << 6) + char_array_4[3];

      for (i = 0; (i < 3); i++)
        ret += char_array_3[i];
      i = 0;
    }
  }

  if (i) {
    for (j = i; j < 4; j++)
      char_array_4[j] = 0;

    for (j = 0; j < 4; j++)
      char_array_4[j] = base64_chars.find(char_array_4[j]);

    char_array_3[0] = (char_array_4[0] << 2) + ((char_array_4[1] & 0x30) >> 4);
    char_array_3[1] = ((char_array_4[1] & 0xf) << 4) + ((char_array_4[2] & 0x3c) >> 2);
    char_array_3[2] = ((char_array_4[2] & 0x3) << 6) + char_array_4[3];

    for (j = 0; (j < i - 1); j++) ret += char_array_3[j];
  }

  return ret;
}

int main() {
  std::cout << "=== Testing OSS Connection ===" << std::endl;

  // Decode credentials
  std::string ak = base64_decode("");
  std::string sk = base64_decode("");
  std::string endpoint = "https://oss-cn-shanghai-internal.aliyuncs.com";
  std::string bucket = "dw-otel-automq-kafka-t1";

  std::cout << "Access Key: " << ak << std::endl;
  std::cout << "Endpoint: " << endpoint << std::endl;
  std::cout << "Bucket: " << bucket << std::endl << std::endl;

  // Create OSS client
  ClientConfiguration conf;
  conf.enableCrc64 = false;
  OssClient client(endpoint, ak, sk, conf);

  std::cout << "Testing bucket existence with DoesBucketExist..." << std::endl;
  bool bucketExists = client.DoesBucketExist(bucket);
  std::cout << "DoesBucketExist returned: " << (bucketExists ? "true" : "false") << std::endl;

  // Try a more direct approach - list objects
  std::cout << "\nTrying to list objects with prefix 'segment/'..." << std::endl;
  ListObjectsRequest request(bucket);
  request.setPrefix("segment/");
  request.setMaxKeys(10);

  auto listOutcome = client.ListObjects(request);
  if (listOutcome.isSuccess()) {
    std::cout << "✓ Successfully connected to OSS and listed objects:" << std::endl;
    int count = 0;
    for (const auto& object : listOutcome.result().ObjectSummarys()) {
      std::cout << "  - " << object.Key() << " (" << object.Size() << " bytes)" << std::endl;
      count++;
    }
    if (count == 0) {
      std::cout << "  (No objects found with prefix 'segment/')" << std::endl;
    }
    return 0;
  } else {
    std::cout << "✗ Failed to list objects" << std::endl;
    std::cout << "  Error Code: " << listOutcome.error().Code() << std::endl;
    std::cout << "  Error Message: " << listOutcome.error().Message() << std::endl;
    std::cout << "  Request ID: " << listOutcome.error().RequestId() << std::endl;
    return -1;
  }
}


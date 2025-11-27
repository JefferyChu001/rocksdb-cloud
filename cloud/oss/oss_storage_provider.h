//  Copyright (c) 2024-present, Aliyun OSS Support.  All rights reserved.
//
#pragma once

#include "rocksdb/cloud/cloud_storage_provider_impl.h"

#ifdef USE_ALIYUN_OSS

#include <alibabacloud/oss/OssClient.h>
#include <memory>
#include <string>
#include <vector>

namespace ROCKSDB_NAMESPACE {

// Forward declarations
using AlibabaCloud::OSS::OssClient;
using AlibabaCloud::OSS::OssError;

class CloudFileSystem;

//
// Aliyun OSS Storage Provider Implementation
// This class provides cloud storage operations for Aliyun Object Storage Service (OSS)
//
class OssStorageProviderImpl;  // Forward declaration

class OssStorageReadableFile : public CloudStorageReadableFileImpl {
 public:
  explicit OssStorageReadableFile(Logger* info_log, const std::string& bucket,
                                   const std::string& fname,
                                   uint64_t file_size,
                                   OssStorageProviderImpl* provider)
      : CloudStorageReadableFileImpl(info_log, bucket, fname, file_size),
        provider_(provider) {}

  virtual ~OssStorageReadableFile() {}
  const char* Name() const override { return "oss"; }

 protected:
  // Downloads object from the OSS cloud into a buffer
  IOStatus DoCloudRead(uint64_t offset, size_t n, const IOOptions& options,
                       char* scratch, uint64_t* bytes_read,
                       IODebugContext* dbg) const override;

 private:
  OssStorageProviderImpl* provider_;  // Pointer to provider for OSS client access
};

// Writable file for Aliyun OSS storage
class OssStorageWritableFile : public CloudStorageWritableFileImpl {
 public:
  explicit OssStorageWritableFile(CloudFileSystem* fs,
                                   const std::string& local_fname,
                                   const std::string& bucket,
                                   const std::string& cloud_fname,
                                   const FileOptions& file_opts)
      : CloudStorageWritableFileImpl(fs, local_fname, bucket, cloud_fname,
                                     file_opts) {}

  virtual ~OssStorageWritableFile() {}
  const char* Name() const override { return "oss"; }

  // Uploads the file to Aliyun OSS on close
  IOStatus Close(const IOOptions& opts, IODebugContext* dbg) override;
};

// Aliyun OSS Storage Provider Implementation
class OssStorageProviderImpl : public CloudStorageProviderImpl {
 public:
  static const char* kOss() { return "oss"; }
  
  // Factory method to create OSS storage provider
  static Status CreateOssProvider(
      std::unique_ptr<CloudStorageProvider>* result);

  explicit OssStorageProviderImpl();
  virtual ~OssStorageProviderImpl();

  const char* Name() const override { return kOss(); }
  
  // Implementation of cloud storage operations
  IOStatus CreateBucket(const std::string& bucket_name) override;
  IOStatus ExistsBucket(const std::string& bucket_name) override;
  IOStatus EmptyBucket(const std::string& bucket_name,
                       const std::string& object_path) override;
  IOStatus DeleteCloudObject(const std::string& bucket_name,
                             const std::string& object_path) override;
  IOStatus ListCloudObjects(const std::string& bucket_name,
                            const std::string& object_path,
                            std::vector<std::string>* path_names) override;
  IOStatus ExistsCloudObject(const std::string& bucket_name,
                             const std::string& object_path) override;
  IOStatus GetCloudObjectSize(const std::string& bucket_name,
                              const std::string& object_path,
                              uint64_t* filesize) override;
  IOStatus GetCloudObjectModificationTime(const std::string& bucket_name,
                                          const std::string& object_path,
                                          uint64_t* time) override;
  IOStatus GetCloudObjectMetadata(const std::string& bucket_name,
                                  const std::string& object_path,
                                  CloudObjectInformation* info) override;
  IOStatus CopyCloudObject(const std::string& src_bucket_name,
                           const std::string& src_object_path,
                           const std::string& dest_bucket_name,
                           const std::string& dest_object_path) override;
  IOStatus PutCloudObjectMetadata(
      const std::string& bucket_name, const std::string& object_path,
      const std::unordered_map<std::string, std::string>& metadata) override;
  IOStatus NewCloudWritableFile(
      const std::string& local_path, const std::string& bucket_name,
      const std::string& object_path, const FileOptions& options,
      std::unique_ptr<CloudStorageWritableFile>* result,
      IODebugContext* dbg) override;

  // Allow readable files to access OSS client
  std::shared_ptr<OssClient> GetOssClient() {
    if (!oss_client_) {
      InitializeOssClient();
    }
    return oss_client_;
  }

 protected:
  // Protected methods for cloud storage operations
  IOStatus DoNewCloudReadableFile(
      const std::string& bucket, const std::string& fname, uint64_t fsize,
      const std::string& content_hash, const FileOptions& options,
      std::unique_ptr<CloudStorageReadableFile>* result,
      IODebugContext* dbg) override;

  IOStatus DoGetCloudObject(const std::string& bucket_name,
                            const std::string& object_path,
                            const std::string& local_path,
                            uint64_t* remote_size) override;
  
  IOStatus DoPutCloudObject(const std::string& local_file,
                            const std::string& bucket_name,
                            const std::string& object_path, uint64_t file_size,
                            const PutObjectOptions& options = {}) override;

 private:
  // Helper methods for OSS operations
  std::shared_ptr<OssClient> oss_client_;

  // Initialize OSS client with credentials from CloudFileSystemOptions
  Status InitializeOssClient();

  // Convert Aliyun OSS errors to IOStatus
  IOStatus OssErrorToStatus(
      const std::string& operation,
      const std::string& bucket_name,
      const std::string& object_path,
      const OssError& error);
};

}  // namespace ROCKSDB_NAMESPACE

#endif  // USE_ALIYUN_OSS


//  Copyright (c) 2024-present, Aliyun OSS Support.  All rights reserved.
//
#include "rocksdb/cloud/cloud_file_system.h"
#ifndef ROCKSDB_LITE
#include <memory>

#include "cloud/oss/oss_file_system.h"
#include "cloud/oss/oss_storage_provider.h"
#include "rocksdb/cloud/cloud_storage_provider.h"
#include "rocksdb/cloud/cloud_storage_provider_impl.h"
#include "rocksdb/env.h"
#include "rocksdb/status.h"
#include "rocksdb/utilities/object_registry.h"
#include "rocksdb/utilities/options_type.h"
#include "util/string_util.h"

#ifdef USE_ALIYUN_OSS
#include <alibabacloud/oss/OssClient.h>
#endif

#include "cloud/db_cloud_impl.h"

namespace ROCKSDB_NAMESPACE {

#ifdef USE_ALIYUN_OSS

//
// The Aliyun OSS credentials are specified to the constructor via
// access_key_id and secret_key.
//
OssFileSystem::OssFileSystem(const std::shared_ptr<FileSystem>& underlying_fs,
                             const CloudFileSystemOptions& _cloud_fs_options,
                             const std::shared_ptr<Logger>& info_log)
    : CloudFileSystemImpl(_cloud_fs_options, underlying_fs, info_log) {}

// Set default region if not specified
Status OssFileSystem::PrepareOptions(const ConfigOptions& options) {
  if (cloud_fs_options.src_bucket.GetRegion().empty() ||
      cloud_fs_options.dest_bucket.GetRegion().empty()) {
    std::string region;
    if (!CloudFileSystemOptions::GetNameFromEnvironment(
            "ALIYUN_OSS_REGION", "aliyun_oss_region", &region)) {
      region = default_region;
    }
    if (cloud_fs_options.src_bucket.GetRegion().empty()) {
      cloud_fs_options.src_bucket.SetRegion(region);
    }
    if (cloud_fs_options.dest_bucket.GetRegion().empty()) {
      cloud_fs_options.dest_bucket.SetRegion(region);
    }
  }
  if (cloud_fs_options.storage_provider == nullptr) {
    // If the user has not specified a storage provider, then use the default
    // provider for this CloudType
    Status s = CloudStorageProvider::CreateFromString(
        options, OssStorageProviderImpl::kOss(),
        &cloud_fs_options.storage_provider);
    if (!s.ok()) {
      return s;
    }
  }
  return CloudFileSystemImpl::PrepareOptions(options);
}

// The factory method for creating an Aliyun OSS File System
Status OssFileSystem::NewOssFileSystem(
    const std::shared_ptr<FileSystem>& base_fs,
    const CloudFileSystemOptions& cloud_options,
    const std::shared_ptr<Logger>& info_log, CloudFileSystem** cfs) {
  Status status;
  *cfs = nullptr;
  // If underlying FileSystem is not defined, then use PosixFileSystem
  auto fs = base_fs;
  if (!fs) {
    fs = FileSystem::Default();
  }
  std::unique_ptr<OssFileSystem> ofs(
      new OssFileSystem(fs, cloud_options, info_log));
  auto env =
      CloudFileSystemEnv::NewCompositeEnvFromFs(ofs.get(), Env::Default());
  ConfigOptions config_options;
  config_options.env = env.get();
  status = ofs->PrepareOptions(config_options);
  if (status.ok()) {
    *cfs = ofs.release();
  }
  return status;
}

Status OssFileSystem::NewOssFileSystem(const std::shared_ptr<FileSystem>& fs,
                                       std::unique_ptr<CloudFileSystem>* cfs) {
  cfs->reset(new OssFileSystem(fs, CloudFileSystemOptions()));
  return Status::OK();
}

#endif  // USE_ALIYUN_OSS

int CloudFileSystemImpl::RegisterOssObjects(ObjectLibrary& library,
                                            const std::string& /*arg*/) {
  int count = 0;

#ifdef USE_ALIYUN_OSS
  (void)library;  // Suppress unused parameter warning when USE_ALIYUN_OSS is not defined
  library.AddFactory<FileSystem>(
      OssFileSystem::kOss(),
      [](const std::string& /*uri*/, std::unique_ptr<FileSystem>* guard,
         std::string* errmsg) {
        std::unique_ptr<CloudFileSystem> cguard;
        Status s =
            OssFileSystem::NewOssFileSystem(FileSystem::Default(), &cguard);
        if (s.ok()) {
          guard->reset(cguard.release());
          return guard->get();
        } else {
          *errmsg = s.ToString();
          return static_cast<FileSystem*>(nullptr);
        }
      });
  count++;
  
  library.AddFactory<CloudStorageProvider>(  // OSS
      OssStorageProviderImpl::kOss(),
      [](const std::string& /*uri*/,
         std::unique_ptr<CloudStorageProvider>* guard, std::string* errmsg) {
        Status s = OssStorageProviderImpl::CreateOssProvider(guard);
        if (!s.ok()) {
          *errmsg = s.ToString();
        }
        return guard->get();
      });
  count++;
#endif  // USE_ALIYUN_OSS

  (void)library;  // Suppress unused parameter warning when OSS is not enabled
  return count;
}

}  // namespace ROCKSDB_NAMESPACE
#endif  // ROCKSDB_LITE


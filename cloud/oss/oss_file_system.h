//  Copyright (c) 2024-present, Aliyun OSS Support.  All rights reserved.
//

#pragma once
#include <stdio.h>
#include <time.h>

#include <algorithm>
#include <iostream>

#include "rocksdb/cloud/cloud_file_system_impl.h"

#ifdef USE_ALIYUN_OSS

#include <string.h>

#include <chrono>
#include <list>
#include <unordered_map>

namespace ROCKSDB_NAMESPACE {
//
// The Aliyun OSS environment for rocksdb. This class overrides all the
// file/dir access methods and delegates all other methods to the
// default posix environment.
//
// When a SST file is written and closed, it is uploaded synchronously
// to Aliyun OSS. The local copy of the sst file is either deleted immediately
// or kept depending on a configuration parameter called keep_local_sst_files.
// If the local copy of the sst file is around, then future reads are served
// from the local sst file. If the local copy of the sst file is not found
// locally, then every read request to portions of that file is translated to
// a range-get request from the corresponding Aliyun OSS file-object.
//
// When a WAL file or MANIFEST file is written, every write is synchronously
// written to the Aliyun OSS storage.
//
// If you access multiple rocksdb-cloud instances, create a separate instance
// of OssFileSystem for each of those rocksdb-cloud instances. This is required
// because the cloud-configuration needed to operate on an individual instance
// of rocksdb is associated with a specific instance of OssFileSystem. All
// OssFileSystem internally share PosixFileSystem for sharing common file system
// resources.
//
// NOTE: The Aliyun OSS SDK must be initialized before any OssFileSystem is
// constructed, and remain active as long as any OssFileSystem objects exist.
//
class OssFileSystem : public CloudFileSystemImpl {
 public:
  // A factory method for creating Aliyun OSS file systems
  static Status NewOssFileSystem(const std::shared_ptr<FileSystem>& fs,
                                 const CloudFileSystemOptions& cloud_options,
                                 const std::shared_ptr<Logger>& info_log,
                                 CloudFileSystem** cfs);
  static Status NewOssFileSystem(const std::shared_ptr<FileSystem>& fs,
                                 std::unique_ptr<CloudFileSystem>* cfs);
  virtual ~OssFileSystem() {}

  static const char* kName() { return kOss(); }
  const char* Name() const override { return kOss(); }
  static const char* kOss() { return "oss"; }

  Status PrepareOptions(const ConfigOptions& options) override;
  // Default region for Aliyun OSS
  static constexpr const char* default_region = "oss-cn-hangzhou";

 private:
  //
  // The Aliyun OSS credentials are specified to the constructor via
  // access_key_id and secret_key.
  //
  explicit OssFileSystem(const std::shared_ptr<FileSystem>& underlying_fs,
                         const CloudFileSystemOptions& cloud_options,
                         const std::shared_ptr<Logger>& info_log = nullptr);
};

}  // namespace ROCKSDB_NAMESPACE

#endif  // USE_ALIYUN_OSS


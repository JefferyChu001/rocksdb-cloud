//  Copyright (c) 2024-present, Aliyun OSS Support.  All rights reserved.
//
// This file defines an Aliyun OSS environment for rocksdb.
// A directory maps to an zero-size object in an OSS bucket
// A sst file maps to an object in that OSS bucket.
//
#ifndef ROCKSDB_LITE
#ifdef USE_ALIYUN_OSS

#include "cloud/oss/oss_storage_provider.h"
#include "cloud/filename.h"
#include "file/read_write_util.h"
#include "file/writable_file_writer.h"
#include "port/port.h"
#include "rocksdb/cloud/cloud_file_system.h"
#include "rocksdb/cloud/cloud_storage_provider.h"
#include "rocksdb/convenience.h"
#include "rocksdb/options.h"
#include "util/stderr_logger.h"
#include "util/string_util.h"

#include <cassert>
#include <cinttypes>
#include <fstream>
#include <iostream>
#include <ctime>
#include <iomanip>
#include <sstream>

#include <alibabacloud/oss/OssClient.h>
using namespace AlibabaCloud::OSS;

namespace ROCKSDB_NAMESPACE {

// Helper function to convert ISO 8601 time string to Unix timestamp
static uint64_t ParseIso8601Time(const std::string& time_str) {
  std::tm tm = {};
  std::istringstream ss(time_str);
  ss >> std::get_time(&tm, "%Y-%m-%dT%H:%M:%S");
  if (ss.fail()) {
    return 0;
  }
  return static_cast<uint64_t>(std::mktime(&tm));
}

// Helper function to safely get logger
inline Logger* GetSafeLogger(CloudFileSystem* cfs) {
  return cfs ? cfs->GetLogger() : nullptr;
}

// Helper function to normalize object path for OSS
// OSS object keys should not start with '/'
inline std::string NormalizeObjectPath(const std::string& path) {
  std::string normalized = path;
  while (!normalized.empty() && normalized[0] == '/') {
    normalized = normalized.substr(1);
  }
  return normalized;
}

// Aliyun OSS implementation of readable cloud file
IOStatus OssStorageReadableFile::DoCloudRead(uint64_t offset, size_t n,
                                              const IOOptions& /*options*/,
                                              char* scratch,
                                              uint64_t* bytes_read,
                                              IODebugContext* /*dbg*/) const {
  Log(InfoLogLevel::DEBUG_LEVEL, info_log_,
      "[%s] OssStorageReadableFile reading %s at offset %" PRIu64
      " size %lu",
      Name(), fname_.c_str(), offset, n);

  *bytes_read = 0;

  // Get OSS client from provider
  auto oss_client = provider_->GetOssClient();
  if (!oss_client) {
    Log(InfoLogLevel::ERROR_LEVEL, info_log_,
        "[%s] OssStorageReadableFile OSS client not initialized", Name());
    return IOStatus::IOError("OSS client not initialized");
  }

  // Create range read request
  // Ranges are inclusive, so we can't read 0 bytes; read 1 instead and drop it later
  size_t rangeLen = (n != 0 ? n : 1);
  char buffer[512];
  int ret = snprintf(buffer, sizeof(buffer), "bytes=%" PRIu64 "-%" PRIu64,
                     offset, offset + rangeLen - 1);
  if (ret < 0) {
    Log(InfoLogLevel::ERROR_LEVEL, info_log_,
        "[%s] OssStorageReadableFile snprintf error %s offset %" PRIu64
        " rangelen %lu\n",
        Name(), fname_.c_str(), offset, rangeLen);
    return IOStatus::IOError("OssStorageReadableFile snprintf", fname_.c_str());
  }

  try {
    using namespace AlibabaCloud::OSS;

    // Set up OSS request to read this range
    GetObjectRequest request(bucket_, fname_);
    request.setRange(offset, offset + rangeLen - 1);

    Log(InfoLogLevel::DEBUG_LEVEL, info_log_,
        "[%s] OssStorageReadableFile GetObject bucket=%s, key=%s, range=%s",
        Name(), bucket_.c_str(), fname_.c_str(), buffer);

    auto outcome = oss_client->GetObject(request);

    if (!outcome.isSuccess()) {
      const auto& error = outcome.error();
      std::string errmsg = error.Message();

      // Check if object not found
      if (error.Code() == "NoSuchKey" || error.Code() == "NoSuchBucket") {
        Log(InfoLogLevel::ERROR_LEVEL, info_log_,
            "[%s] OssStorageReadableFile error reading non-existent %s: %s",
            Name(), fname_.c_str(), errmsg.c_str());
        return IOStatus::NotFound(fname_, errmsg.c_str());
      }

      Log(InfoLogLevel::ERROR_LEVEL, info_log_,
          "[%s] OssStorageReadableFile error reading %s offset %" PRIu64 " range %s: %s",
          Name(), fname_.c_str(), offset, buffer, errmsg.c_str());
      return IOStatus::IOError(fname_, errmsg.c_str());
    }

    // Extract data from response
    auto& result = outcome.result();
    auto& stream = result.Content();

    if (n != 0) {
      stream->read(scratch, n);
      *bytes_read = stream->gcount();
      if (*bytes_read > n) {
        *bytes_read = n;
      }
    }

    Log(InfoLogLevel::DEBUG_LEVEL, info_log_,
        "[%s] OssStorageReadableFile file %s filesize %" PRIu64 " read %" PRIu64 " bytes",
        Name(), fname_.c_str(), file_size_, *bytes_read);

    return IOStatus::OK();

  } catch (const std::exception& e) {
    Log(InfoLogLevel::ERROR_LEVEL, info_log_,
        "[%s] OssStorageReadableFile exception reading %s: %s",
        Name(), fname_.c_str(), e.what());
    return IOStatus::IOError(std::string("DoCloudRead exception: ") + e.what());
  }
}

// Aliyun OSS implementation of writable cloud file
IOStatus OssStorageWritableFile::Close(const IOOptions& opts,
                                        IODebugContext* dbg) {
  Log(InfoLogLevel::DEBUG_LEVEL, GetSafeLogger(cfs_),
      "[%s] OssStorageWritableFile closing file %s", Name(), fname_.c_str());

  if (!local_file_) {
    return IOStatus::OK();
  }

  // For SST files: close local file, then upload to OSS manually
  // We need to close first to ensure all data is flushed to disk
  IOStatus st = local_file_->Close(opts, dbg);
  if (!st.ok()) {
    Log(InfoLogLevel::ERROR_LEVEL, GetSafeLogger(cfs_),
        "[%s] OssStorageWritableFile local close failed for %s: %s", Name(),
        fname_.c_str(), st.ToString().c_str());
    return st;
  }
  local_file_.reset();

  fprintf(stderr, "[DEBUG OssStorageWritableFile::Close] File closed, now uploading to OSS. is_manifest_=%d\n", is_manifest_);

  // For SST files, upload to OSS now
  if (!is_manifest_) {
    st = cfs_->CopyLocalFileToDest(fname_, cloud_fname_);
    if (!st.ok()) {
      Log(InfoLogLevel::ERROR_LEVEL, GetSafeLogger(cfs_),
          "[%s] OssStorageWritableFile failed to upload %s to OSS: %s", Name(),
          fname_.c_str(), st.ToString().c_str());
      return st;
    }

    Log(InfoLogLevel::INFO_LEVEL, GetSafeLogger(cfs_),
        "[%s] OssStorageWritableFile uploaded SST file %s to OSS successfully", Name(),
        fname_.c_str());

    // Delete local file if configured
    if (!cfs_->GetCloudFileSystemOptions().keep_local_sst_files) {
      st = cfs_->GetBaseFileSystem()->DeleteFile(fname_, opts, dbg);
      if (!st.ok()) {
        Log(InfoLogLevel::ERROR_LEVEL, GetSafeLogger(cfs_),
            "[%s] OssStorageWritableFile failed to delete local file %s: %s", Name(),
            fname_.c_str(), st.ToString().c_str());
        return st;
      }
    }
  }

  return IOStatus::OK();
}

// Factory method to create OSS storage provider
Status OssStorageProviderImpl::CreateOssProvider(
    std::unique_ptr<CloudStorageProvider>* result) {
  result->reset(new OssStorageProviderImpl());
  return Status::OK();
}

// Constructor
OssStorageProviderImpl::OssStorageProviderImpl() : CloudStorageProviderImpl() {
  Log(InfoLogLevel::INFO_LEVEL, nullptr,
      "[%s] OssStorageProviderImpl constructor called", Name());
}

// Destructor
OssStorageProviderImpl::~OssStorageProviderImpl() {
  Log(InfoLogLevel::INFO_LEVEL, cfs_ ? GetSafeLogger(cfs_) : nullptr,
      "[%s] OssStorageProviderImpl destructor called", Name());
}

// Initialize OSS client with credentials
Status OssStorageProviderImpl::InitializeOssClient() {
  if (oss_client_) {
    // Already initialized
    return Status::OK();
  }

  Log(InfoLogLevel::INFO_LEVEL, GetSafeLogger(cfs_),
      "[%s] Initializing OSS client", Name());

  // Get credentials from environment variables
  const char* ak_env = getenv("ALIYUN_OSS_ACCESS_KEY_ID");
  const char* sk_env = getenv("ALIYUN_OSS_SECRET_ACCESS_KEY");
  const char* endpoint_env = getenv("ALIYUN_OSS_ENDPOINT");

  if (!ak_env || !sk_env || !endpoint_env) {
    return Status::InvalidArgument(
        "Aliyun OSS credentials not found. Please set "
        "ALIYUN_OSS_ACCESS_KEY_ID, ALIYUN_OSS_SECRET_ACCESS_KEY, and "
        "ALIYUN_OSS_ENDPOINT environment variables");
  }

  std::string access_key_id = ak_env;
  std::string secret_access_key = sk_env;
  std::string endpoint = endpoint_env;

  Log(InfoLogLevel::INFO_LEVEL, GetSafeLogger(cfs_),
      "[%s] Creating OSS client with endpoint: %s", Name(), endpoint.c_str());

  try {
    // Initialize OSS SDK
    InitializeSdk();

    // Create OSS client with credentials
    ClientConfiguration conf;
    oss_client_ = std::make_shared<OssClient>(
        endpoint, access_key_id, secret_access_key, conf);

    Log(InfoLogLevel::INFO_LEVEL, GetSafeLogger(cfs_),
        "[%s] OSS client created successfully", Name());

    return Status::OK();
  } catch (const std::exception& e) {
    Log(InfoLogLevel::ERROR_LEVEL, GetSafeLogger(cfs_),
        "[%s] Failed to create OSS client: %s", Name(), e.what());
    return Status::IOError(std::string("Failed to create OSS client: ") + e.what());
  }
}

// Convert OSS errors to IOStatus
IOStatus OssStorageProviderImpl::OssErrorToStatus(
    const std::string& operation, const std::string& bucket_name,
    const std::string& object_path, const OssError& error) {
  Log(InfoLogLevel::ERROR_LEVEL, GetSafeLogger(cfs_),
      "[%s] OSS error in operation '%s' bucket '%s' object '%s': code=%s "
      "message=%s",
      Name(), operation.c_str(), bucket_name.c_str(), object_path.c_str(),
      error.Code().c_str(), error.Message().c_str());

  std::string error_msg = "OSS error: " + operation + " - " + error.Code() +
                          ": " + error.Message();

  // Map OSS error codes to RocksDB IOStatus
  if (error.Code() == "NoSuchBucket") {
    return IOStatus::NotFound(error_msg);
  } else if (error.Code() == "NoSuchKey") {
    return IOStatus::NotFound(error_msg);
  } else if (error.Code() == "InvalidAccessKeyId") {
    return IOStatus::InvalidArgument(error_msg);
  } else if (error.Code() == "SignatureDoesNotMatch") {
    return IOStatus::InvalidArgument(error_msg);
  } else if (error.Code() == "RequestTimeTooSkewed") {
    return IOStatus::IOError(error_msg);
  } else {
    return IOStatus::IOError(error_msg);
  }
}

// Create bucket
IOStatus OssStorageProviderImpl::CreateBucket(
    const std::string& bucket_name) {
  if (!oss_client_) {
    auto status = InitializeOssClient();
    if (!status.ok()) {
      return IOStatus::IOError(status.ToString());
    }
  }

  Log(InfoLogLevel::INFO_LEVEL, GetSafeLogger(cfs_),
      "[%s] Creating bucket: %s", Name(), bucket_name.c_str());

  try {
    CreateBucketRequest request(bucket_name);
    auto outcome = oss_client_->CreateBucket(request);

    if (!outcome.isSuccess()) {
      const auto& error = outcome.error();
      // If bucket already exists, treat it as success
      if (error.Code() == "BucketAlreadyExists" ||
          error.Code() == "BucketAlreadyOwnedByYou") {
        Log(InfoLogLevel::INFO_LEVEL, GetSafeLogger(cfs_),
            "[%s] Bucket already exists: %s", Name(), bucket_name.c_str());
        return IOStatus::OK();
      }
      return OssErrorToStatus("CreateBucket", bucket_name, "",
                              outcome.error());
    }

    Log(InfoLogLevel::INFO_LEVEL, GetSafeLogger(cfs_),
        "[%s] Bucket created successfully: %s", Name(), bucket_name.c_str());
    return IOStatus::OK();
  } catch (const std::exception& e) {
    Log(InfoLogLevel::ERROR_LEVEL, GetSafeLogger(cfs_),
        "[%s] Exception in CreateBucket: %s", Name(), e.what());
    return IOStatus::IOError(std::string("CreateBucket exception: ") +
                             e.what());
  }
}

// Check if bucket exists
IOStatus OssStorageProviderImpl::ExistsBucket(
    const std::string& bucket_name) {
  if (!oss_client_) {
    auto status = InitializeOssClient();
    if (!status.ok()) {
      return IOStatus::IOError(status.ToString());
    }
  }

  Log(InfoLogLevel::INFO_LEVEL, GetSafeLogger(cfs_),
      "[%s] Checking if bucket exists: %s", Name(), bucket_name.c_str());

  try {
    // Try to list objects with max 1 result - this is a lightweight operation
    // that works even without GetBucketInfo/GetBucketAcl permissions
    ListObjectsRequest request(bucket_name);
    request.setMaxKeys(1);

    Log(InfoLogLevel::INFO_LEVEL, GetSafeLogger(cfs_),
        "[%s] Calling ListObjects for bucket: %s", Name(), bucket_name.c_str());

    auto outcome = oss_client_->ListObjects(request);

    if (outcome.isSuccess()) {
      Log(InfoLogLevel::INFO_LEVEL, GetSafeLogger(cfs_),
          "[%s] Bucket exists and is accessible: %s", Name(), bucket_name.c_str());
      return IOStatus::OK();
    } else {
      const auto& error = outcome.error();
      Log(InfoLogLevel::WARN_LEVEL, GetSafeLogger(cfs_),
          "[%s] ListObjects failed for bucket %s: code=%s, message=%s",
          Name(), bucket_name.c_str(), error.Code().c_str(), error.Message().c_str());

      // NoSuchBucket means bucket doesn't exist
      if (error.Code() == "NoSuchBucket") {
        Log(InfoLogLevel::DEBUG_LEVEL, GetSafeLogger(cfs_),
            "[%s] Bucket does not exist: %s", Name(), bucket_name.c_str());
        return IOStatus::NotFound("Bucket does not exist: " + bucket_name);
      }
      // Other errors (like AccessDenied) - treat as bucket exists but we can't access it
      // This is important for cases where we don't have certain permissions
      // but can still use the bucket for Put/Get operations
      Log(InfoLogLevel::WARN_LEVEL, GetSafeLogger(cfs_),
          "[%s] Cannot verify bucket %s (error: %s), assuming it exists",
          Name(), bucket_name.c_str(), error.Code().c_str());
      return IOStatus::OK();
    }
  } catch (const std::exception& e) {
    Log(InfoLogLevel::ERROR_LEVEL, GetSafeLogger(cfs_),
        "[%s] Exception in ExistsBucket: %s", Name(), e.what());
    return IOStatus::IOError(std::string("ExistsBucket exception: ") +
                             e.what());
  }
}

// Empty bucket
IOStatus OssStorageProviderImpl::EmptyBucket(const std::string& bucket_name,
                                             const std::string& object_path) {
  if (!oss_client_) {
    auto status = InitializeOssClient();
    if (!status.ok()) {
      return IOStatus::IOError(status.ToString());
    }
  }

  Log(InfoLogLevel::INFO_LEVEL, GetSafeLogger(cfs_),
      "[%s] Emptying bucket: %s with prefix: %s", Name(), bucket_name.c_str(),
      object_path.c_str());

  try {
    std::vector<std::string> objects_to_delete;
    auto st = ListCloudObjects(bucket_name, object_path, &objects_to_delete);
    if (!st.ok()) {
      return st;
    }

    for (const auto& object : objects_to_delete) {
      st = DeleteCloudObject(bucket_name, object);
      if (!st.ok()) {
        Log(InfoLogLevel::WARN_LEVEL, GetSafeLogger(cfs_),
            "[%s] Failed to delete object %s from bucket %s", Name(),
            object.c_str(), bucket_name.c_str());
        return st;
      }
    }

    Log(InfoLogLevel::INFO_LEVEL, GetSafeLogger(cfs_),
        "[%s] Bucket emptied successfully: %s", Name(), bucket_name.c_str());
    return IOStatus::OK();
  } catch (const std::exception& e) {
    Log(InfoLogLevel::ERROR_LEVEL, GetSafeLogger(cfs_),
        "[%s] Exception in EmptyBucket: %s", Name(), e.what());
    return IOStatus::IOError(std::string("EmptyBucket exception: ") +
                             e.what());
  }
}

// Delete object
IOStatus OssStorageProviderImpl::DeleteCloudObject(
    const std::string& bucket_name, const std::string& object_path) {
  if (!oss_client_) {
    auto status = InitializeOssClient();
    if (!status.ok()) {
      return IOStatus::IOError(status.ToString());
    }
  }

  Log(InfoLogLevel::DEBUG_LEVEL, GetSafeLogger(cfs_),
      "[%s] Deleting object: %s from bucket: %s", Name(), object_path.c_str(),
      bucket_name.c_str());

  try {
    DeleteObjectRequest request(bucket_name, object_path);
    auto outcome = oss_client_->DeleteObject(request);

    if (!outcome.isSuccess()) {
      // NoSuchKey is not an error for delete operations
      if (outcome.error().Code() == "NoSuchKey") {
        Log(InfoLogLevel::DEBUG_LEVEL, GetSafeLogger(cfs_),
            "[%s] Object not found (already deleted): %s", Name(),
            object_path.c_str());
        return IOStatus::OK();
      }
      return OssErrorToStatus("DeleteCloudObject", bucket_name,
                                    object_path, outcome.error());
    }

    Log(InfoLogLevel::DEBUG_LEVEL, GetSafeLogger(cfs_),
        "[%s] Object deleted successfully: %s", Name(), object_path.c_str());
    return IOStatus::OK();
  } catch (const std::exception& e) {
    Log(InfoLogLevel::ERROR_LEVEL, GetSafeLogger(cfs_),
        "[%s] Exception in DeleteCloudObject: %s", Name(), e.what());
    return IOStatus::IOError(std::string("DeleteCloudObject exception: ") +
                             e.what());
  }
}

// List objects
IOStatus OssStorageProviderImpl::ListCloudObjects(
    const std::string& bucket_name, const std::string& object_path,
    std::vector<std::string>* path_names) {
  if (!oss_client_) {
    auto status = InitializeOssClient();
    if (!status.ok()) {
      return IOStatus::IOError(status.ToString());
    }
  }

  Log(InfoLogLevel::DEBUG_LEVEL, GetSafeLogger(cfs_),
      "[%s] Listing objects in bucket: %s with prefix: %s", Name(),
      bucket_name.c_str(), object_path.c_str());

  path_names->clear();

  try {
    ListObjectsRequest request(bucket_name);
    if (!object_path.empty()) {
      request.setPrefix(object_path);
    }

    auto outcome = oss_client_->ListObjects(request);

    if (!outcome.isSuccess()) {
      return OssErrorToStatus("ListCloudObjects", bucket_name,
                                    object_path, outcome.error());
    }

    const auto& objects = outcome.result().ObjectSummarys();
    for (const auto& obj : objects) {
      path_names->push_back(obj.Key());
    }

    Log(InfoLogLevel::DEBUG_LEVEL, GetSafeLogger(cfs_),
        "[%s] Listed %lu objects in bucket: %s", Name(), path_names->size(),
        bucket_name.c_str());
    return IOStatus::OK();
  } catch (const std::exception& e) {
    Log(InfoLogLevel::ERROR_LEVEL, GetSafeLogger(cfs_),
        "[%s] Exception in ListCloudObjects: %s", Name(), e.what());
    return IOStatus::IOError(std::string("ListCloudObjects exception: ") +
                             e.what());
  }
}

// Check if object exists
IOStatus OssStorageProviderImpl::ExistsCloudObject(
    const std::string& bucket_name, const std::string& object_path) {
  if (!oss_client_) {
    auto status = InitializeOssClient();
    if (!status.ok()) {
      return IOStatus::IOError(status.ToString());
    }
  }

  Log(InfoLogLevel::DEBUG_LEVEL, GetSafeLogger(cfs_),
      "[%s] Checking if object exists: %s in bucket: %s", Name(),
      object_path.c_str(), bucket_name.c_str());

  try {
    bool exists = oss_client_->DoesObjectExist(bucket_name, object_path);

    if (exists) {
      Log(InfoLogLevel::DEBUG_LEVEL, GetSafeLogger(cfs_),
          "[%s] Object exists: %s", Name(), object_path.c_str());
      return IOStatus::OK();
    } else {
      return IOStatus::NotFound("Object does not exist: " + object_path);
    }
  } catch (const std::exception& e) {
    Log(InfoLogLevel::ERROR_LEVEL, GetSafeLogger(cfs_),
        "[%s] Exception in ExistsCloudObject: %s", Name(), e.what());
    return IOStatus::IOError(std::string("ExistsCloudObject exception: ") +
                             e.what());
  }
}

// Get object size
IOStatus OssStorageProviderImpl::GetCloudObjectSize(
    const std::string& bucket_name, const std::string& object_path,
    uint64_t* filesize) {
  if (!oss_client_) {
    auto status = InitializeOssClient();
    if (!status.ok()) {
      return IOStatus::IOError(status.ToString());
    }
  }

  Log(InfoLogLevel::DEBUG_LEVEL, GetSafeLogger(cfs_),
      "[%s] Getting object size: %s from bucket: %s", Name(),
      object_path.c_str(), bucket_name.c_str());

  try {
    auto outcome = oss_client_->HeadObject(bucket_name, object_path);

    if (!outcome.isSuccess()) {
      return OssErrorToStatus("GetCloudObjectSize", bucket_name,
                                    object_path, outcome.error());
    }

    *filesize = outcome.result().ContentLength();

    Log(InfoLogLevel::DEBUG_LEVEL, GetSafeLogger(cfs_),
        "[%s] Object size: %" PRIu64, Name(), *filesize);
    return IOStatus::OK();
  } catch (const std::exception& e) {
    Log(InfoLogLevel::ERROR_LEVEL, GetSafeLogger(cfs_),
        "[%s] Exception in GetCloudObjectSize: %s", Name(), e.what());
    return IOStatus::IOError(std::string("GetCloudObjectSize exception: ") +
                             e.what());
  }
}

// Get object modification time
IOStatus OssStorageProviderImpl::GetCloudObjectModificationTime(
    const std::string& bucket_name, const std::string& object_path,
    uint64_t* time) {
  if (!oss_client_) {
    auto status = InitializeOssClient();
    if (!status.ok()) {
      return IOStatus::IOError(status.ToString());
    }
  }

  Log(InfoLogLevel::DEBUG_LEVEL, GetSafeLogger(cfs_),
      "[%s] Getting object modification time: %s from bucket: %s", Name(),
      object_path.c_str(), bucket_name.c_str());

  try {
    auto outcome = oss_client_->HeadObject(bucket_name, object_path);

    if (!outcome.isSuccess()) {
      return OssErrorToStatus("GetCloudObjectModificationTime",
                                    bucket_name, object_path,
                                    outcome.error());
    }

    *time = ParseIso8601Time(outcome.result().LastModified());

    Log(InfoLogLevel::DEBUG_LEVEL, GetSafeLogger(cfs_),
        "[%s] Object modification time: %" PRIu64, Name(), *time);
    return IOStatus::OK();
  } catch (const std::exception& e) {
    Log(InfoLogLevel::ERROR_LEVEL, GetSafeLogger(cfs_),
        "[%s] Exception in GetCloudObjectModificationTime: %s", Name(),
        e.what());
    return IOStatus::IOError(
        std::string("GetCloudObjectModificationTime exception: ") + e.what());
  }
}

// Get object metadata
IOStatus OssStorageProviderImpl::GetCloudObjectMetadata(
    const std::string& bucket_name, const std::string& object_path,
    CloudObjectInformation* info) {
  if (!oss_client_) {
    auto status = InitializeOssClient();
    if (!status.ok()) {
      return IOStatus::IOError(status.ToString());
    }
  }

  std::string normalized_path = NormalizeObjectPath(object_path);

  Log(InfoLogLevel::DEBUG_LEVEL, GetSafeLogger(cfs_),
      "[%s] Getting object metadata: %s from bucket: %s", Name(),
      normalized_path.c_str(), bucket_name.c_str());

  try {
    auto outcome = oss_client_->HeadObject(bucket_name, normalized_path);

    if (!outcome.isSuccess()) {
      return OssErrorToStatus("GetCloudObjectMetadata", bucket_name,
                                    normalized_path, outcome.error());
    }

    const auto& obj_meta = outcome.result();
    info->size = obj_meta.ContentLength();
    info->modification_time = ParseIso8601Time(obj_meta.LastModified());
    info->content_hash = obj_meta.ETag();

    // Copy metadata from OSS response
    const auto& user_meta = obj_meta.UserMetaData();
    for (const auto& meta : user_meta) {
      info->metadata[meta.first] = meta.second;
    }

    Log(InfoLogLevel::DEBUG_LEVEL, GetSafeLogger(cfs_),
        "[%s] Object metadata size: %" PRIu64 ", time: %" PRIu64, Name(),
        info->size, info->modification_time);
    return IOStatus::OK();
  } catch (const std::exception& e) {
    Log(InfoLogLevel::ERROR_LEVEL, GetSafeLogger(cfs_),
        "[%s] Exception in GetCloudObjectMetadata: %s", Name(), e.what());
    return IOStatus::IOError(std::string("GetCloudObjectMetadata exception: ") +
                             e.what());
  }
}

// Copy object
IOStatus OssStorageProviderImpl::CopyCloudObject(
    const std::string& src_bucket_name, const std::string& src_object_path,
    const std::string& dest_bucket_name,
    const std::string& dest_object_path) {
  if (!oss_client_) {
    auto status = InitializeOssClient();
    if (!status.ok()) {
      return IOStatus::IOError(status.ToString());
    }
  }

  Log(InfoLogLevel::INFO_LEVEL, GetSafeLogger(cfs_),
      "[%s] Copying object from %s/%s to %s/%s", Name(),
      src_bucket_name.c_str(), src_object_path.c_str(), dest_bucket_name.c_str(),
      dest_object_path.c_str());

  try {
    CopyObjectRequest request(dest_bucket_name,
                                                   dest_object_path);
    request.setCopySource(src_bucket_name, src_object_path);
    auto outcome = oss_client_->CopyObject(request);

    if (!outcome.isSuccess()) {
      return OssErrorToStatus("CopyCloudObject", src_bucket_name,
                                    src_object_path, outcome.error());
    }

    Log(InfoLogLevel::INFO_LEVEL, GetSafeLogger(cfs_),
        "[%s] Object copied successfully", Name());
    return IOStatus::OK();
  } catch (const std::exception& e) {
    Log(InfoLogLevel::ERROR_LEVEL, GetSafeLogger(cfs_),
        "[%s] Exception in CopyCloudObject: %s", Name(), e.what());
    return IOStatus::IOError(std::string("CopyCloudObject exception: ") +
                             e.what());
  }
}

// Put object metadata
IOStatus OssStorageProviderImpl::PutCloudObjectMetadata(
    const std::string& bucket_name, const std::string& object_path,
    const std::unordered_map<std::string, std::string>& metadata) {
  if (!oss_client_) {
    auto status = InitializeOssClient();
    if (!status.ok()) {
      return IOStatus::IOError(status.ToString());
    }
  }

  // OSS object keys should not start with '/', remove it if present
  std::string normalized_path = NormalizeObjectPath(object_path);

  Log(InfoLogLevel::DEBUG_LEVEL, GetSafeLogger(cfs_),
      "[%s] Putting object metadata for: %s in bucket: %s", Name(),
      normalized_path.c_str(), bucket_name.c_str());
  fprintf(stderr, "[DEBUG PutCloudObjectMetadata] bucket_name='%s', object_path='%s', normalized='%s'\n",
          bucket_name.c_str(), object_path.c_str(), normalized_path.c_str());

  try {
    ObjectMetaData meta;
    for (const auto& item : metadata) {
      fprintf(stderr, "[DEBUG PutCloudObjectMetadata] Adding metadata: %s=%s\n",
              item.first.c_str(), item.second.c_str());
      meta.addUserHeader(item.first, item.second);
    }

    // Check if object exists
    bool exists = oss_client_->DoesObjectExist(bucket_name, normalized_path);
    fprintf(stderr, "[DEBUG PutCloudObjectMetadata] Object exists: %d\n", exists);

    if (exists) {
      // Object exists, use CopyObject to update metadata
      CopyObjectRequest request(bucket_name, normalized_path, meta);
      request.setCopySource(bucket_name, normalized_path);
      request.setMetadataDirective(CopyActionList::Replace);
      fprintf(stderr, "[DEBUG PutCloudObjectMetadata] About to call CopyObject with bucket='%s', object='%s'\n",
              bucket_name.c_str(), normalized_path.c_str());
      auto outcome = oss_client_->CopyObject(request);
      fprintf(stderr, "[DEBUG PutCloudObjectMetadata] CopyObject returned, isSuccess=%d\n", outcome.isSuccess());

      if (!outcome.isSuccess()) {
        fprintf(stderr, "[DEBUG PutCloudObjectMetadata] Error code: %s, message: %s\n",
                outcome.error().Code().c_str(), outcome.error().Message().c_str());
        return OssErrorToStatus("PutCloudObjectMetadata", bucket_name,
                                      normalized_path, outcome.error());
      }
    } else {
      // Object doesn't exist, create an empty object with metadata
      fprintf(stderr, "[DEBUG PutCloudObjectMetadata] Creating new empty object with metadata\n");
      fprintf(stderr, "[DEBUG PutCloudObjectMetadata] Full normalized_path='%s' (length=%zu)\n",
              normalized_path.c_str(), normalized_path.length());
      fprintf(stderr, "[DEBUG PutCloudObjectMetadata] Full bucket_name='%s' (length=%zu)\n",
              bucket_name.c_str(), bucket_name.length());

      // Create a temporary empty file
      std::string temp_file = "/tmp/rocksdb_empty_metadata.tmp";
      {
        std::ofstream ofs(temp_file, std::ios::binary);
        // Write empty content
      }

      fprintf(stderr, "[DEBUG PutCloudObjectMetadata] Creating PutObjectRequest...\n");
      PutObjectRequest request(bucket_name, normalized_path,
                               std::make_shared<std::fstream>(temp_file, std::ios::in | std::ios::binary),
                               meta);

      fprintf(stderr, "[DEBUG PutCloudObjectMetadata] Request created, calling PutObject...\n");
      fprintf(stderr, "[DEBUG PutCloudObjectMetadata] Request.Bucket()='%s'\n", request.Bucket().c_str());
      fprintf(stderr, "[DEBUG PutCloudObjectMetadata] Request.Key()='%s'\n", request.Key().c_str());

      auto outcome = oss_client_->PutObject(request);
      fprintf(stderr, "[DEBUG PutCloudObjectMetadata] PutObject returned, isSuccess=%d\n", outcome.isSuccess());

      // Clean up temp file
      std::remove(temp_file.c_str());

      if (!outcome.isSuccess()) {
        fprintf(stderr, "[DEBUG PutCloudObjectMetadata] Error code: %s, message: %s\n",
                outcome.error().Code().c_str(), outcome.error().Message().c_str());
        fprintf(stderr, "[DEBUG PutCloudObjectMetadata] Error RequestId: %s\n",
                outcome.error().RequestId().c_str());
        return OssErrorToStatus("PutCloudObjectMetadata", bucket_name,
                                      normalized_path, outcome.error());
      }
    }

    Log(InfoLogLevel::DEBUG_LEVEL, GetSafeLogger(cfs_),
        "[%s] Object metadata updated successfully", Name());
    return IOStatus::OK();
  } catch (const std::exception& e) {
    Log(InfoLogLevel::ERROR_LEVEL, GetSafeLogger(cfs_),
        "[%s] Exception in PutCloudObjectMetadata: %s", Name(), e.what());
    return IOStatus::IOError(
        std::string("PutCloudObjectMetadata exception: ") + e.what());
  }
}

// Create new readable file
IOStatus OssStorageProviderImpl::DoNewCloudReadableFile(
    const std::string& bucket, const std::string& fname, uint64_t fsize,
    const std::string& /*content_hash*/, const FileOptions& /*options*/,
    std::unique_ptr<CloudStorageReadableFile>* result, IODebugContext* /*dbg*/) {
  Log(InfoLogLevel::DEBUG_LEVEL, GetSafeLogger(cfs_),
      "[%s] Creating readable file: %s from bucket: %s, size: %" PRIu64, Name(),
      fname.c_str(), bucket.c_str(), fsize);

  result->reset(new OssStorageReadableFile(GetSafeLogger(cfs_), bucket, fname,
                                            fsize, this));  // Pass 'this' pointer
  return IOStatus::OK();
}

// Download object
IOStatus OssStorageProviderImpl::DoGetCloudObject(
    const std::string& bucket_name, const std::string& object_path,
    const std::string& local_path, uint64_t* remote_size) {
  if (!oss_client_) {
    auto status = InitializeOssClient();
    if (!status.ok()) {
      return IOStatus::IOError(status.ToString());
    }
  }

  Log(InfoLogLevel::INFO_LEVEL, GetSafeLogger(cfs_),
      "[%s] Downloading object: %s from bucket: %s to local: %s", Name(),
      object_path.c_str(), bucket_name.c_str(), local_path.c_str());

  try {
    // Get object size first
    auto size_outcome = oss_client_->HeadObject(bucket_name, object_path);
    if (!size_outcome.isSuccess()) {
      return OssErrorToStatus("DoGetCloudObject", bucket_name,
                              object_path, size_outcome.error());
    }
    *remote_size = size_outcome.result().ContentLength();

    // Download the object
    GetObjectRequest request(bucket_name, object_path);
    request.setResponseStreamFactory([&local_path]() {
      return std::make_shared<std::fstream>(
          local_path, std::ios::out | std::ios::binary);
    });

    auto outcome = oss_client_->GetObject(request);
    if (!outcome.isSuccess()) {
      return OssErrorToStatus("DoGetCloudObject", bucket_name,
                              object_path, outcome.error());
    }

    Log(InfoLogLevel::INFO_LEVEL, GetSafeLogger(cfs_),
        "[%s] Object downloaded successfully: %s, size: %" PRIu64, Name(),
        object_path.c_str(), *remote_size);
    return IOStatus::OK();
  } catch (const std::exception& e) {
    Log(InfoLogLevel::ERROR_LEVEL, GetSafeLogger(cfs_),
        "[%s] Exception in DoGetCloudObject: %s", Name(), e.what());
    return IOStatus::IOError(std::string("DoGetCloudObject exception: ") +
                             e.what());
  }
}

// Upload object
IOStatus OssStorageProviderImpl::DoPutCloudObject(
    const std::string& local_file, const std::string& bucket_name,
    const std::string& object_path, uint64_t file_size,
    const PutObjectOptions& /*options*/) {
  if (!oss_client_) {
    auto status = InitializeOssClient();
    if (!status.ok()) {
      return IOStatus::IOError(status.ToString());
    }
  }

  Log(InfoLogLevel::INFO_LEVEL, GetSafeLogger(cfs_),
      "[%s] Uploading object: %s to bucket: %s, file size: %" PRIu64, Name(),
      object_path.c_str(), bucket_name.c_str(), file_size);
  fprintf(stderr, "[DEBUG DoPutCloudObject] bucket_name='%s', object_path='%s', local_file='%s'\n",
          bucket_name.c_str(), object_path.c_str(), local_file.c_str());

  try {
    PutObjectRequest request(
        bucket_name, object_path,
        std::make_shared<std::fstream>(local_file, std::ios::in |
                                                     std::ios::binary));

    fprintf(stderr, "[DEBUG DoPutCloudObject] About to call PutObject with bucket='%s', object='%s'\n",
            bucket_name.c_str(), object_path.c_str());
    auto outcome = oss_client_->PutObject(request);
    fprintf(stderr, "[DEBUG DoPutCloudObject] PutObject returned, isSuccess=%d\n", outcome.isSuccess());
    if (!outcome.isSuccess()) {
      fprintf(stderr, "[DEBUG DoPutCloudObject] Error code: %s, message: %s\n",
              outcome.error().Code().c_str(), outcome.error().Message().c_str());
      return OssErrorToStatus("DoPutCloudObject", bucket_name,
                              object_path, outcome.error());
    }

    Log(InfoLogLevel::INFO_LEVEL, GetSafeLogger(cfs_),
        "[%s] Object uploaded successfully: %s", Name(), object_path.c_str());
    return IOStatus::OK();
  } catch (const std::exception& e) {
    Log(InfoLogLevel::ERROR_LEVEL, GetSafeLogger(cfs_),
        "[%s] Exception in DoPutCloudObject: %s", Name(), e.what());
    return IOStatus::IOError(std::string("DoPutCloudObject exception: ") +
                             e.what());
  }
}

// Create new writable file
IOStatus OssStorageProviderImpl::NewCloudWritableFile(
    const std::string& local_path, const std::string& bucket_name,
    const std::string& object_path, const FileOptions& options,
    std::unique_ptr<CloudStorageWritableFile>* result, IODebugContext* /*dbg*/) {
  Log(InfoLogLevel::DEBUG_LEVEL, GetSafeLogger(cfs_),
      "[%s] Creating writable file: %s in bucket: %s", Name(),
      object_path.c_str(), bucket_name.c_str());

  result->reset(new OssStorageWritableFile(cfs_, local_path, bucket_name,
                                            object_path, options));
  return IOStatus::OK();
}

}  // namespace ROCKSDB_NAMESPACE

#endif  // USE_ALIYUN_OSS
#endif  // ROCKSDB_LITE


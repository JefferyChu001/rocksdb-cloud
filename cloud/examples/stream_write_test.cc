//
// Simulate continuous data stream writing to RocksDB Cloud (OSS)
// 模拟持续的数据流写入到RocksDB Cloud
//
#include <chrono>
#include <iostream>
#include <memory>
#include <random>
#include <sstream>
#include <string>
#include <thread>
#include <iomanip>

#include "rocksdb/cloud/db_cloud.h"
#include "rocksdb/options.h"

using namespace ROCKSDB_NAMESPACE;

// Configuration
std::string kOssBucket = "dw-otel-automq-kafka-t1";
std::string kOssRegion = "oss-cn-shanghai";
std::string kOssObjectPrefix = "stream_test";
std::string kOssEndpoint = "https://oss-cn-shanghai-internal.aliyuncs.com";
std::string kDBPath = "/tmp/rocksdb_cloud_stream_test";

// Base64 encoded credentials
std::string kOssAkEncoded = "";
std::string kOssSkEncoded = "";

// Base64 decode function
std::string base64_decode(const std::string& encoded) {
  static const std::string base64_chars =
      "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  std::string decoded;
  std::vector<int> T(256, -1);
  for (int i = 0; i < 64; i++) T[base64_chars[i]] = i;

  int val = 0, valb = -8;
  for (unsigned char c : encoded) {
    if (T[c] == -1) break;
    val = (val << 6) + T[c];
    valb += 6;
    if (valb >= 0) {
      decoded.push_back(char((val >> valb) & 0xFF));
      valb -= 8;
    }
  }
  return decoded;
}

// Generate simulated telemetry data (like Kafka messages)
std::string generate_telemetry_data(int id) {
  std::stringstream ss;
  ss << "{"
     << "\"id\":" << id << ","
     << "\"timestamp\":" << std::chrono::system_clock::now().time_since_epoch().count() << ","
     << "\"service\":\"test-service\","
     << "\"metric\":\"cpu.usage\","
     << "\"value\":" << (rand() % 100) << ","
     << "\"tags\":{\"host\":\"server-" << (id % 10) << "\",\"env\":\"prod\"}"
     << "}";
  return ss.str();
}

int main(int argc, char* argv[]) {
  // Parse command line arguments
  int num_records = 100000;  // Default: 100k records
  int batch_size = 1000;     // Batch write every 1000 records
  
  if (argc > 1) {
    num_records = std::atoi(argv[1]);
  }
  if (argc > 2) {
    batch_size = std::atoi(argv[2]);
  }

  std::cout << "=== Stream Write Test to RocksDB Cloud (OSS) ===" << std::endl;
  std::cout << "Total records: " << num_records << std::endl;
  std::cout << "Batch size: " << batch_size << std::endl;
  std::cout << "Bucket: " << kOssBucket << std::endl;
  std::cout << "Region: " << kOssRegion << std::endl;
  std::cout << "Object Prefix: " << kOssObjectPrefix << std::endl;
  std::cout << "Local DB Path: " << kDBPath << std::endl << std::endl;

  // Decode credentials
  std::string oss_ak = base64_decode(kOssAkEncoded);
  std::string oss_sk = base64_decode(kOssSkEncoded);

  std::cout << "Step 1: Setting up environment" << std::endl;
  setenv("ALIYUN_OSS_ACCESS_KEY_ID", oss_ak.c_str(), 1);
  setenv("ALIYUN_OSS_SECRET_ACCESS_KEY", oss_sk.c_str(), 1);
  setenv("ALIYUN_OSS_ENDPOINT", kOssEndpoint.c_str(), 1);

  // Create OSS file system
  CloudFileSystemOptions cloud_fs_options;
  cloud_fs_options.src_bucket.SetBucketPrefix("");
  cloud_fs_options.src_bucket.SetBucketName(kOssBucket);
  cloud_fs_options.src_bucket.SetObjectPath(kOssObjectPrefix);
  cloud_fs_options.src_bucket.SetRegion(kOssRegion);

  cloud_fs_options.dest_bucket.SetBucketPrefix("");
  cloud_fs_options.dest_bucket.SetBucketName(kOssBucket);
  cloud_fs_options.dest_bucket.SetObjectPath(kOssObjectPrefix);
  cloud_fs_options.dest_bucket.SetRegion(kOssRegion);

  cloud_fs_options.create_bucket_if_missing = false;
  cloud_fs_options.keep_local_sst_files = true;

  std::cout << "Step 2: Creating OSS file system..." << std::endl;
  CloudFileSystem* cfs;
  std::shared_ptr<FileSystem> cloud_fs;
  Status s = CloudFileSystemEnv::NewOssFileSystem(
      FileSystem::Default(), kOssBucket, kOssObjectPrefix, kOssRegion,
      kOssBucket, kOssObjectPrefix, kOssRegion,
      cloud_fs_options, nullptr, &cfs);
  
  if (!s.ok()) {
    fprintf(stderr, "Failed to create OSS file system: %s\n", s.ToString().c_str());
    return -1;
  }
  cloud_fs.reset(cfs);
  std::cout << "  ✓ OSS file system created" << std::endl << std::endl;

  // Create DB options
  std::cout << "Step 3: Configuring RocksDB options..." << std::endl;
  auto cloud_env = NewCompositeEnv(cloud_fs);
  Options options;
  options.env = cloud_env.get();
  options.create_if_missing = true;
  
  // Configure for write-heavy workload
  options.write_buffer_size = 64 * 1024 * 1024;  // 64MB memtable
  options.max_write_buffer_number = 3;
  options.min_write_buffer_number_to_merge = 1;
  options.level0_file_num_compaction_trigger = 4;
  options.max_background_jobs = 4;
  options.compression = kNoCompression;  // No compression for simplicity
  options.use_fsync = false;  // Avoid macOS F_FULLFSYNC issues

  std::cout << "  Write buffer size: " << (options.write_buffer_size / 1024 / 1024) << " MB" << std::endl;
  std::cout << "  Max write buffers: " << options.max_write_buffer_number << std::endl;
  std::cout << "  Compression: None" << std::endl << std::endl;

  // Open database
  std::cout << "Step 4: Opening database..." << std::endl;
  DBCloud* db;
  std::string persistent_cache = "";
  s = DBCloud::Open(options, kDBPath, persistent_cache, 0, &db);
  if (!s.ok()) {
    fprintf(stderr, "Failed to open database: %s\n", s.ToString().c_str());
    return -1;
  }
  std::cout << "  ✓ Database opened" << std::endl << std::endl;

  // Write options
  WriteOptions write_options;
  write_options.disableWAL = false;  // Keep WAL for durability

  // Statistics
  int64_t total_bytes = 0;
  int flush_count = 0;
  auto start_time = std::chrono::high_resolution_clock::now();
  auto last_report_time = start_time;

  std::cout << "Step 5: Starting continuous write stream..." << std::endl;
  std::cout << "Progress: [";
  std::cout.flush();

  // Simulate continuous data stream
  for (int i = 0; i < num_records; i++) {
    // Generate key and value
    std::string key = "record_" + std::to_string(i);
    std::string value = generate_telemetry_data(i);

    // Write to database
    s = db->Put(write_options, key, value);
    if (!s.ok()) {
      fprintf(stderr, "\nFailed to write record %d: %s\n", i, s.ToString().c_str());
      delete db;
      return -1;
    }

    total_bytes += key.size() + value.size();

    // Progress reporting every 10% or every batch
    if ((i + 1) % (num_records / 10) == 0 || (i + 1) % batch_size == 0) {
      std::cout << "=" << std::flush;

      // Report statistics every batch
      if ((i + 1) % batch_size == 0) {
        auto now = std::chrono::high_resolution_clock::now();
        auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(now - last_report_time).count();
        double throughput = (batch_size * 1000.0) / duration;  // records/sec
        last_report_time = now;
      }
    }

    // Trigger manual flush periodically to test OSS upload
    if ((i + 1) % (batch_size * 10) == 0) {
      std::cout << "\n  [Flush #" << (flush_count + 1) << "] at record " << (i + 1) << std::flush;
      db->Flush(FlushOptions());
      flush_count++;
      std::cout << " - Done" << std::endl;
      std::cout << "Progress: [";
      // Print progress bar again
      for (int j = 0; j <= (i + 1) / (num_records / 10); j++) {
        std::cout << "=";
      }
      std::cout << std::flush;
    }
  }

  std::cout << "] Done!" << std::endl << std::endl;

  auto end_time = std::chrono::high_resolution_clock::now();
  auto total_duration = std::chrono::duration_cast<std::chrono::milliseconds>(end_time - start_time).count();

  std::cout << "Step 6: Flushing remaining data..." << std::endl;
  db->Flush(FlushOptions());
  std::cout << "  ✓ Data flushed to SST files" << std::endl << std::endl;

  // Get database statistics
  std::string db_stats;
  db->GetProperty("rocksdb.stats", &db_stats);

  std::cout << "Step 7: Closing database..." << std::endl;
  delete db;
  std::cout << "  ✓ Database closed" << std::endl << std::endl;

  // Print statistics
  double total_mb = total_bytes / (1024.0 * 1024.0);
  double throughput_mb_per_sec = (total_mb * 1000.0) / total_duration;
  double records_per_sec = (num_records * 1000.0) / total_duration;

  std::cout << "=== STREAM WRITE BENCHMARK RESULTS ===" << std::endl;
  std::cout << "Total records: " << num_records << std::endl;
  std::cout << "Total data: " << std::fixed << std::setprecision(2) << total_mb << " MB" << std::endl;
  std::cout << "Total time: " << total_duration << " ms" << std::endl;
  std::cout << "Throughput: " << std::fixed << std::setprecision(2) << throughput_mb_per_sec << " MB/s" << std::endl;
  std::cout << "Records/sec: " << std::fixed << std::setprecision(0) << records_per_sec << std::endl;
  std::cout << "Manual flushes: " << flush_count << std::endl;
  std::cout << "======================================" << std::endl << std::endl;

  std::cout << "Database Statistics:" << std::endl;
  std::cout << db_stats << std::endl;

  std::cout << "✓ Check OSS bucket '" << kOssBucket << "/" << kOssObjectPrefix
            << "' for uploaded SST files!" << std::endl;

  return 0;
}


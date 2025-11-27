## RocksDB-Cloud on Cloud Storage Services

This directory contains the extensions needed to make rocksdb store
files in cloud storage environments, including:
- Amazon Web Services (AWS) S3
- Aliyun Object Storage Service (OSS)

### Examples
Here are examples of code that uses rocksdb-cloud:
- AWS S3: [cloud_durable_example.cc](https://github.com/rockset/rocksdb-cloud/blob/master/cloud/examples/cloud_durable_example.cc)
- Aliyun OSS: [cloud_oss_durable_example.cc](cloud/examples/cloud_oss_durable_example.cc)

The Makefile in that directory shows how you can link your application with the rocksdb-cloud library.

### Compile

#### AWS S3 Support
The compilation process assumes that the AWS c++ SDK is installed in
the default location of /usr/local. You can follow the steps listed
here https://github.com/aws/aws-sdk-cpp (version 1.7.325 or later)
to install the c++ AWS sdk.

If you want to compile rocksdb with AWS support, please set the following
environment variable USE_AWS=1.

#### Aliyun OSS Support
For Aliyun OSS support, the OSS C++ SDK is already included in the
aliyun-oss-cpp-sdk directory. To compile with OSS support, set:

   USE_ALIYUN_OSS=1

#### Kafka Support
If you want to compile rocksdb so that the write ahead log is stored
in Kafka, then set environment variable USE_KAFKA=1. You have to use
the C++ kafka client by downloading and installing the code from
https://github.com/edenhill/librdkafka.

#### Build Command
Then run

   make clean all db_bench USE_AWS=1 USE_ALIYUN_OSS=1

This will create the libraries that you can link into your application.

For detailed build instructions, see:
- [AWS Build Guide](aws/README.md)
- [Aliyun OSS Build Guide](oss/BUILD_GUIDE.md)

The cloud unit tests need a cloud storage bucket to store files. Please set the
following environment variables to run the cloud unit tests:

#### For AWS S3:
AWS_ACCESS_KEY_ID     : your aws access credentials
AWS_SECRET_ACCESS_KEY : your secret key
AWS_DEFAULT_REGION    : the AWS region of your client (e.g. us-west-2)

#### For Aliyun OSS:
ALIYUN_OSS_ACCESS_KEY_ID     : your aliyun access key id
ALIYUN_OSS_SECRET_ACCESS_KEY : your aliyun secret access key
ALIYUN_OSS_ENDPOINT          : OSS endpoint (e.g. oss-cn-hangzhou.aliyuncs.com)
ALIYUN_OSS_REGION            : OSS region (e.g. oss-cn-hangzhou)

### Run Unit Tests

make check J=1

### Measure Performance

#### AWS S3:
To run dbbench,
   db_bench --env_uri="s3://" --aws_access_id=xxx --aws_secret_key=yyy
This will create files in a bucket named rockset.dbbench.$USER where $USER is the name of the user who is running the benchmark.

#### Aliyun OSS:
To run dbbench with OSS,
   db_bench --env_uri="oss://" --oss_bucket=your_bucket --oss_region=oss-cn-hangzhou
This will create files in the specified OSS bucket.

### Additional Resources
- [Aliyun OSS Documentation](oss/README.md)
- [Aliyun OSS Build Guide](oss/BUILD_GUIDE.md)
- [Implementation Summary](../OSS_IMPLEMENTATION_SUMMARY.md)




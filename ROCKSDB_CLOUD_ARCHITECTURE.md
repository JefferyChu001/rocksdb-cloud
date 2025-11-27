# RocksDB Cloud 架构详解

## 一、上传到 OSS 的三个文件说明

### 1. IDENTITY 文件
- **作用**: 数据库唯一标识符
- **内容**: 一个 UUID 字符串（例如：`a8d3c411-c617-4cb5-a665-ab5f2520f85a`）
- **用途**: 
  - 唯一标识这个 RocksDB 实例
  - 用于在云端注册数据库
  - 防止多个数据库实例冲突
- **生成时机**: 数据库首次创建时

### 2. MANIFEST-xxx 文件
- **作用**: 版本管理和元数据
- **内容**: 二进制格式，记录数据库的版本历史
- **包含信息**:
  - SST 文件列表（哪些文件属于哪个层级）
  - Column Family 信息
  - Compaction 历史
  - 文件的 key range 信息
  - 每个文件的元数据（大小、序列号等）
- **用途**: 
  - 数据库恢复时知道有哪些 SST 文件
  - 跟踪 LSM Tree 的结构
  - 记录版本变更历史

### 3. CLOUDMANIFEST 文件
- **作用**: 云端版本控制
- **内容**: JSON 格式，记录云端文件的版本信息
- **包含信息**:
  - 当前 MANIFEST 文件名
  - 云端 SST 文件列表
  - 上传时间戳
  - 文件校验和
- **用途**:
  - 协调本地和云端的文件同步
  - 避免重复上传
  - 支持多实例读取

## 二、RocksDB Cloud vs 普通 RocksDB

### 普通 RocksDB
```
本地磁盘
├── IDENTITY
├── MANIFEST-000001
├── 000001.sst
├── 000002.sst
├── 000003.log (WAL)
└── OPTIONS-000001
```

### RocksDB Cloud
```
本地磁盘                     云存储 (OSS/S3)
├── IDENTITY         ─────>  segment/IDENTITY
├── MANIFEST-xxx     ─────>  segment/MANIFEST-xxx
├── CLOUDMANIFEST    ─────>  segment/CLOUDMANIFEST
├── 000001.sst       ─────>  segment/000001.sst
├── 000002.sst       ─────>  segment/000002.sst
├── 000003.log (本地)
└── OPTIONS-000001
```

### 主要区别

| 特性 | 普通 RocksDB | RocksDB Cloud |
|------|-------------|---------------|
| 数据持久化 | 仅本地磁盘 | 本地 + 云存储 |
| SST 文件 | 本地存储 | 上传到云端，本地可选保留 |
| WAL 日志 | 本地存储 | 本地存储（可选 Kafka） |
| 故障恢复 | 需要本地备份 | 从云端恢复 |
| 多实例访问 | 不支持 | 支持只读副本 |
| 存储成本 | 本地磁盘 | 云存储（更便宜） |

## 三、本地 Compaction 和云端同步机制

### Compaction 流程

```
1. 本地 Compaction 触发
   ├── MemTable flush 到 SST
   ├── L0 -> L1 compaction
   └── L1 -> L2 compaction

2. 生成新的 SST 文件
   ├── 本地写入新 SST
   └── 更新 MANIFEST

3. 上传到云端
   ├── 上传新 SST 文件
   ├── 更新 MANIFEST
   └── 更新 CLOUDMANIFEST

4. 清理本地旧文件（可选）
   ├── 删除已合并的旧 SST
   └── 保留最新的 SST（根据配置）
```

### 本地 Merge 策略

RocksDB Cloud 的本地 merge 和普通 RocksDB **完全相同**，因为：

1. **Compaction 在本地执行**
   - 所有的 LSM Tree 操作都在本地完成
   - Compaction 算法不变
   - Merge 逻辑不变

2. **云端只是存储层**
   - 云端存储的是 compaction 后的结果
   - 不参与 merge 计算
   - 只负责持久化

3. **工作流程**:
   ```
   写入数据 -> MemTable -> Flush -> SST (本地)
                                      ↓
                                   Compaction (本地 merge)
                                      ↓
                                   新 SST (本地)
                                      ↓
                                   上传到 OSS
                                      ↓
                                   删除本地旧 SST (可选)
   ```

## 四、详细的数据流

### 写入流程
```
1. Put("key1", "value1")
   ↓
2. 写入 MemTable (内存)
   ↓
3. 写入 WAL (本地磁盘，用于崩溃恢复)
   ↓
4. MemTable 满了 -> Flush
   ↓
5. 生成 SST 文件 (本地)
   ↓
6. 上传 SST 到 OSS
   ↓
7. 更新 MANIFEST 和 CLOUDMANIFEST
```

### Compaction 流程（本地 Merge）
```
触发条件：
- L0 文件数量过多
- 某一层文件大小超过阈值
- 手动触发

执行过程：
1. 选择需要合并的文件
   例如：L0: [001.sst, 002.sst, 003.sst]
        L1: [010.sst, 011.sst]

2. 在本地读取这些文件
   - 如果本地有缓存，直接读取
   - 如果本地没有，从 OSS 下载

3. 执行多路归并排序（本地）
   - 合并重复的 key
   - 删除过期的数据
   - 应用 compaction filter

4. 生成新的 SST 文件（本地）
   例如：L1: [020.sst, 021.sst]

5. 上传新文件到 OSS
   OSS: segment/020.sst
   OSS: segment/021.sst

6. 更新 MANIFEST
   - 删除旧文件引用
   - 添加新文件引用

7. 上传新 MANIFEST 到 OSS

8. 清理本地旧文件（根据配置）
   - keep_local_sst_files=true: 保留
   - keep_local_sst_files=false: 删除
```

### 读取流程
```
1. Get("key1")
   ↓
2. 查找 MemTable (内存)
   ↓
3. 查找 Immutable MemTable
   ↓
4. 查找 SST 文件（从 L0 到 L6）
   ├── 检查本地缓存
   ├── 如果没有，从 OSS 下载
   └── 读取数据
   ↓
5. 返回结果
```

## 五、关键配置选项

### keep_local_sst_files
- `true`: 本地保留所有 SST 文件（快速读取，占用磁盘）
- `false`: 只保留活跃的 SST，旧文件删除（节省磁盘，读取可能需要下载）

### keep_local_log_files
- `true`: 保留 WAL 日志文件
- `false`: WAL 可以删除（因为 SST 已经在云端）

### resync_on_open
- `true`: 打开数据库时从云端同步最新状态
- `false`: 使用本地状态

## 六、元数据对象 (.rockset/dbid/)

除了三个主要文件，还有一个隐藏的元数据对象：

```
.rockset/dbid/<UUID>
```

**作用**:
- 注册数据库实例
- 存储元数据: `dirname=segment`
- 用于数据库发现和管理
- 支持多数据库共享同一个 bucket

**内容**:
```json
{
  "metadata": {
    "dirname": "segment"
  }
}
```

这个对象建立了 **dbid -> 目录路径** 的映射，允许通过 UUID 找到数据库的实际存储位置。

## 七、优势和使用场景

### 优势
1. **持久化**: 数据自动备份到云端
2. **弹性**: 本地磁盘故障不影响数据安全
3. **成本**: 云存储比本地 SSD 便宜
4. **共享**: 支持只读副本（多个实例读取同一份数据）
5. **恢复**: 快速从云端恢复数据库

### 使用场景
1. **日志存储**: 历史日志可以存储在云端
2. **时序数据**: 旧数据迁移到云端
3. **数据分析**: 计算节点从云端读取数据
4. **灾难恢复**: 自动云端备份
5. **成本优化**: 冷数据存储在云端

## 八、总结

RocksDB Cloud 是在普通 RocksDB 基础上增加了云存储层，核心的 LSM Tree、Compaction、Merge 逻辑**完全不变**，只是将持久化层从本地磁盘扩展到了云存储。本地仍然执行所有的计算密集型操作（compaction、merge），云端只负责存储和持久化。



#pragma once
#include <string>
#include <sstream>
#include <sys/types.h>
#include <sys/uio.h>
#include <unistd.h>
#include <fcntl.h>
#include <iostream>
#include <fstream>
#include <string_view>
#include <vector>
#include <cstdint>

#include "log.hpp"
#include "common/status.h"
//logrecord
//对应一个WAL文件

//目前问题，WAL无法支持空值还有空格
enum class OpType {
    PUT,
    DEL,
    INVALID
};

enum class ReadResult{
    Line,
    EndOfFile,
    Truncated,
    Error,
    Ok
};

enum class WalReadState {
    Record,          
    End,             
    IncompleteTail   // 遇到不完整的尾部
};

struct LogRecord {
    OpType type = OpType::INVALID;
    std::string key;
    std::string value;  // Delete 不使用
};

class WALLog{
    public:
    // WAL：不存在就创建，存在就打开并追加
    explicit WALLog(const std::string& path);
    WALLog() = default;

    WALLog(const WALLog&) = delete;
    WALLog& operator=(const WALLog&) = delete;
    ~WALLog();

    //给文件中加文本 to be deleted
    bool append(const std::string& record);

    //新版本写入函数
    Status appendPut(
        std::string_view key,
        std::string_view value);

    Status appendDelete(std::string_view key);
    Status truncateIncompleteTail();

    
    
    bool resetAfterFlush();//清空文件内容
    // 从文件开头开始一次恢复。
    Status rewindForReplay();

    //从文件中读取原始文本 to be deleted
    ReadResult readLine(std::string& line);

    // 读取并验证一条记录；按约定处理残尾。
    Status readNext(LogRecord& out, WalReadState& state);
    LogRecord parse( std::string_view input);

    //把文件在操作系统缓存中的修改同步到持久化存储
    bool sync();//to be replaced
    Status newsync();


    private:
    OpType to_type(std::string_view name);
    std::string_view next_token(std::string_view& input);

    Status encodeWalRecord(OpType type, 
        std::string_view key, 
        std::string_view value, 
        std::vector<std::uint8_t>&frame);

    Status readFrame(
        std::vector<std::uint8_t>&frame,
        WalReadState& state);

    Status decodeWalRecord(
        std::vector<std::uint8_t>&frame,
    LogRecord& record);

    Status validateWalRecord(
        OpType type,
        std::string_view key,
        std::string_view value
    );

    Status appendRecord(
        OpType type,
        std::string_view key,
        std::string_view value
    );


    bool write_failed_ = false;
    std::string pending_;//存储未处理的内容
    bool reached_eof_ = false;

    off_t replay_offset_ = 0;//下一条记录的起点，也是此前已验证记录的结束位置。
    off_t replay_file_size_ = 0;//本次恢复开始时获取的文件大小。
    int fd_ =-1 ;
};
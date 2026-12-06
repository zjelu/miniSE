#include "WAL.hpp"
#include "common/status.h"
#include "common/coding.h"
#include "common/checksum.h"
#include <sys/stat.h>

#include <algorithm>
#include <cerrno>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <cstring>
#include <array>
#include <system_error>

//这是重构代码之后打算实行的新底层写入函数
//到时候上层调用它就行了，我们将它设计为private
namespace {

constexpr std::size_t kCrcOffset = 0;
constexpr std::size_t kTypeOffset = 4;
constexpr std::size_t kKeyLenOffset = 5;
constexpr std::size_t kValLenOffset = 9;
constexpr std::size_t kHeaderSize = 13;

Status readExact(
    int fd,
    std::uint8_t* dst,
    std::size_t len
){
    if (fd < 0) {
        return Status::IOError("write: invalid file descriptor");
    }
    std::size_t bytes_read = 0;

    while (bytes_read < len) {
        const ssize_t n = ::read(
            fd,
            dst + bytes_read,
            len - bytes_read
        );

        if (n > 0) {
            bytes_read += static_cast<std::size_t>(n);
            continue;
        }

       if (n == 0) {
            return Status::Corruption(
                "read: unexpected EOF; expected "
                + std::to_string(len)
                + " bytes, got "
                + std::to_string(bytes_read)
            );
        }

        const int error = errno;
        if (error == EINTR) {
            continue;
        }
        return Status::IOError(
            "bytes_read failed after "
            + std::to_string(bytes_read)
            + " bytes: errno="
            + std::to_string(error)
            + " ("
            + std::error_code(
                error, std::generic_category()
              ).message()
            + ")"
        );
    }

    return Status::OK();
}


Status writeAll(
    int fd,
    const std::uint8_t* data,
    std::size_t len
) {
    if (fd < 0) {
        return Status::IOError("write: invalid file descriptor");
    }

    // 调用者保证：len > 0 时，data 指向至少 len 个可读字节。
    std::size_t written = 0;

    while (written < len) {
        /*const auto count = std::min(
            len - written,
            static_cast<std::size_t>(
                std::numeric_limits<ssize_t>::max()
            )
        );*///我比较喜欢简洁易读一点的代码
        const ssize_t n = ::write(
            fd,
            data + written,
            len - written
        );

        if (n > 0) {
            written += static_cast<std::size_t>(n);
            continue;
        }

        if (n == 0) {
            return Status::IOError(
                "write: no progress after "
                + std::to_string(written) + " bytes"
            );
        }

        const int error = errno;

        if (error == EINTR) {
            continue;
        }

        return Status::IOError(
            "write failed after "
            + std::to_string(written)
            + " bytes: errno="
            + std::to_string(error)
            + " ("
            + std::error_code(
                error, std::generic_category()
              ).message()
            + ")"
        );
    }

    return Status::OK();
}
}


WALLog::WALLog(const std::string& path){
    fd_ = open(
        path.c_str(),
         O_RDWR | O_CREAT | O_APPEND,
        0644
    );

    if (fd_ == -1) {
        perror("open AOF");
    }
}

//单纯的把string写到文件中
bool WALLog::append(const std::string& record){
       std::string data = record;

    if (data.empty() || data.back() != '\n') {
        data.push_back('\n');
    }

    std::size_t written = 0;
    while (written < data.size()) {
        ssize_t n = write(
            fd_,
            data.data() + written,
            data.size() - written
        );
        if (n > 0) {
            written += static_cast<std::size_t>(n);
            continue;
        }

        if (n == -1 && errno == EINTR) {
            continue;
        }
        if (n == -1) {
            perror("write");
            return false;
        }
        // write() 返回 0：没有取得进展，避免死循环
        return false;
    }
    return true;
}

//parse函数无法处理空格与空值
//暂时只能够接受不含换行与空格的非空字符串
LogRecord WALLog::parse(std::string_view input){
 std::string_view command =
    next_token(input);

    OpType type = to_type(command);

    // SET key value
    if (type == OpType::PUT) {
       const std::string_view key =
            next_token(input);

        const std::string_view value =
            next_token(input);

        if (key.empty() || value.empty()) {
            return LogRecord{};
        }

        if (!next_token(input).empty()) {
            return LogRecord{};
        }

        return LogRecord{
            OpType::PUT,
            std::string(key),
            std::string(value)
        };
    }

      // 一个 key 的命令
    if (type == OpType::DEL )
    {
       std::string_view key =
        next_token(input);

        if (key.empty()) {
            return LogRecord{};
        }

        if (!next_token(input).empty()) {
            return  LogRecord{};
        }

        return LogRecord{type, std::string(key),{}};
    }
    return LogRecord{};
}

WALLog::~WALLog()
{
    if (fd_ != -1) {
        close(fd_);
    }
}

std::string_view WALLog::next_token(
    std::string_view& input
)
{
    // 跳过开头的空格
    while (!input.empty() &&
           input.front() == ' ')
    {
        input.remove_prefix(1);
    }

    if (input.empty()) {
        return {};
    }

    const std::size_t space =
        input.find(' ');

    if (space == std::string_view::npos)
    {
        std::string_view token = input;

        input = {};
        return token;
    }

    std::string_view token =
        input.substr(0, space);

    input.remove_prefix(space + 1);

    return token;
}

OpType WALLog::to_type(
    std::string_view name
)
{
    if (name == "PUT") {
        return OpType::PUT;
    }
    if (name == "DEL") {
        return OpType::DEL;
    }
    return OpType::INVALID;
}

ReadResult WALLog::readLine(std::string& line){
    line.clear();
    while(true){
        auto pos =pending_.find('\n');

        if(pos != std::string::npos){
            line.assign(pending_,0,pos);
            pending_.erase(0,pos+1);//性能存疑
            return ReadResult::Line;
        }

        if(reached_eof_){
            return pending_.empty()
            ?ReadResult::EndOfFile
            :ReadResult::Truncated;
        }

        //把文件中的内容读取到pending中
        char buffer[4096];
        ssize_t n = read(fd_,buffer,sizeof(buffer));

        if(n>0){
            pending_.append(buffer,static_cast<std::size_t>(n));
        }else if (n == 0) {
            reached_eof_ = true;
        } else if (errno != EINTR) {
            return ReadResult::Error;
        }
    }
}

Status WALLog::readNext(LogRecord& out, WalReadState& state) {
    std::vector<std::uint8_t> frame;

    auto status = readFrame(frame, state);
    if (!status.ok() || state != WalReadState::Record) {
        return status;
    }

    LogRecord record;
    status = decodeWalRecord(frame, record);
    if (!status.ok()) {
        return status;
    }

    out = std::move(record);
    replay_offset_ += static_cast<off_t>(frame.size());

    return Status::OK();
}

//判断 EOF、读帧头、检查长度上限和剩余空间、读 payload，报告残尾
Status WALLog::readFrame(
    std::vector<std::uint8_t>&frame,
    WalReadState& state){
     constexpr std::size_t kHeaderSize = 13;
    constexpr std::uint32_t kMaxFieldSize = 16 * 1024 * 1024;

    const auto remaining = static_cast<std::uint64_t>(
        replay_file_size_ - replay_offset_
    );

    // 1. 正好在帧边界结束。
    if (remaining == 0) {
        state = WalReadState::End;
        return Status::OK();
    }
    // 2. 连固定头部都不完整。
    if (remaining < kHeaderSize) {
        state = WalReadState::IncompleteTail;
        return Status::OK();//为什么异常的情况也要返回Status::OK()
    }
    //读满13字节头
    std::array<std::uint8_t, kHeaderSize> header{};
     auto status = readExact(fd_, header.data(), header.size());
    if (!status.ok()) {
        return status;
    }

    const auto key_len =
        ministore::decodeFixed32LE(header.data() + 5);
    const auto value_len =
        ministore::decodeFixed32LE(header.data() + 9);

    if (key_len > kMaxFieldSize ||
        value_len > kMaxFieldSize) {
        return Status::Corruption(
           "field exceeds size limit"
        );
    }

    const std::uint64_t payload_size =
        static_cast<std::uint64_t>(key_len) + value_len;

    // 5. 检查范围后再分配内存。
    if (payload_size > remaining - kHeaderSize) {
        state = WalReadState::IncompleteTail;
        return Status::OK(); //为什么异常的情况也要返回Status::OK()
    }

    // 前面已经限制每个字段最多 16 MiB，
    // 因此总大小可放入本项目的 32/64 位 size_t。
    const auto frame_size =
        kHeaderSize + static_cast<std::size_t>(payload_size);

    frame.resize(frame_size);
    std::memcpy(
        frame.data(),
        header.data(),
        header.size()
    );

    // readExact 在 len == 0 时直接成功，支持空 payload。
    status = readExact(
        fd_,
        frame.data() + kHeaderSize,
        static_cast<std::size_t>(payload_size)
    );

    if (!status.ok()) {
        return status;
    }
    state = WalReadState::Record;
    return Status::OK();

}

//检查操作类型、DEL 约束和 CRC，生成 LogRecord
/*
字节偏移     内容                 长度
0～3        保存的 CRC           4 字节
4           操作类型 type        1 字节
5～8        key_len              4 字节
9～12       value_len            4 字节
13～…       key                  key_len 字节
之后        value                value_len 字节
*/

Status WALLog::decodeWalRecord(
    std::vector<std::uint8_t>&frame,
    LogRecord& out){
    
    const auto* data = frame.data();

    //因为保存的 CRC 就放在记录开头的 4 个字节里，所以从 data 开始读。
    const auto stored_crc = ministore::decodeFixed32LE(data);
    const auto type_byte = data[4];
    const auto key_len = ministore::decodeFixed32LE(data + 5);
    const auto value_len = ministore::decodeFixed32LE(data + 9);

    const auto actual_crc = ministore::crc32(
        frame.data() + 4,//跳过保存的 CRC
        frame.size() - 4 // 剩余字节数
    );

    if (actual_crc != stored_crc) {
        return Status::Corruption(
           "CRC mismatch"
        );
    }

    // 7. 全部验证通过后，才生成并发布记录。
    LogRecord record;
    if (type_byte != 0 && type_byte != 1) {
        return Status::Corruption("Invalid WAL operation");
    }

    if (type_byte == 1 && value_len != 0) {
        return Status::Corruption("DEL must have an empty value");
    }

    record.type = type_byte == 0 ? OpType::PUT : OpType::DEL;
    const auto key_begin = frame.begin() + kHeaderSize;
    const auto value_begin = key_begin + key_len;
    
    //从key_begin地址为起点，
   record.key.assign(key_begin, value_begin);
   record.value.assign(value_begin, value_begin + value_len);

    out = std::move(record);

    return Status::OK();

}

Status WALLog::rewindForReplay() {
    struct stat file_info {};
    //学习求出文件大小加模式化异常处理
    while (::fstat(fd_, &file_info) == -1) {
        const int error = errno;
        if (error == EINTR) {
            continue;
        }
        return Status::IOError(
            "fstat WAL failed: errno=" + std::to_string(error)
        );
    }

    if (file_info.st_size < 0) {
        return Status::IOError("Invalid WAL file size");
    }

    while (::lseek(fd_, 0, SEEK_SET) == -1) {
    const int error = errno;
    if (error == EINTR) {
        continue;
    }

    return Status::IOError(
        "rewind WAL failed: errno=" + std::to_string(error)
        );
    }

 // 上面的系统调用全部成功后，再更新恢复状态。
    replay_offset_ = 0;
    replay_file_size_ = file_info.st_size;

    pending_.clear();
    reached_eof_ = false;
    return Status::OK();
}

// WAL.cc
bool WALLog::resetAfterFlush() {
    // 清空文件内容；处理信号中断。
    while (::ftruncate(fd_, 0) == -1) {
        if (errno == EINTR) continue;

        perror("truncate WAL");
        return false;
    }

    // ftruncate 不会重置文件偏移，需要单独处理。
    if (::lseek(fd_, 0, SEEK_SET) == -1) {
        perror("seek WAL");
        return false;
    }

    // 丢弃读取旧日志时留下的缓冲状态。
    pending_.clear();
    reached_eof_ = false;

    // 确认文件长度变为 0 的修改已经持久化。
    return sync();
}

bool WALLog::sync() {
    while (::fsync(fd_) == -1) {
        if (errno == EINTR) {
            continue;
        }
        perror("fsync WAL");
        return false;
    }

    return true;
}

Status WALLog::newsync(){
      if (write_failed_) {
        return Status::IOError(
            "WAL sync refused after an I/O failure"
        );
    }
    while(true){
        if (::fsync(fd_) == 0) {
            return Status::OK();
        }

        const int error = errno;

        if (error == EINTR) {
            continue;
        }

        write_failed_ = true;

        return Status::IOError(
            "fsync failed: errno="
            + std::to_string(error)
            + " ("
            + std::error_code(
                error, std::generic_category()
              ).message()
            + ")"
        );
    }
}

 Status WALLog::encodeWalRecord(OpType type, 
        std::string_view key, 
        std::string_view value, 
        std::vector<std::uint8_t>&frame){

        auto status = validateWalRecord(type, key, value);
        if (!status.ok()) {
            return status;
        }
        const auto key_len = static_cast<std::uint32_t>(key.size());
        const auto val_len = static_cast<std::uint32_t>(value.size());

    std::vector<std::uint8_t> buffer(
        kHeaderSize + key.size() + value.size()
    );

    auto* data = buffer.data();

    // Encode header.
    data[kTypeOffset] = static_cast<std::uint8_t>(type);
    ministore::encodeFixed32LE(data + kKeyLenOffset, key_len);
    ministore::encodeFixed32LE(data + kValLenOffset, val_len);

    // Encode payload.
    if (!key.empty()) {
        std::memcpy(data + kHeaderSize, key.data(), key_len);
    }

    if (!value.empty()) {
        std::memcpy(
            data + kHeaderSize + key_len,
            value.data(),
            val_len
        );
    }

    // CRC covers all fields except itself.
    const auto checksum = ministore::crc32(
        data + kTypeOffset,
        buffer.size() - kTypeOffset
    );
    //加入秘文由于检验,这里kCrcOffset=0
    ministore::encodeFixed32LE(data + kCrcOffset, checksum);


    frame.swap(buffer);
    return Status::OK();   
}

Status WALLog::validateWalRecord(
    OpType type,
    std::string_view key,
    std::string_view value
) {
    constexpr std::size_t kMaxFieldSize = 16 * 1024 * 1024;
    if (type != OpType::PUT && type != OpType::DEL) {
        return Status::InvalidArgument("Invalid WAL operation");
    }

    if (key.size() > kMaxFieldSize ||
        value.size() > kMaxFieldSize) {
        return Status::InvalidArgument("WAL field exceeds size limit");
    }

    if (type == OpType::DEL && !value.empty()) {
        return Status::InvalidArgument("DEL must have an empty value");
    }

    return Status::OK();
}

Status WALLog::appendRecord(
        OpType type,
        std::string_view key,
        std::string_view value
    ){
        if(write_failed_){
            return Status::IOError(
                "WAL writes disabled after an I/O failure"
            );
        }

        std::vector<std::uint8_t> frame;
        //把字节都装入frame，顺便加入长度字节
        auto status = encodeWalRecord(type, key, value, frame);
        if (!status.ok()) {
            return status;
        }

        status = writeAll(fd_, frame.data(), frame.size());
        if (!status.ok()) {
            write_failed_ = true;
        }

        return status;
}

Status WALLog::appendPut(
    std::string_view key,
    std::string_view value){
    return appendRecord(OpType::PUT, key, value);
}

Status WALLog::appendDelete(std::string_view key){
    return appendRecord(OpType::DEL, key, {});
}


Status WALLog::truncateIncompleteTail(){

    if (write_failed_) {
        return Status::IOError(
            "WAL truncation refused after an I/O failure"
        );
    }

    while (::ftruncate(fd_, replay_offset_) == -1) {
        const int error = errno;
        if (error == EINTR) {
            continue;
        }

        write_failed_ = true;
        return Status::IOError(
            "truncate WAL failed: errno=" + std::to_string(error)
        );
    }

    while (::lseek(fd_, replay_offset_, SEEK_SET) == -1) {
        const int error = errno;
        if (error == EINTR) {
            continue;
        }

        write_failed_ = true;
        return Status::IOError(
            "seek WAL failed: errno=" + std::to_string(error)
        );
    }

    if(!this->newsync().ok()){
        return Status::IOError("failed to sync when truncateIncompleteTail");
    } 

    replay_file_size_ = replay_offset_;
    return Status::OK();

}


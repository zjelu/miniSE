1. 二进制帧布局：一条 WAL 记录落盘时，你打算按什么字节顺序组织？（需要思考：包含哪些字段、字节序怎么定、CRC32 应该覆盖哪些字段、能否支持空 value 或含 \n/空格的 key？）
字段包括操作类型，键与值，字节序应该是小端序。应该支持空 value 或含 \n/空格的 key，CRC32 其实我不太了解

2. 统一错误契约（Status）：如果把 WAL 的接口返回值升级成统一的 Status 类（以后也能推广到整个 miniSE），你认为最少需要定义哪些错误码？为什么这样分？
错误码设计 尝试写入失败，写入越界，
         读取到文件末尾未找到，读取越界，尝试读取失败，读取错误数据
         同步失败


3. 崩溃恢复的核心边界（最关键的设计题）：引擎重启回放 WAL 时，遇到下面两种情况，你打算怎么区分、分别采取什么策略？

情况 A：文件末尾有一条写了一半的记录（例如写入中途断电，长度字段不全，或 payload 缺了几个字节）。
正常回放前几条完整且校验成功的记录。
丢弃最后一条不完整记录。
使用 WAL 截断至最后一条有效记录的结束位置

情况 B：文件中间某条记录的 CRC32 校验失败（静默磁盘损坏）。
立即停止 WAL 回放。
报告  错误，包括损坏记录的文件偏移量。
保留原始 WAL 文件，不进行自动截断。

4. 接口边界：在尽量少改动 StoreEngine 的前提下，你打算给 WAL 定义哪几个核心对外方法？签名大致长什么样？
 append(const std::string& record);
//重置
 rewindForReplay();//保留文件内容
 resetAfterFlush();//清空文件内容
 sync()

parse(line);

5. 验证思路：改完之后，你打算设计哪 3~4 个最关键的测试用例（包含模拟断电截断或篡改字节），来证明这套机制是可靠的？
我可能会设计crash point，污染持久化存储的文件，掉电测试这几个用例子

## review 后的修改版本
1.[crc32: 4B] [op_type: 1B] [key_len: 4B] [val_len: 4B] [key: key_len B] [value: val_len B]

2. 通用工程原则：错误码只表达“这是哪一类故障、调用方该怎么应对”，而具体的动作和上下文（比如哪个文件、是 write 还是 fsync、errno 是多少）放进 Status 的 std::string message_ 里
kOk：成功。

kNotFound：正常业务未找到（例如 Get 查无此 key）。

kCorruption：数据损坏（CRC 不匹配、格式非法）——意味着数据本身不可信，重试没用。

kIOError：底层系统 I/O 故障（写失败、读失败、sync 失败、磁盘满）——具体原因写进 message。

kInvalidArgument：调用方传参非法

3. 归类为报错停机，这样能够提高数据的合法性，安全性。即使判断错误，损失相比另外一种归类也很小

4. 给 WAL 暴露的 最终对外方法签名
Status appendPut(std::string_view key, std::string_view value) 和 Status appendDelete(std::string_view key)

回放：
逐条读取式 Status readNext(WalRecord& out, bool& eof)
逐条读取式的逻辑流更加直接，清晰，容易理解。
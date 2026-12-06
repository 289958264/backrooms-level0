#pragma once
// ---------------------------------------------------------------------------
// PathUtil.h -- 资源路径解析
// 程序从磁盘读取 .vert/.frag 着色器文件, 但工作目录不一定是可执行文件目录,
// 因此这里提供一组候选目录的搜索逻辑 (可执行文件目录及其上两级 + 当前目录)。
// ---------------------------------------------------------------------------
#include <string>

namespace br {

// 可执行文件所在目录, 带尾部路径分隔符。
std::string executableDir();

// 在若干候选根目录中查找相对路径 rel 是否存在, 返回第一个命中的绝对路径。
// 找不到时返回空串。
std::string findResource(const std::string& rel);

// 同 findResource, 但找不到时直接抛出带说明的异常 (着色器缺失属于致命错误)。
std::string requireResource(const std::string& rel);

}  // namespace br
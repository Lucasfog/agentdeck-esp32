#include "http_reader.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>

namespace core {

void HttpReader::feed(const char *data, size_t len) {
  while (len && state_ != Done && state_ != Failed) {
    if (state_ == Body || state_ == ChunkData) {
      const size_t n = std::min(len, left_);
      if (!sink_(data, n)) {
        state_ = Failed;
        return;
      }
      data += n;
      len -= n;
      left_ -= n;
      if (!left_) state_ = state_ == Body ? Done : ChunkEnd;
      continue;
    }
    const char c = *data++;
    len--;
    if (c == '\n') {
      if (!line_.empty() && line_.back() == '\r') line_.pop_back();
      line();
      line_.clear();
    } else if (line_.size() < 1024) {
      line_ += c;
    } else {
      state_ = Failed;
    }
  }
}

void HttpReader::line() {
  switch (state_) {
    case StatusLine:
      if (line_.compare(0, 7, "HTTP/1.") != 0 || line_.size() < 12) {
        state_ = Failed;
        return;
      }
      status_ = atoi(line_.c_str() + 9);
      state_ = Headers;
      return;
    case Headers: {
      if (line_.empty()) {
        state_ = chunked_ ? ChunkSize : left_ ? Body : Done;
        return;
      }
      std::string h = line_;
      std::transform(h.begin(), h.end(), h.begin(), [](unsigned char c) { return std::tolower(c); });
      if (h.compare(0, 15, "content-length:") == 0) left_ = strtoul(h.c_str() + 15, nullptr, 10);
      if (h.compare(0, 18, "transfer-encoding:") == 0 && h.find("chunked") != std::string::npos) chunked_ = true;
      if (h.compare(0, 11, "connection:") == 0 && h.find("close") != std::string::npos) keepAlive_ = false;
      return;
    }
    case ChunkSize: {
      char *end = nullptr;
      left_ = strtoul(line_.c_str(), &end, 16);
      if (end == line_.c_str()) state_ = Failed;
      else state_ = left_ ? ChunkData : Trailer;
      return;
    }
    case ChunkEnd: state_ = line_.empty() ? ChunkSize : Failed; return;
    case Trailer:
      if (line_.empty()) state_ = Done;
      return;
    default: return;
  }
}

}  // namespace core

#pragma once
#include <cstddef>
#include <functional>
#include <string>

namespace core {
// Leitor incremental de uma resposta HTTP/1.1: aceita Content-Length e chunked.
class HttpReader {
 public:
  using Sink = std::function<bool(const char *, size_t)>;  // false = corpo grande demais
  explicit HttpReader(Sink sink) : sink_(std::move(sink)) {}
  void feed(const char *data, size_t len);
  bool done() const { return state_ == Done; }
  bool failed() const { return state_ == Failed; }
  int status() const { return status_; }
  bool keepAlive() const { return keepAlive_; }

 private:
  enum State { StatusLine, Headers, Body, ChunkSize, ChunkData, ChunkEnd, Trailer, Done, Failed };
  void line();
  Sink sink_;
  State state_ = StatusLine;
  std::string line_;
  size_t left_ = 0;
  int status_ = 0;
  bool chunked_ = false, keepAlive_ = true;
};
}  // namespace core

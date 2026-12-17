// Sockets for the programs that talk over TCP (iteration 12).
#include "net.h"

#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstring>

#ifndef _WIN32
#include <sys/select.h>
#include <sys/time.h>
#endif

namespace tifa {
namespace net {

bool net_start(std::string& err) {
#ifdef _WIN32
  WSADATA wsa;
  if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
    err = "WSAStartup failed";
    return false;
  }
#else
  // Writing to a program that has gone away must fail, not kill this one:
  // the voice or the ears may quit while the bridge keeps talking to them.
  std::signal(SIGPIPE, SIG_IGN);
  (void)err;
#endif
  return true;
}

void close_socket(sock_t s) {
  if (s == kNoSocket) return;
#ifdef _WIN32
  closesocket(s);
#else
  close(s);
#endif
}

sock_t listen_on(int port, int& bound, std::string& err) {
  sock_t ls = socket(AF_INET, SOCK_STREAM, 0);
  if (ls == kNoSocket) {
    err = "cannot make a socket";
    return kNoSocket;
  }
  int yes = 1;
  setsockopt(ls, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&yes), sizeof yes);
  sockaddr_in addr{};
  addr.sin_family = AF_INET;
  addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  addr.sin_port = htons(static_cast<unsigned short>(port));
  if (bind(ls, reinterpret_cast<sockaddr*>(&addr), sizeof addr) != 0 || listen(ls, 1) != 0) {
    err = "cannot listen on port " + std::to_string(port) + " (is something else using it?)";
    close_socket(ls);
    return kNoSocket;
  }
  sockaddr_in got{};
  socklen_t len = sizeof got;
  getsockname(ls, reinterpret_cast<sockaddr*>(&got), &len);
  bound = ntohs(got.sin_port);
  return ls;
}

sock_t accept_one(sock_t listener) { return accept(listener, nullptr, nullptr); }

sock_t connect_to(const std::string& host, int port, std::string& err) {
  sock_t s = socket(AF_INET, SOCK_STREAM, 0);
  if (s == kNoSocket) {
    err = "cannot make a socket";
    return kNoSocket;
  }
  sockaddr_in addr{};
  addr.sin_family = AF_INET;
  addr.sin_port = htons(static_cast<unsigned short>(port));
  if (inet_pton(AF_INET, host.c_str(), &addr.sin_addr) != 1 || connect(s, reinterpret_cast<sockaddr*>(&addr), sizeof addr) != 0) {
    err = "cannot connect to " + host + ":" + std::to_string(port);
    close_socket(s);
    return kNoSocket;
  }
  return s;
}

bool readable_within(sock_t s, int ms) {
  fd_set set;
  FD_ZERO(&set);
  FD_SET(s, &set);
  timeval tv{};
  tv.tv_sec = ms / 1000;
  tv.tv_usec = (ms % 1000) * 1000;
#ifdef _WIN32
  const int n = select(0, &set, nullptr, nullptr, &tv);
#else
  const int n = select(s + 1, &set, nullptr, nullptr, &tv);
#endif
  return n > 0;
}

bool Conn::fill() {
  if (at_ > 0 && at_ == buf_.size()) {
    buf_.clear();
    at_ = 0;
  }
  char chunk[65536];
  const int n = static_cast<int>(recv(s_, chunk, static_cast<int>(sizeof chunk), 0));
  if (n <= 0) {
    closed_ = true;
    return false;
  }
  buf_.append(chunk, static_cast<size_t>(n));
  return true;
}

bool Conn::read_line(std::string& line) {
  for (;;) {
    const size_t nl = buf_.find('\n', at_);
    if (nl != std::string::npos) {
      line = buf_.substr(at_, nl - at_);
      at_ = nl + 1;
      if (!line.empty() && line.back() == '\r') line.pop_back();
      return true;
    }
    if (at_ > 0) {  // keep the buffer from growing without end
      buf_.erase(0, at_);
      at_ = 0;
    }
    if (!fill()) return false;
  }
}

bool Conn::read_line_within(std::string& line, int ms) {
  const std::int64_t until = now_ms() + ms;
  for (;;) {
    const size_t nl = buf_.find('\n', at_);
    if (nl != std::string::npos) {
      line = buf_.substr(at_, nl - at_);
      at_ = nl + 1;
      if (!line.empty() && line.back() == '\r') line.pop_back();
      return true;
    }
    if (at_ > 0) {
      buf_.erase(0, at_);
      at_ = 0;
    }
    const std::int64_t left = until - now_ms();
    if (left <= 0 || !readable_within(s_, static_cast<int>(left))) return false;
    if (!fill()) return false;
  }
}

bool Conn::read_exact(size_t n, std::string& out) {
  out.clear();
  while (buf_.size() - at_ < n) {
    if (at_ > 0) {
      buf_.erase(0, at_);
      at_ = 0;
    }
    if (!fill()) return false;
  }
  out = buf_.substr(at_, n);
  at_ += n;
  return true;
}

bool Conn::send_all(const std::string& data) {
  size_t sent = 0;
  while (sent < data.size()) {
    const int n = static_cast<int>(send(s_, data.data() + sent, static_cast<int>(data.size() - sent), 0));
    if (n <= 0) {
      closed_ = true;
      return false;
    }
    sent += static_cast<size_t>(n);
  }
  return true;
}

std::int64_t now_ms() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

bool Link::set_address(const std::string& text, std::string& err) {
  std::string host = "127.0.0.1", port_text = text;
  const size_t colon = text.rfind(':');
  if (colon != std::string::npos) {
    host = text.substr(0, colon);
    port_text = text.substr(colon + 1);
  }
  const int port = std::atoi(port_text.c_str());
  if (host.empty() || port <= 0 || port > 65535 || port_text.find_first_not_of("0123456789") != std::string::npos) {
    err = "\"" + text + "\" is not an address: give host:port, or a port on this machine";
    return false;
  }
  close();
  host_ = host;
  port_ = port;
  address_ = host + ":" + std::to_string(port);
  return true;
}

bool Link::ensure(std::int64_t now) {
  if (s_ != kNoSocket) return true;
  if (port_ <= 0 || now - last_try_ms_ < 3000) return false;
  last_try_ms_ = now;
  std::string err;
  s_ = connect_to(host_, port_, err);
  if (s_ == kNoSocket) return false;
  conn_ = new Conn(s_);
  return true;
}

bool Link::ask(const std::string& line, std::string& reply, int wait_ms) {
  if (!ensure(now_ms())) return false;
  if (!conn_->send_all(line + "\n") || !conn_->read_line_within(reply, wait_ms)) {
    // A hang-up, or no answer in time: a late answer would be taken for the
    // next one's, so the link is dropped and made again in a few seconds.
    close();
    return false;
  }
  return true;
}

bool Link::tell(const std::string& line) {
  if (!ensure(now_ms())) return false;
  if (!conn_->send_all(line + "\n")) {
    close();
    return false;
  }
  return true;
}

void Link::close() {
  delete conn_;
  conn_ = nullptr;
  close_socket(s_);
  s_ = kNoSocket;
}

}  // namespace net
}  // namespace tifa

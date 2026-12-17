// Sockets for the programs that talk to each other over TCP with JSON lines
// (iteration 12): the eyes' server, the ears, the voice, and the bridge's
// links to the ears and the voice. Winsock on Windows, POSIX elsewhere. No
// dependencies: the mind never includes this.
#pragma once

#include <cstdint>
#include <string>

#ifdef _WIN32
// Before any Windows header: no min and max macros, and none of the rarely
// used parts of windows.h (CMake defines both on Windows too).
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace tifa {
namespace net {

#ifdef _WIN32
using sock_t = SOCKET;
constexpr sock_t kNoSocket = INVALID_SOCKET;
#else
using sock_t = int;
constexpr sock_t kNoSocket = -1;
#endif

bool net_start(std::string& err);  // Winsock needs starting; elsewhere SIGPIPE is set aside (a lost peer fails a send, no more)
void close_socket(sock_t s);
// A listening socket on the port (0: any free port; the one given is in bound).
sock_t listen_on(int port, int& bound, std::string& err);
sock_t accept_one(sock_t listener);
sock_t connect_to(const std::string& host, int port, std::string& err);
// Whether a line can be read from the socket within so many milliseconds
// (0: is one there now). False on a timeout; true when data or a hang-up waits.
bool readable_within(sock_t s, int ms);

// A connection with a read buffer: lines, and exact runs of bytes.
class Conn {
 public:
  explicit Conn(sock_t s) : s_(s) {}
  bool read_line(std::string& line);
  bool read_exact(size_t n, std::string& out);
  bool send_all(const std::string& data);
  // A line already buffered, or arriving within so many milliseconds; false
  // on a timeout (nothing is lost) or a hang-up (closed() says which).
  bool read_line_within(std::string& line, int ms);
  bool closed() const { return closed_; }
  sock_t socket() const { return s_; }

 private:
  bool fill();
  sock_t s_;
  std::string buf_;
  size_t at_ = 0;
  bool closed_ = false;
};

// A link to another program (iteration 12): the bridge's line to the ears
// and to the voice. Connects when first used, and again after a hang-up,
// trying at most every few seconds so a program not running costs nothing.
class Link {
 public:
  Link() = default;
  Link(const std::string& host, int port) : host_(host), port_(port) {}
  // "host:port" or "port" (127.0.0.1); false on a malformed address.
  bool set_address(const std::string& text, std::string& err);
  bool wanted() const { return port_ > 0; }
  bool connected() const { return s_ != kNoSocket; }
  const std::string& address() const { return address_; }
  // Send a line and read one line back, within the wait; false if the other
  // program is not there, hung up, or answered nothing in time (then the
  // link is dropped and made again in a few seconds).
  bool ask(const std::string& line, std::string& reply, int wait_ms = 200);
  // Send a line and read nothing back.
  bool tell(const std::string& line);
  void close();
  ~Link() { close(); }
  Link(const Link&) = delete;  // it owns a socket: one owner
  Link& operator=(const Link&) = delete;

 private:
  bool ensure(std::int64_t now_ms);
  std::string host_ = "127.0.0.1", address_;
  int port_ = 0;
  sock_t s_ = kNoSocket;
  Conn* conn_ = nullptr;
  std::int64_t last_try_ms_ = -100000;
};

std::int64_t now_ms();

}  // namespace net
}  // namespace tifa

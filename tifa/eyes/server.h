// tifa_eyes (iteration 10): the eyes as a TCP server, one body at a time.
// The sockets are the shared ones in net/ (iteration 12): Winsock on Windows
// and POSIX elsewhere, as in the bridge.
#pragma once

#include <cstdint>
#include <string>

#include "net.h"
#include "vision.h"

namespace tifa {
namespace eyes {

using net::sock_t;
using net::kNoSocket;
using net::net_start;
using net::close_socket;
using net::listen_on;
using net::accept_one;
using net::connect_to;
using net::Conn;

struct ServeOptions {
  bool quiet = false;
  std::string gallery;  // where the faces she knows are kept, if anywhere
};

// Serve one body until it hangs up: frames in, snapshots out. Returns how
// many frames were seen.
std::int64_t serve(sock_t s, Eyes& eyes, const ServeOptions& opt);

}  // namespace eyes
}  // namespace tifa

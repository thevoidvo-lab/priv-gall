#include "mod/NowPlayingSocket.hpp"
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#include <cerrno>
namespace sky {
void NowPlayingSocket::close() { if (fd_ >= 0) { ::close(fd_); fd_ = -1; } buf_.clear(); }

bool NowPlayingSocket::tryConnect() {
  int fd = ::socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0);
  if (fd < 0) return false;
  ::fcntl(fd, F_SETFL, ::fcntl(fd, F_GETFL, 0) | O_NONBLOCK);
  sockaddr_in a{}; a.sin_family = AF_INET; a.sin_port = htons(port_); ::inet_pton(AF_INET, "127.0.0.1", &a.sin_addr);
  int rc = ::connect(fd, reinterpret_cast<sockaddr*>(&a), sizeof a);
  if (rc != 0 && errno != EINPROGRESS) { ::close(fd); return false; }
  if (rc != 0) {
    pollfd p{fd, POLLOUT, 0};
    if (::poll(&p, 1, 30) <= 0) { ::close(fd); return false; }   // loopback answers instantly; 30 ms is plenty
    int err = 0; socklen_t len = sizeof err;
    if (::getsockopt(fd, SOL_SOCKET, SO_ERROR, &err, &len) != 0 || err != 0) { ::close(fd); return false; }
  }
  fd_ = fd;
  return true;
}

std::optional<NowPlaying> NowPlayingSocket::poll() {
  using namespace std::chrono;
  if (fd_ < 0) {
    auto now = steady_clock::now();
    if (now < nextTry_) return std::nullopt;
    nextTry_ = now + seconds(2);
    if (!tryConnect()) return std::nullopt;
  }
  char tmp[4096]; bool dead = false;
  for (;;) {
    ssize_t n = ::recv(fd_, tmp, sizeof tmp, MSG_DONTWAIT);
    if (n > 0) { buf_.append(tmp, static_cast<size_t>(n)); if (buf_.size() > 65536) buf_.erase(0, buf_.size() - 65536); continue; }
    if (n == 0) { dead = true; break; }
    if (errno == EAGAIN || errno == EWOULDBLOCK) break;
    if (errno == EINTR) continue;
    dead = true; break;
  }
  std::optional<NowPlaying> last;
  for (size_t pos; (pos = buf_.find('\n')) != std::string::npos;) {
    auto np = parseNowPlaying(std::string_view(buf_).substr(0, pos));
    buf_.erase(0, pos + 1);
    if (np) last = std::move(np);
  }
  if (dead) { close(); nextTry_ = steady_clock::now() + seconds(2); }
  return last;
}
}  // namespace sky

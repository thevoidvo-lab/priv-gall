#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#include <chrono>
#include <cstdio>
#include <thread>
#include "mod/NowPlayingSocket.hpp"
using namespace sky; using namespace std::chrono;
static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)
int main() {
  // 1) no server: poll returns quickly with nothing, and does not hammer connect()
  { NowPlayingSocket s(1); auto t0 = steady_clock::now(); CHECK(!s.poll()); CHECK(!s.poll()); CHECK(duration_cast<milliseconds>(steady_clock::now() - t0).count() < 200); CHECK(!s.connected()); }
  // 2) server sending split / multiple lines
  int ls = ::socket(AF_INET, SOCK_STREAM, 0); int one = 1; ::setsockopt(ls, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
  sockaddr_in a{}; a.sin_family = AF_INET; a.sin_port = 0; ::inet_pton(AF_INET, "127.0.0.1", &a.sin_addr);
  CHECK(::bind(ls, (sockaddr*)&a, sizeof a) == 0 && ::listen(ls, 1) == 0);
  socklen_t l = sizeof a; ::getsockname(ls, (sockaddr*)&a, &l); uint16_t port = ntohs(a.sin_port);
  std::thread srv([&] {
    int c = ::accept(ls, nullptr, nullptr);
    auto w = [&](char const* s) { ::send(c, s, std::strlen(s), 0); };
    w("{\"title\":\"A\",\"artist\":\"B\",\"duration\":200.5,\"position\":10,\"playing\":true}\nnot json\n{\"title\":\"A2\",");
    std::this_thread::sleep_for(milliseconds(120));
    w("\"artist\":\"B2\",\"position\":3.5,\"playing\":false}\n");
    std::this_thread::sleep_for(milliseconds(300));
    ::close(c);
  });
  NowPlayingSocket s(port);
  std::optional<NowPlaying> first, last; auto t0 = steady_clock::now();
  while (steady_clock::now() - t0 < seconds(3) && !(last && last->title == "A2")) {
    if (auto np = s.poll()) { if (!first) first = np; last = np; }
    std::this_thread::sleep_for(milliseconds(20));
  }
  CHECK(first && first->title == "A" && first->artist == "B" && first->duration == 200.5 && first->hasPosition && first->position == 10 && first->playing);
  CHECK(last && last->title == "A2" && last->artist == "B2" && last->position == 3.5 && !last->playing);   // split line reassembled, garbage skipped
  t0 = steady_clock::now(); while (s.connected() && steady_clock::now() - t0 < seconds(2)) { s.poll(); std::this_thread::sleep_for(milliseconds(20)); }
  CHECK(!s.connected());   // server closed: client notices and will retry later
  srv.join(); ::close(ls);
  std::printf(fails ? "%d FAILURES\n" : "SOCKET TESTS PASS\n", fails);
  return fails != 0;
}

// BSD sockets and name lookup. The game's sockets are the PC's sockets. Names resolve by one rule: an
// address stays itself, this PC and localhost are the loopback, the multiplayer master
// (*-mp*.cloudcell.com) is the career's server host (no server: no answer, so the game shows its own
// "no connection"), and every other name fails, so the game never reaches the internet (its HTTP goes
// through Java to the bridge).
#include "engine/runtime/libc/Network.h"

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <memory>
#include <cstring>
#include <mutex>
#include <string>
#include <vector>

#include "engine/runtime/libc/Descriptors.h"

namespace rr3::engine::libc {
namespace {

constexpr std::uint64_t kFailed = ~std::uint64_t{0};
constexpr std::int32_t kInet = 2;
constexpr std::int32_t kStream = 1;
constexpr std::int32_t kDatagram = 2;
constexpr std::int32_t kTcp = 6;
constexpr std::int32_t kUdp = 17;
constexpr std::int32_t kPassive = 1;          // AI_PASSIVE
constexpr std::int32_t kEaiNoName = 8;        // bionic's EAI_NONAME
constexpr std::int32_t kEaiService = 9;       // EAI_SERVICE
constexpr std::int32_t kEaiMemory = 6;        // EAI_MEMORY
constexpr std::int32_t kNonBlocking = 04000;  // O_NONBLOCK, SOCK_NONBLOCK
constexpr std::int32_t kSetFlags = 4;         // F_SETFL
constexpr std::uint64_t kFionbio = 0x5421;
constexpr std::uint64_t kFionread = 0x541B;
constexpr std::size_t kSetBits = 1024;  // FD_SETSIZE

// bionic's struct addrinfo on ARM64
struct GuestAddrinfo {
  std::int32_t flags;
  std::int32_t family;
  std::int32_t socktype;
  std::int32_t protocol;
  std::uint32_t addrlen;
  std::uint32_t pad;
  std::uint64_t canonname;
  std::uint64_t addr;
  std::uint64_t next;
};
static_assert(sizeof(GuestAddrinfo) == 48);

struct SockaddrIn {
  std::uint16_t family;
  std::uint16_t port;  // network order
  std::array<std::uint8_t, 4> address;
  std::array<std::uint8_t, 8> zero;
};
static_assert(sizeof(SockaddrIn) == 16);

void fail(Call& c, std::int64_t negativeErrno) {
  errno = static_cast<int>(-negativeErrno);
  c.returns(kFailed);
}

void answer(Call& c, std::int64_t result) {
  if (result < 0) {
    fail(c, result);
  } else {
    c.returns(static_cast<std::uint64_t>(result));
  }
}

std::uint16_t networkOrder(std::uint16_t v) { return static_cast<std::uint16_t>((v >> 8U) | (v << 8U)); }

std::string lowerCase(std::string text) {
  for (auto& ch : text) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
  return text;
}

bool digitsOnly(const std::string& s) {
  return !s.empty() && s.find_first_not_of("0123456789") == std::string::npos;
}

}  // namespace

std::optional<std::array<std::uint8_t, 4>> numeric4(const std::string& text) {
  std::array<std::uint8_t, 4> out{};
  std::size_t at = 0;
  for (std::size_t i = 0; i < out.size(); ++i) {
    auto end = text.find('.', at);
    if ((i < 3) == (end == std::string::npos)) return std::nullopt;
    auto part = text.substr(at, end == std::string::npos ? std::string::npos : end - at);
    if (!digitsOnly(part) || part.size() > 3 || std::stoi(part) > 255) return std::nullopt;
    out.at(i) = static_cast<std::uint8_t>(std::stoi(part));
    at = end + 1;
  }
  return out;
}

std::optional<std::array<std::uint8_t, 4>> Resolver::local(const std::string& name) const {
  if (auto address = numeric4(name)) return address;
  auto lower = lowerCase(name);
  if (lower == "localhost" || lower == hostName) return std::array<std::uint8_t, 4>{127, 0, 0, 1};
  return std::nullopt;
}

std::optional<std::array<std::uint8_t, 4>> Resolver::lookup(const std::string& name) const {
  auto lower = lowerCase(name);
  if (lower.ends_with(".cloudcell.com") && lower.find("-mp") != std::string::npos) return local(multiplayerHost);
  return local(name);
}

void installNetwork(Runtime& r, Descriptors& d, platform::Memory& memory, Resolver resolver) {
  auto* net = d.network();
  auto sock = [&d](Call& c, int index) { return d.socket(c.i64(index)); };

  r.function("socket", [&d, net](Call& c) {
    auto handle = net->socket(c.i32(0), c.i32(1), c.i32(2));
    answer(c, handle < 0 ? handle : d.addSocket(handle));
  });
  r.function("socketpair", [](Call& c) { fail(c, -EOPNOTSUPP); });
  r.function("connect", [net, sock](Call& c) {
    auto s = sock(c, 0);
    answer(c, s ? net->connect(*s, c.pointer<void>(1), c.u32(2)) : -EBADF);
  });
  r.function("bind", [net, sock](Call& c) {
    auto s = sock(c, 0);
    answer(c, s ? net->bind(*s, c.pointer<void>(1), c.u32(2)) : -EBADF);
  });
  r.function("listen", [net, sock](Call& c) {
    auto s = sock(c, 0);
    answer(c, s ? net->listen(*s, c.i32(1)) : -EBADF);
  });
  r.function("accept", [&d, net, sock](Call& c) {
    auto s = sock(c, 0);
    if (!s) return fail(c, -EBADF);
    auto handle = net->accept(*s, c.pointer<void>(1), c.pointer<std::uint32_t>(2));
    answer(c, handle < 0 ? handle : d.addSocket(handle));
  });
  r.function("send", [net, sock](Call& c) {
    auto s = sock(c, 0);
    answer(c, s ? net->send(*s, c.pointer<void>(1), c.u64(2), c.i32(3), nullptr, 0) : -EBADF);
  });
  r.function("sendto", [net, sock](Call& c) {
    auto s = sock(c, 0);
    answer(c, s ? net->send(*s, c.pointer<void>(1), c.u64(2), c.i32(3), c.pointer<void>(4), c.u32(5)) : -EBADF);
  });
  r.function("recv", [net, sock](Call& c) {
    auto s = sock(c, 0);
    answer(c, s ? net->receive(*s, c.pointer<void>(1), c.u64(2), c.i32(3), nullptr, nullptr) : -EBADF);
  });
  r.function("recvfrom", [net, sock](Call& c) {
    auto s = sock(c, 0);
    answer(c, s ? net->receive(*s, c.pointer<void>(1), c.u64(2), c.i32(3), c.pointer<void>(4),
                               c.pointer<std::uint32_t>(5))
                : -EBADF);
  });
  r.function("sendmmsg", [](Call& c) { fail(c, -ENOSYS); });
  r.function("recvmmsg", [](Call& c) { fail(c, -ENOSYS); });
  r.function("setsockopt", [net, sock](Call& c) {
    auto s = sock(c, 0);
    answer(c, s ? net->setOption(*s, c.i32(1), c.i32(2), c.pointer<void>(3), c.u32(4)) : -EBADF);
  });
  r.function("getsockopt", [net, sock](Call& c) {
    auto s = sock(c, 0);
    answer(c, s ? net->option(*s, c.i32(1), c.i32(2), c.pointer<void>(3), c.pointer<std::uint32_t>(4)) : -EBADF);
  });
  r.function("getsockname", [net, sock](Call& c) {
    auto s = sock(c, 0);
    answer(c, s ? net->address(*s, false, c.pointer<void>(1), c.pointer<std::uint32_t>(2)) : -EBADF);
  });
  r.function("getpeername", [net, sock](Call& c) {
    auto s = sock(c, 0);
    answer(c, s ? net->address(*s, true, c.pointer<void>(1), c.pointer<std::uint32_t>(2)) : -EBADF);
  });
  r.function("shutdown", [net, sock](Call& c) {
    auto s = sock(c, 0);
    answer(c, s ? net->shutdown(*s, c.i32(1)) : -EBADF);
  });
  // fcntl: a socket's blocking mode; for files the flags stay as they were opened
  r.function("fcntl", [net, sock](Call& c) {
    auto s = sock(c, 0);
    if (s && c.i32(1) == kSetFlags) return answer(c, net->blocking(*s, (c.i32(2) & kNonBlocking) == 0));
    c.returns(std::uint64_t{0});
  });
  r.function("ioctl", [net, sock](Call& c) {
    auto s = sock(c, 0);
    if (!s) return fail(c, -ENOTTY);
    if (c.u64(1) == kFionbio) return answer(c, net->blocking(*s, *c.pointer<std::int32_t>(2) == 0));
    if (c.u64(1) == kFionread) {
      auto bytes = net->pending(*s);
      if (bytes < 0) return fail(c, bytes);
      *c.pointer<std::int32_t>(2) = static_cast<std::int32_t>(bytes);
      return c.returns(std::uint64_t{0});
    }
    fail(c, -ENOTTY);
  });
  // poll(fds, n, timeout): struct pollfd is the same on both sides
  r.function("poll", [net, sock, &d](Call& c) {
    struct Guest {
      std::int32_t fd;
      std::int16_t events;
      std::int16_t revents;
    };
    auto* fds = c.pointer<Guest>(0);
    std::vector<platform::PollEntry> entries;
    std::vector<std::size_t> which;
    for (std::uint64_t i = 0; i < c.u64(1); ++i) {
      fds[i].revents = 0;
      if (auto s = d.socket(fds[i].fd)) {
        entries.push_back({*s, fds[i].events});
        which.push_back(i);
      }
    }
    (void)sock;
    auto r2 = net->poll(entries, c.i32(2));
    if (r2 < 0) return fail(c, r2);
    for (std::size_t k = 0; k < entries.size(); ++k) fds[which[k]].revents = entries[k].returned;
    answer(c, r2);
  });
  // select(n, read, write, except, timeout) on poll
  r.function("select", [net, &d](Call& c) {
    constexpr std::int16_t kIn = 1;
    constexpr std::int16_t kOut = 4;
    auto n = static_cast<std::size_t>(std::min<std::int64_t>(c.i64(0), kSetBits));
    std::array<std::uint64_t*, 3> sets{c.pointer<std::uint64_t>(1), c.pointer<std::uint64_t>(2),
                                       c.pointer<std::uint64_t>(3)};
    auto has = [](const std::uint64_t* set, std::size_t fd) { return set && (set[fd / 64] >> (fd % 64) & 1U); };
    std::vector<platform::PollEntry> entries;
    std::vector<std::size_t> fds;
    for (std::size_t fd = 0; fd < n; ++fd) {
      auto events = static_cast<std::int16_t>((has(sets[0], fd) ? kIn : 0) | (has(sets[1], fd) ? kOut : 0));
      if (events == 0) continue;
      auto s = d.socket(static_cast<std::int64_t>(fd));
      if (!s) return fail(c, -EBADF);
      entries.push_back({*s, events});
      fds.push_back(fd);
    }
    int timeout = -1;
    if (auto* tv = c.pointer<std::int64_t>(4)) timeout = static_cast<int>(tv[0] * 1000 + tv[1] / 1000);
    auto ready = net->poll(entries, timeout);
    if (ready < 0) return fail(c, ready);
    for (auto* set : {sets[0], sets[1], sets[2]}) {
      if (set) std::memset(set, 0, (n + 7) / 8);
    }
    std::int64_t count = 0;
    for (std::size_t k = 0; k < entries.size(); ++k) {
      auto fd = fds[k];
      auto mark = [fd, &count](std::uint64_t* set) {
        set[fd / 64] |= std::uint64_t{1} << (fd % 64);
        ++count;
      };
      if (sets[0] && (entries[k].returned & (kIn | 0x18)) != 0) mark(sets[0]);  // in, hang up, error
      if (sets[1] && (entries[k].returned & kOut) != 0) mark(sets[1]);
    }
    answer(c, count);
  });
  r.function("__FD_SET_chk", [](Call& c) {
    auto fd = c.u64(0);
    if (fd < kSetBits) c.pointer<std::uint64_t>(1)[fd / 64] |= std::uint64_t{1} << (fd % 64);
  });
  r.function("__FD_CLR_chk", [](Call& c) {
    auto fd = c.u64(0);
    if (fd < kSetBits) c.pointer<std::uint64_t>(1)[fd / 64] &= ~(std::uint64_t{1} << (fd % 64));
  });
  r.function("__FD_ISSET_chk", [](Call& c) {
    auto fd = c.u64(0);
    c.returns(fd < kSetBits && (c.pointer<std::uint64_t>(1)[fd / 64] >> (fd % 64) & 1U) ? 1 : 0);
  });

  // names
  auto shared = std::make_shared<Resolver>(std::move(resolver));
  r.function("gethostname", [shared](Call& c) {
    std::strncpy(c.pointer<char>(0), shared->hostName.c_str(), c.u64(1));
    c.returns(std::uint64_t{0});
  });
  // getaddrinfo(node, service, hints, result): IPv4 entries in one page of guest memory
  r.function("getaddrinfo", [shared, &memory](Call& c) {
    const char* node = c.text(0);
    const char* service = c.text(1);
    const auto* hints = c.pointer<GuestAddrinfo>(2);
    std::array<std::uint8_t, 4> address{0, 0, 0, 0};
    if (node != nullptr) {
      auto found = shared->lookup(node);
      if (!found) return c.returns(static_cast<std::uint64_t>(kEaiNoName));
      address = *found;
    } else if (hints == nullptr || (hints->flags & kPassive) == 0) {
      address = {127, 0, 0, 1};
    }
    std::uint16_t port = 0;
    if (service != nullptr && *service != '\0') {
      if (!digitsOnly(service) || std::stoul(service) > 65535) return c.returns(static_cast<std::uint64_t>(kEaiService));
      port = static_cast<std::uint16_t>(std::stoul(service));
    }
    if (hints != nullptr && hints->family != 0 && hints->family != kInet) {
      return c.returns(static_cast<std::uint64_t>(kEaiNoName));
    }
    std::vector<std::pair<std::int32_t, std::int32_t>> kinds;
    std::int32_t wanted = hints != nullptr ? hints->socktype : 0;
    if (wanted == 0 || wanted == kStream) kinds.emplace_back(kStream, kTcp);
    if (wanted == 0 || wanted == kDatagram) kinds.emplace_back(kDatagram, kUdp);
    if (kinds.empty()) kinds.emplace_back(wanted, 0);
    auto page = memory.allocate(memory.pageSize());
    if (page == 0) return c.returns(static_cast<std::uint64_t>(kEaiMemory));
    auto* entries = reinterpret_cast<GuestAddrinfo*>(page);  // NOLINT(performance-no-int-to-ptr)
    auto* addresses = reinterpret_cast<SockaddrIn*>(page + kinds.size() * sizeof(GuestAddrinfo));  // NOLINT
    for (std::size_t i = 0; i < kinds.size(); ++i) {
      addresses[i] = {static_cast<std::uint16_t>(kInet), networkOrder(port), {}, {}};
      addresses[i].address = address;
      entries[i] = {hints != nullptr ? hints->flags : 0, kInet, kinds[i].first, kinds[i].second,
                    sizeof(SockaddrIn), 0, 0, reinterpret_cast<std::uint64_t>(&addresses[i]),
                    i + 1 < kinds.size() ? reinterpret_cast<std::uint64_t>(&entries[i + 1]) : 0};
    }
    *c.pointer<std::uint64_t>(3) = page;
    c.returns(std::uint64_t{0});
  });
  r.function("freeaddrinfo", [&memory](Call& c) {
    if (c.u64(0) != 0) memory.release(c.u64(0), memory.pageSize());
  });
  r.function("gai_strerror", [](Call& c) {
    static const char* const kNoName = "No address associated with hostname";
    static const char* const kOther = "Unknown error";
    c.returns(c.i32(0) == kEaiNoName ? kNoName : kOther);
  });
  // gethostbyname: one hostent of the thread, as bionic keeps it
  r.function("gethostbyname", [shared](Call& c) {
    struct Hostent {
      std::uint64_t name;
      std::uint64_t aliases;
      std::int32_t type;
      std::int32_t length;
      std::uint64_t list;
    };
    thread_local Hostent entry{};
    thread_local std::array<std::uint8_t, 4> bytes{};
    thread_local std::array<std::uint64_t, 2> list{};
    thread_local std::array<std::uint64_t, 1> aliases{};
    thread_local std::string name;
    auto found = c.text(0) != nullptr ? shared->lookup(c.text(0)) : std::nullopt;
    if (!found) return c.returns(std::uint64_t{0});
    name = c.text(0);
    bytes = *found;
    list = {reinterpret_cast<std::uint64_t>(bytes.data()), 0};
    entry = {reinterpret_cast<std::uint64_t>(name.c_str()), reinterpret_cast<std::uint64_t>(aliases.data()), kInet, 4,
             reinterpret_cast<std::uint64_t>(list.data())};
    c.returns(&entry);
  });
  // getnameinfo: numeric answers only (NI_NUMERICHOST is what a name would come back as anyway)
  r.function("getnameinfo", [](Call& c) {
    const auto* a = c.pointer<SockaddrIn>(0);
    if (a == nullptr || a->family != kInet) return c.returns(static_cast<std::uint64_t>(kEaiNoName));
    if (auto* host = c.pointer<char>(2)) {
      auto text = std::to_string(a->address[0]) + "." + std::to_string(a->address[1]) + "." +
                  std::to_string(a->address[2]) + "." + std::to_string(a->address[3]);
      std::strncpy(host, text.c_str(), c.u64(3));
    }
    if (auto* service = c.pointer<char>(4)) {
      std::strncpy(service, std::to_string(networkOrder(a->port)).c_str(), c.u64(5));
    }
    c.returns(std::uint64_t{0});
  });
  r.function("if_nametoindex", [](Call& c) { c.returns(std::uint64_t{0}); });
}

}  // namespace rr3::engine::libc

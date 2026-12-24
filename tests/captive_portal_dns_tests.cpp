#include <algorithm>
#include <cassert>
#include <iostream>
#include <string>
#include <vector>
#include "components/captive_portal/dns_server_esp32_idf.h"

constexpr uint8_t TYPE_A = 1;
constexpr uint8_t TYPE_AAAA = 28;

std::vector<uint8_t> dns_query(const std::string &hostname, uint8_t type, uint8_t dns_class = 1) {
  std::vector<uint8_t> packet{0x12, 0x34, 0x01, 0x00, 0x00, 0x01, 0, 0, 0, 0, 0, 0};
  size_t start = 0;
  while (start < hostname.size()) {
    size_t end = hostname.find('.', start);
    if (end == std::string::npos) end = hostname.size();
    packet.push_back(end - start);
    packet.insert(packet.end(), hostname.begin() + start, hostname.begin() + end);
    start = end + 1;
  }
  packet.insert(packet.end(), {0, 0, type, 0, dns_class});
  return packet;
}

int main() {
  esphome::captive_portal::DNSServer server;
  server.start(esphome::network::IPAddress("192.168.4.1"));
  sockaddr_storage bound{};
  socklen_t length = sizeof(bound);
  assert(getsockname(esphome::socket::last_server_fd, reinterpret_cast<sockaddr *>(&bound), &length) == 0);
  const uint16_t port = bound.ss_family == AF_INET
      ? reinterpret_cast<sockaddr_in *>(&bound)->sin_port : reinterpret_cast<sockaddr_in6 *>(&bound)->sin6_port;
  sockaddr_in destination{};
  destination.sin_family = AF_INET;
  destination.sin_port = port;
  destination.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  const int client = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
  assert(client >= 0);
  auto queue_query = [&](const std::vector<uint8_t> &query) {
    assert(::sendto(client, query.data(), query.size(), 0, reinterpret_cast<sockaddr *>(&destination),
                    sizeof(destination)) == static_cast<ssize_t>(query.size()));
  };
  pollfd pending{client, POLLIN, 0};
  auto expect_reply = [&](std::vector<uint8_t> expected, uint8_t type) {
    expected[2] = 0x84;  // Authoritative NOERROR, with no answer for AAAA.
    if (type == TYPE_A) {
      expected[7] = 1;
      expected.insert(expected.end(), {0xc0, 0x0c, 0, 1, 0, 1, 0, 0, 1, 44, 0, 4, 192, 168, 4, 1});
    }
    assert(::poll(&pending, 1, 200) > 0 && "Portal DNS must answer both A and AAAA probes");
    uint8_t response[192]{};
    const ssize_t count = ::recv(client, response, sizeof(response), 0);
    assert(count == static_cast<ssize_t>(expected.size()));
    assert(std::equal(expected.begin(), expected.end(), response));
  };
  for (const std::string host : {"captive.apple.com", "connectivitycheck.gstatic.com", "www.msftconnecttest.com"}) {
    for (auto type : {TYPE_A, TYPE_AAAA}) {
      const auto question = dns_query(host, type);
      for (unsigned sections : {0U, 2U, 1U, 3U}) {
        auto query = question;
        if (sections & 1) {
          query[9] = 1;  // One authority NS record, omitted by our response.
          query.insert(query.end(), {0xc0, 0x0c, 0, 2, 0, 1, 0, 0, 0, 0, 0, 2, 0xc0, 0x0c});
        }
        if (sections & 2) {
          query[11] = 1;  // One EDNS OPT record, advertising a 1232-byte payload.
          query.insert(query.end(), {0, 0, 41, 4, 208, 0, 0, 0, 0, 0, 0});
        }
        queue_query(query);
        server.process_next_request();
        expect_reply(question, type);
      }
    }
  }

  // Pair two lookups, keep the third for the next loop and drain it without
  // requiring a new readiness signal. Check the original transaction IDs.
  const auto a = dns_query("captive.apple.com", TYPE_A);
  auto aaaa = dns_query("captive.apple.com", TYPE_AAAA);
  ++aaaa[1];
  const auto third = dns_query("www.msftconnecttest.com", TYPE_A);
  const auto ready_before = esphome::socket::ready_calls;
  pollfd queued{esphome::socket::last_server_fd, POLLIN, 0};
  queue_query(aaaa);
  queue_query(a);
  queue_query(third);
  esphome::socket::wait_for_datagrams(3);
  server.process_next_request();
  expect_reply(aaaa, TYPE_AAAA);
  expect_reply(a, TYPE_A);
  assert(::poll(&queued, 1, 0) == 1);
  server.process_next_request();
  expect_reply(third, TYPE_A);
  assert(esphome::socket::ready_calls == ready_before + 1);

  // An ignored packet still consumes one unit of the per-loop budget.
  queue_query({0, 1, 2});  // Incomplete header
  queue_query(a);
  queue_query(aaaa);
  esphome::socket::wait_for_datagrams(3);
  server.process_next_request();
  assert(esphome::socket::ready_calls == ready_before + 2);
  expect_reply(a, TYPE_A);
  assert(::poll(&queued, 1, 0) == 1);
  server.process_next_request();
  expect_reply(aaaa, TYPE_AAAA);

  queue_query(dns_query("example.com", 16));            // TXT
  queue_query(dns_query("example.com", TYPE_AAAA, 3));  // Non-IN class
  auto truncated = dns_query("example.com", TYPE_AAAA);
  truncated.pop_back();
  queue_query(truncated);
  esphome::socket::wait_for_datagrams(3);
  server.process_next_request();
  server.process_next_request();
  assert(::poll(&pending, 1, 50) == 0);
  server.stop();
  ::close(client);
  std::cout << "Captive DNS answered plain/EDNS Apple/Android/Windows A and AAAA probes with station IPv6="
            << USE_NETWORK_IPV6 << "\n";
}

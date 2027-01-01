#include "dns_server_esp32_idf.h"
#ifdef USE_ESP32

#include "esphome/core/log.h"
#include "esphome/core/hal.h"
#include "esphome/components/socket/socket.h"
#include <lwip/sockets.h>
#include <lwip/inet.h>

namespace esphome::captive_portal {

static const char *const TAG = "captive_portal.dns";

// DNS constants
static constexpr uint16_t DNS_PORT = 53;
static constexpr uint16_t DNS_QR_FLAG = 1 << 15;
static constexpr uint16_t DNS_AA_FLAG = 1 << 10;
static constexpr uint16_t DNS_OPCODE_MASK = 0x7800;
static constexpr uint16_t DNS_QTYPE_A = 0x0001;
static constexpr uint16_t DNS_QTYPE_AAAA = 0x001C;
static constexpr uint16_t DNS_QCLASS_IN = 0x0001;
static constexpr uint16_t DNS_ANSWER_TTL = 300;

// DNS Header structure
struct DNSHeader {
  uint16_t id;
  uint16_t flags;
  uint16_t qd_count;
  uint16_t an_count;
  uint16_t ns_count;
  uint16_t ar_count;
} __attribute__((packed));

// DNS Question structure
struct DNSQuestion {
  uint16_t type;
  uint16_t dns_class;
} __attribute__((packed));

// DNS Answer structure
struct DNSAnswer {
  uint16_t ptr_offset;
  uint16_t type;
  uint16_t dns_class;
  uint32_t ttl;
  uint16_t addr_len;
  uint32_t ip_addr;
} __attribute__((packed));

void DNSServer::start(const network::IPAddress &ip) {
  this->server_ip_ = ip;
#if ESPHOME_LOG_LEVEL >= ESPHOME_LOG_LEVEL_VERBOSE
  char ip_buf[network::IP_ADDRESS_BUFFER_SIZE];
  ESP_LOGV(TAG, "Starting DNS server on %s", ip.str_to(ip_buf));
#endif

  // The setup AP and this DNS responder use IPv4. The generic IP socket
  // factory chooses AF_INET6 when station IPv6 is enabled, which does not match
  // the sockaddr_in used by recvfrom()/sendto() below. Keep AP DNS on IPv4,
  // independently of the normal station network's IPv6 configuration.
  this->socket_ = socket::socket_listen_loop_monitored(AF_INET, SOCK_DGRAM, IPPROTO_UDP).release();
  if (this->socket_ == nullptr) {
    ESP_LOGE(TAG, "Socket create failed");
    return;
  }

  // Set socket options
  int enable = 1;
  this->socket_->setsockopt(SOL_SOCKET, SO_REUSEADDR, &enable, sizeof(enable));

  // Bind to port 53
  struct sockaddr_in server_addr = {};
  server_addr.sin_family = AF_INET;
  server_addr.sin_port = htons(DNS_PORT);
  server_addr.sin_addr.s_addr = htonl(INADDR_ANY);
  socklen_t addr_len = sizeof(server_addr);

  int err = this->socket_->bind((struct sockaddr *) &server_addr, addr_len);
  if (err != 0) {
    ESP_LOGE(TAG, "Bind failed: %d", errno);
    this->destroy_socket_();
    return;
  }
  ESP_LOGV(TAG, "Bound to port %d", DNS_PORT);
}

void DNSServer::stop() {
  this->destroy_socket_();
  ESP_LOGV(TAG, "Stopped");
}

void DNSServer::process_next_request() {
  if (this->socket_ == nullptr || (!this->read_pending_ && !this->socket_->ready()))
    return;

  const int fd = this->socket_->get_fd();
  if (fd < 0)
    return;

  // Serve a queued A/AAAA pair together without letting a burst of requests
  // monopolize the main loop. Malformed packets count against the same budget.
  static constexpr unsigned MAX_REQUESTS_PER_LOOP = 2;
  for (unsigned i = 0; i < MAX_REQUESTS_PER_LOOP; ++i) {
    struct sockaddr_in client_addr;
    socklen_t client_addr_len = sizeof(client_addr);
    const ssize_t len = recvfrom(fd, this->buffer_, sizeof(this->buffer_), MSG_DONTWAIT,
                                 reinterpret_cast<sockaddr *>(&client_addr), &client_addr_len);
    if (len < 0) {
      const int err = errno;
      this->read_pending_ = err == EINTR;
      if (err != EAGAIN && err != EWOULDBLOCK && err != EINTR)
        ESP_LOGE(TAG, "recvfrom failed: %d", err);
      return;
    }

    ESP_LOGVV(TAG, "Received %zd bytes from %s:%d", len, inet_ntoa(client_addr.sin_addr), ntohs(client_addr.sin_port));
    const size_t response_len = this->prepare_response_(len);
    if (response_len == 0)
      continue;

    const ssize_t sent = this->socket_->sendto(this->buffer_, response_len, MSG_DONTWAIT,
                                               reinterpret_cast<sockaddr *>(&client_addr), client_addr_len);
    if (sent < 0) {
      ESP_LOGV(TAG, "Send failed: %d", errno);
    } else {
      ESP_LOGV(TAG, "Sent %zd bytes", sent);
    }
  }
  // ESPHome's ready() may only signal new data. Retry directly next loop
  // until recvfrom reports that the datagram queue has drained.
  this->read_pending_ = true;
}

size_t DNSServer::prepare_response_(size_t len) {
  if (len < sizeof(DNSHeader) + 1) {
    ESP_LOGV(TAG, "Request too short: %zu", len);
    return 0;
  }

  // Parse DNS header
  DNSHeader *header = (DNSHeader *) this->buffer_;
  uint16_t flags = ntohs(header->flags);
  uint16_t qd_count = ntohs(header->qd_count);

  // Check if it's a standard query
  if ((flags & DNS_QR_FLAG) || (flags & DNS_OPCODE_MASK) || qd_count != 1) {
    ESP_LOGV(TAG, "Not a standard query: flags=0x%04X, qd_count=%d", flags, qd_count);
    return 0;  // Not a standard query
  }

  // Parse domain name (we don't actually care about it - redirect everything)
  uint8_t *ptr = this->buffer_ + sizeof(DNSHeader);
  uint8_t *end = this->buffer_ + len;

  while (ptr < end && *ptr != 0) {
    uint8_t label_len = *ptr;
    if (label_len > 63) {  // Check for invalid label length
      return 0;
    }
    // Check if we have room for this label plus the length byte
    if (end - ptr <= label_len) {
      return 0;  // Would overflow
    }
    ptr += label_len + 1;
  }

  // Check if we reached a proper null terminator
  if (ptr >= end || *ptr != 0) {
    return 0;  // Name not terminated or truncated
  }
  ptr++;  // Skip the null terminator

  // Check we have room for the question
  if (static_cast<size_t>(end - ptr) < sizeof(DNSQuestion)) {
    return 0;  // Request truncated
  }

  // Parse DNS question
  DNSQuestion *question = (DNSQuestion *) ptr;
  uint16_t qtype = ntohs(question->type);
  uint16_t qclass = ntohs(question->dns_class);

  if (qclass != DNS_QCLASS_IN || (qtype != DNS_QTYPE_A && qtype != DNS_QTYPE_AAAA)) {
    ESP_LOGV(TAG, "Unsupported query: type=0x%04X, class=0x%04X", qtype, qclass);
    return 0;
  }

  // Dual-stack clients can wait for both lookups. The setup AP has only an
  // IPv4 address, so answer AAAA with NOERROR and no records (NODATA).
  header->flags = htons(DNS_QR_FLAG | DNS_AA_FLAG);  // Response + Authoritative
  header->an_count = htons(qtype == DNS_QTYPE_A ? 1 : 0);
  // Omit authority/additional records, including any EDNS OPT.
  header->ns_count = 0;
  header->ar_count = 0;

  size_t response_len = (ptr - this->buffer_) + sizeof(DNSQuestion);
  if (qtype == DNS_QTYPE_A) {
    if (response_len + sizeof(DNSAnswer) > sizeof(this->buffer_)) {
      ESP_LOGW(TAG, "Response too large");
      return 0;
    }

    auto *answer = reinterpret_cast<DNSAnswer *>(this->buffer_ + response_len);
    answer->ptr_offset = htons(0xC000 | sizeof(DNSHeader));  // Name in the question
    answer->type = htons(DNS_QTYPE_A);
    answer->dns_class = htons(DNS_QCLASS_IN);
    answer->ttl = htonl(DNS_ANSWER_TTL);
    answer->addr_len = htons(4);
    ip4_addr_t addr = this->server_ip_;
    answer->ip_addr = addr.addr;
    response_len += sizeof(DNSAnswer);
  }

  return response_len;
}

}  // namespace esphome::captive_portal

#endif  // USE_ESP32

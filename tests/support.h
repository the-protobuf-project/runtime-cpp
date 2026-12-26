// Helpers shared by the tests: a valid configuration, aligned memory, and a link that is initialised or not.
#ifndef TPP_TESTS_SUPPORT_H_
#define TPP_TESTS_SUPPORT_H_

#include <cstdint>
#include <vector>

#include "tpp/link.h"

namespace tpp_test {

inline const std::uint8_t kCodecs[2] = {TPP_LINK_CODEC_PROTOBUF, TPP_LINK_CODEC_RAW};

// Transport facts of a BLE GATT binding (spec.md section 4.6): nothing is added by Link.
constexpr std::uint32_t kBle =
    TPP_LINK_T_BOUNDARIES | TPP_LINK_T_INTEGRITY | TPP_LINK_T_ORDERED | TPP_LINK_T_RELIABLE;

// A valid configuration: BLE, packet 244, unit 20, every size at its default.
inline tpp_link_config Config(std::uint32_t flags = kBle) {
  tpp_link_config c = {};
  c.struct_size = sizeof(c);
  c.abi_version = TPP_LINK_ABI_VERSION;
  c.codecs = kCodecs;
  c.codecs_len = 1;
  c.transport_flags = flags;
  c.max_packet = 244;
  c.mtu = 20;
  return c;
}

// Caller memory for one link, aligned to 8, sized by tpp_link_state_size.
class Block {
 public:
  explicit Block(std::uint32_t bytes) : words_((bytes + 7U) / 8U + 1U, 0U), bytes_(bytes) {}
  void* data() { return words_.data(); }
  std::uint32_t size() const { return bytes_; }
  std::uint8_t* bytes() { return reinterpret_cast<std::uint8_t*>(words_.data()); }

 private:
  std::vector<std::uint64_t> words_;
  std::uint32_t bytes_;
};

// A link built from a configuration; ok() says whether init succeeded.
class Link {
 public:
  explicit Link(const tpp_link_config& cfg = Config())
      : block_(tpp_link_state_size(&cfg)) {
    rc_ = tpp_link_init(block_.data(), block_.size(), &cfg, &link_);
  }
  ~Link() {
    if (link_ != nullptr) {
      (void)tpp_link_deinit(link_);
    }
  }
  Link(const Link&) = delete;
  Link& operator=(const Link&) = delete;
  tpp_link* get() { return link_; }
  bool ok() const { return rc_ == TPP_LINK_OK; }
  Block& block() { return block_; }

 private:
  Block block_;
  tpp_link* link_ = nullptr;
  std::int32_t rc_ = 0;
};

}  // namespace tpp_test

#endif  // TPP_TESTS_SUPPORT_H_

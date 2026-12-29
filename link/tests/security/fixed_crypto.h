// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/tests/security/fixed_crypto.h
 * A crypto interface for tests that fix the ephemeral keys: the host provider (provider.h) for every primitive, and a queue of private keys that keypair gives out in
 * order, one each (the `ephemeral` steps of the vectors, spec.md section 10.4 and docs/vectors.md "Protected sessions"). An empty queue makes keypair fail.
 * @ingroup link_tests */
#ifndef TPP_LINK_TESTS_SECURITY_FIXED_CRYPTO_H_
#define TPP_LINK_TESTS_SECURITY_FIXED_CRYPTO_H_

#include <array>
#include <cstdint>
#include <cstring>
#include <deque>

#include "provider.h"
#include "tpp/link/security.h"

namespace tpp_sec {

/** The queue of fixed private keys and the interface that serves it; a test keeps one per side, and the interface points at this object. */
class FixedCrypto {
public:
    /** The interface of this object: the provider's primitives, keypair from the queue. */
    FixedCrypto() {
        const tpp_link_crypto *p = tpp_test_crypto();
        c_ = *p;
        c_.user = this;
        c_.keypair = &FixedCrypto::keypair;
        c_.dh = &FixedCrypto::dh;
        c_.hash = &FixedCrypto::hash;
        c_.hmac = &FixedCrypto::hmac;
        c_.seal = &FixedCrypto::seal;
        c_.open = &FixedCrypto::open;
        c_.equal = &FixedCrypto::equal;
        c_.wipe = &FixedCrypto::wipe;
    }
    /** The interface; valid as long as this object lives. */
    const tpp_link_crypto *crypto() const { return &c_; }
    /** Queues a private key for a later keypair call; its public value is X25519(priv, 9) unless pub is given (a test that sends a bad point). */
    void push(const std::array<uint8_t, 32> &priv, const std::array<uint8_t, 32> *pub = nullptr) {
        keys_.push_back(priv);
        pubs_.push_back(pub != nullptr ? *pub : std::array<uint8_t, 32>{});
        forced_.push_back(pub != nullptr);
    }
    /** When not 0, dh returns this code instead of calling the library (TPP_LINK_CRYPTO_E_FAIL or _E_REJECTED). */
    int32_t dh_rc = 0;
    /** When true, dh answers OK with an all-zero result, as a library that does not check the point would for a low-order one. */
    bool dh_zero = false;
    /** When not 0, seal returns this code instead of calling the library. */
    int32_t seal_rc = 0;
    /** When not 0, open returns this code instead of calling the library (not TPP_LINK_CRYPTO_E_AUTH: a fault of the library, spec.md section 10.3). */
    int32_t open_rc = 0;
    /** Operations (keypair, dh, hash, hmac, seal, open) done so far, failed ones included. */
    unsigned ops = 0;
    /** The operation with this number (1 is the first) fails once with TPP_LINK_CRYPTO_E_FAIL, whatever it is; 0 is never. */
    unsigned fail_at = 0;
    /** Forgets the queued keys: the next keypair call fails, as a library without a random source does. */
    void clear_keys() {
        keys_.clear();
        pubs_.clear();
        forced_.clear();
    }
    /** Keys not yet used. */
    size_t left() const { return keys_.size(); }
    /** Calls of keypair so far, failed ones included. */
    unsigned asked = 0;
    /** Calls of the primitives, for a test that counts them (dh, hash, hmac, seal, open). */
    unsigned calls = 0;

private:
    /** Counts one operation; true when this is the one that fail_at names. */
    bool due() { return ++ops == fail_at; }
    /** The object that an interface function was called for. */
    static FixedCrypto *me(void *u) { return static_cast<FixedCrypto *>(u); }
    /** The function of the interface that is called keypair; it forwards to the provider. */
    static int32_t keypair(void *u, uint8_t priv[32], uint8_t pub[32]) {
        FixedCrypto *f = me(u);
        f->asked++;
        if (f->due() || f->keys_.empty()) {
            return TPP_LINK_CRYPTO_E_FAIL;
        }
        std::memcpy(priv, f->keys_.front().data(), 32);
        f->keys_.pop_front();
        const bool forced = f->forced_.front();
        f->forced_.pop_front();
        if (forced) {
            std::memcpy(pub, f->pubs_.front().data(), 32);
        }
        f->pubs_.pop_front();
        return forced ? TPP_LINK_CRYPTO_OK : tpp_test_x25519_public(priv, pub);
    }
    /** The function of the interface that is called dh; it forwards to the provider. */
    static int32_t dh(void *u, const uint8_t *a, const uint8_t *b, uint8_t *o) {
        me(u)->calls++;
        if (me(u)->due()) {
            return TPP_LINK_CRYPTO_E_FAIL;
        }
        if (me(u)->dh_zero) {
            std::memset(o, 0, 32);
            return TPP_LINK_CRYPTO_OK;
        }
        return me(u)->dh_rc != 0 ? me(u)->dh_rc : tpp_test_crypto()->dh(nullptr, a, b, o);
    }
    /** The function of the interface that is called hash; it forwards to the provider. */
    static int32_t hash(void *u, const uint8_t *a, uint32_t al, const uint8_t *b, uint32_t bl, uint8_t *o) {
        me(u)->calls++;
        if (me(u)->due()) {
            return TPP_LINK_CRYPTO_E_FAIL;
        }
        return tpp_test_crypto()->hash(nullptr, a, al, b, bl, o);
    }
    /** The function of the interface that is called hmac; it forwards to the provider. */
    static int32_t hmac(void *u, const uint8_t *k, uint32_t kl, const uint8_t *a, uint32_t al, const uint8_t *b, uint32_t bl, uint8_t *o) {
        me(u)->calls++;
        if (me(u)->due()) {
            return TPP_LINK_CRYPTO_E_FAIL;
        }
        return tpp_test_crypto()->hmac(nullptr, k, kl, a, al, b, bl, o);
    }
    /** The function of the interface that is called seal; it forwards to the provider. */
    static int32_t seal(void *u, const uint8_t *k, const uint8_t *n, const uint8_t *ad, uint32_t al, const uint8_t *in, uint32_t l, uint8_t *o) {
        me(u)->calls++;
        if (me(u)->due()) {
            return TPP_LINK_CRYPTO_E_FAIL;
        }
        return me(u)->seal_rc != 0 ? me(u)->seal_rc : tpp_test_crypto()->seal(nullptr, k, n, ad, al, in, l, o);
    }
    /** The function of the interface that is called open; it forwards to the provider. */
    static int32_t open(void *u, const uint8_t *k, const uint8_t *n, const uint8_t *ad, uint32_t al, const uint8_t *in, uint32_t l, uint8_t *o) {
        me(u)->calls++;
        if (me(u)->due()) {
            return TPP_LINK_CRYPTO_E_FAIL;
        }
        return me(u)->open_rc != 0 ? me(u)->open_rc : tpp_test_crypto()->open(nullptr, k, n, ad, al, in, l, o);
    }
    /** The function of the interface that is called equal; it forwards to the provider. */
    static int32_t equal(void *, const uint8_t *a, const uint8_t *b, uint32_t l) { return tpp_test_crypto()->equal(nullptr, a, b, l); }
    /** The function of the interface that is called wipe; it forwards to the provider. */
    static void wipe(void *, void *p, uint32_t l) { tpp_test_crypto()->wipe(nullptr, p, l); }

    tpp_link_crypto c_{};                                  /**< the interface that crypto() returns */
    std::deque<std::array<uint8_t, 32>> keys_, pubs_;      /**< the queued private keys and the public values that replace the computed ones */
    std::deque<bool> forced_;                              /**< which queued key has a public value of its own */
};

}  // namespace tpp_sec

#endif /* TPP_LINK_TESTS_SECURITY_FIXED_CRYPTO_H_ */

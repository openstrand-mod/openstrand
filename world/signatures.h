#pragma once
// The server's check of a signed call (identity.h has the request's form): the signature, the time window, and the
// nonce remembered until the call's time leaves the window, so the same call is taken once. Thread-safe.
#include "identity.h"
#include <cstdint>
#include <functional>
#include <map>
#include <mutex>
#include <set>
namespace world::identity {
constexpr size_t NoncesMax=65536,NoncesPerKey=1024;   // nonces remembered at once, in all and for one key
// Keys the server does not know (no player, not the owner) have a table of their own, and each address a share of it:
// throwaway keys fill only that (a new player's first calls then wait), never the known players' table.
constexpr size_t StrangerNoncesMax=8192,StrangerNoncesPerAddress=512;
// `headers` as the server parsed them (lower-case names).
class Checker {
public:
    explicit Checker(size_t most=NoncesMax,size_t perKey=NoncesPerKey,size_t strangers=StrangerNoncesMax,size_t perAddress=StrangerNoncesPerAddress)
        :most_(most),perKeyMost_(perKey),strangersMost_(strangers),perAddressMost_(perAddress){}
    enum class Result : uint8_t { Unsigned, Ok, Bad };
    // Ok: `account` is the signer's account key. Bad: `why` says why (nothing is remembered for a call that is refused
    // before its signature is checked). Unsigned: none of the four headers.
    // `address`: the caller's IPv4 address (host order), for the strangers' shares.
    Result check(const std::map<std::string,std::string>& headers,const std::string& method,const std::string& target,const std::string& body,
                 const std::string& server,int64_t now,std::string& account,std::string& why,uint32_t address=0);
    size_t remembered() const {std::lock_guard<std::mutex> g(lock_);return seen_.size();}
    size_t strangers() const {std::lock_guard<std::mutex> g(lock_);return strangers_;}
    // Whether an account (AccountPrefix + key hex) is one the server knows. Unset: every key is known.
    std::function<bool(const std::string& account)> known;
private:
    struct Seen {bool stranger=false;uint32_t address=0;};
    mutable std::mutex lock_;size_t most_,perKeyMost_,strangersMost_,perAddressMost_,strangers_=0;
    std::map<std::string,Seen> seen_;                       // key hex + nonce
    std::set<std::pair<int64_t,std::string>> byExpiry_;     // (the last second it can still be taken, key hex + nonce)
    std::map<std::string,size_t> perKey_;
    std::map<uint32_t,size_t> perAddress_;                  // strangers' nonces by address
};
}
